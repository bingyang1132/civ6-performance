// Civ6Perf_SaveList - 文明6性能优化-存档列表 / Civ6 Performance - Save List.
// Civ6DllLoader 1.5.5 Global plugin (hooks the game executable, CivilizationVI_DX12.exe and CivilizationVI.exe).
//
// Problem: opening the Load / Save page makes the game read the header of every listed save (about 1,300 typed
// records each: settings and mod list). Its file stream has no buffer: every 2- or 4-byte field is one ReadFile
// call, about 7,700 per save and 40-50 ms, all on the main thread. 36 saves = about 1.8 s of frozen screen.
//
// Fix: while the game parses one save header (ReadHeader), small reads of that same file on that same thread are
// answered from a 64 KiB read-ahead block. The game's own parser runs unchanged and receives the same bytes; the
// stream position, the byte count and the file pointer are left exactly as the unbuffered reads leave them.
// Anything unusual (large reads, end of file, errors, other stream types) goes to the original function.
//
// Safety: every function involved is hashed and compared with the analysed executables (tools/gen_targets.py);
// any difference -> nothing is hooked. Verify=N repeats the original small reads of the first N headers and
// compares; a difference returns the original bytes and switches the fast path off for the session.
#ifndef CIV6_PLUGIN_GLOBAL
#define CIV6_PLUGIN_GLOBAL
#endif
#include "HookAPI.h"
#include "SaveListTargets.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static const char* const kPlugin = "Civ6Perf_SaveList";
static const wchar_t* const kPluginW = L"Civ6Perf_SaveList";
static const char* const kVersion = "0.1.0";

// The game's file object inside FileIStream (+8). Layout verified by gen_targets.py (StreamCtor / ReadFileAt).
struct GameFile {
    HANDLE handle;       // +0x00
    uint32_t mode;       // +0x08
    uint32_t share;      // +0x0c
    uint64_t position;   // +0x10: end of the last read
};
typedef uint32_t(__fastcall* FnReadFileAt)(GameFile* f, uint64_t offset, uint64_t length, void* dst, uint64_t* got);
typedef uint64_t(__fastcall* FnReadHeader)(void* stream, void* map);
typedef void(__fastcall* FnProcessQuery)();

static constexpr size_t kBlock = 64 * 1024;
static constexpr size_t kSmall = 8 * 1024;   // larger reads go straight to the original

struct Scope {   // one header parse on one thread
    GameFile* file;
    unsigned char* block;
    uint64_t start, size;
    uint64_t reads, diskReads;
    bool verify;
};
struct Totals {
    long long headers, reads, diskReads, ticks;
};

static HookAPI* g_api = nullptr;
static FnReadFileAt g_origReadFileAt = nullptr;
static FnReadHeader g_origReadHeader = nullptr;
static FnProcessQuery g_origProcessQuery = nullptr;
static const void* g_streamVtable = nullptr;
static volatile LONG g_fast = 0;
static volatile LONG g_verifyLeft = 0;
static volatile LONG g_mismatches = 0;
static bool g_installed = false;
static long long g_qpcFreq = 1;
static long g_logLines = 0;
static std::wstring g_logPath;
static SRWLOCK g_logLock = SRWLOCK_INIT;
static std::wstring g_iniPathOverride, g_logPathOverride;   // offline tests only
static thread_local Scope* t_scope = nullptr;
static thread_local Totals* t_query = nullptr;

static void LogLine(const char* msg) {
    if (g_logPath.empty()) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    char line[1900];
    const int n = snprintf(line, sizeof line, "[%04u-%02u-%02u %02u:%02u:%02u.%03u] %s\r\n", st.wYear, st.wMonth, st.wDay, st.wHour,
                           st.wMinute, st.wSecond, st.wMilliseconds, msg);
    if (n <= 0) return;
    AcquireSRWLockExclusive(&g_logLock);
    HANDLE h = CreateFileW(g_logPath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD w = 0;
        WriteFile(h, line, static_cast<DWORD>(n < static_cast<int>(sizeof line) ? n : sizeof line - 1), &w, nullptr);
        CloseHandle(h);
    }
    ReleaseSRWLockExclusive(&g_logLock);
}
static void Say(const char* fmt, ...) {   // loader log + own log
    char msg[1700];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    if (g_api && g_api->Log) g_api->Log("%s", msg);
    LogLine(msg);
}
static long long Qpc() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return q.QuadPart;
}
static double Ms(long long t) { return 1000.0 * static_cast<double>(t) / static_cast<double>(g_qpcFreq); }

static void LogStats(const char* what, const Totals& t, long long totalTicks) {
    if (InterlockedIncrement(&g_logLines) > 500) return;   // keep the log small in very long sessions
    char msg[400];
    snprintf(msg, sizeof msg, "%s: %lld save headers in %.1f ms (%lld small reads, %lld disk reads); whole query %.1f ms; mismatch %ld",
             what, t.headers, Ms(t.ticks), t.reads, t.diskReads, Ms(totalTicks), g_mismatches);
    LogLine(msg);
}

// ---- detours ----
static uint32_t __fastcall Detour_ReadFileAt(GameFile* f, uint64_t offset, uint64_t length, void* dst, uint64_t* got) {
    Scope* s = t_scope;
    if (!s || s->file != f) return g_origReadFileAt(f, offset, length, dst, got);
    ++s->reads;
    if (length == 0 || length > kSmall || !dst || !g_fast) {
        ++s->diskReads;
        return g_origReadFileAt(f, offset, length, dst, got);
    }
    if (offset < s->start || offset - s->start + length > s->size) {
        uint64_t n = 0;
        ++s->diskReads;
        s->start = offset;
        s->size = 0;
        if (g_origReadFileAt(f, offset, kBlock, s->block, &n) == 0 && n <= kBlock) s->size = n;
        if (length > s->size) {   // end of file or an error: let the original answer this very request
            ++s->diskReads;
            return g_origReadFileAt(f, offset, length, dst, got);
        }
    }
    const unsigned char* src = s->block + (offset - s->start);
    if (s->verify) {
        uint64_t n = 0;
        const uint32_t rc = g_origReadFileAt(f, offset, length, dst, &n);
        if (rc != 0 || n != length || memcmp(dst, src, static_cast<size_t>(length)) != 0) {
            InterlockedIncrement(&g_mismatches);
            if (InterlockedExchange(&g_fast, 0) == 1)
                Say("VERIFY MISMATCH at offset %llu length %llu - fast path OFF for this session / 校验不一致，已关闭",
                    static_cast<unsigned long long>(offset), static_cast<unsigned long long>(length));
            if (rc == 0 && got) *got = n;
            return rc;
        }
    } else {
        memcpy(dst, src, static_cast<size_t>(length));
    }
    f->position = offset + length;
    if (got) *got = length;
    return 0;
}

static void EndScope(Scope* s, Scope* previous) {
    t_scope = previous;
    if (s->size || s->diskReads) {   // the read-ahead moved the handle's own file pointer; put it where vanilla leaves it
        LARGE_INTEGER p;
        p.QuadPart = static_cast<LONGLONG>(s->file->position);
        SetFilePointerEx(s->file->handle, p, nullptr, FILE_BEGIN);
    }
    free(s->block);
}

static uint64_t __fastcall Detour_ReadHeader(void* stream, void* map) {
    if (!g_fast || !stream || *static_cast<void* const*>(stream) != g_streamVtable) return g_origReadHeader(stream, map);
    Scope s = {};
    s.block = static_cast<unsigned char*>(malloc(kBlock));
    if (!s.block) return g_origReadHeader(stream, map);
    s.file = reinterpret_cast<GameFile*>(static_cast<char*>(stream) + 8);
    s.verify = g_verifyLeft > 0 && InterlockedDecrement(&g_verifyLeft) >= 0;
    Scope* const previous = t_scope;
    const long long t0 = Qpc();
    uint64_t ret = 0;
    t_scope = &s;
    __try {   // the scope must never outlive this call, also when an exception passes through
        ret = g_origReadHeader(stream, map);
    } __finally {
        EndScope(&s, previous);
    }
    const Totals one = { 1, static_cast<long long>(s.reads), static_cast<long long>(s.diskReads), Qpc() - t0 };
    if (Totals* q = t_query) {
        q->headers += one.headers;
        q->reads += one.reads;
        q->diskReads += one.diskReads;
        q->ticks += one.ticks;
    } else {
        LogStats("single header", one, one.ticks);
    }
    return ret;
}

// Runs one queued save-list query, including the Lua callback. Timed for the log only.
static void __fastcall Detour_ProcessQuery() {
    Totals t = {};
    Totals* const previous = t_query;
    const long long t0 = Qpc();
    t_query = &t;
    __try {
        g_origProcessQuery();
    } __finally {
        t_query = previous;
    }
    if (t.headers) LogStats("list query", t, Qpc() - t0);
}

// ---- load ----
static std::wstring PluginDir() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&PluginDir), &self);
    wchar_t path[1024] = {};
    GetModuleFileNameW(self, path, 1023);
    const std::wstring p(path);
    const size_t slash = p.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : p.substr(0, slash);
}
static std::wstring DefaultLogPath() {
    wchar_t base[MAX_PATH] = {};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH)) return std::wstring();
    return std::wstring(base) + L"\\Firaxis Games\\Sid Meier's Civilization VI\\Logs\\Civ6Perf_SaveList.log";
}
static uint64_t Fnv1a64(const unsigned char* p, size_t n) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x100000001b3ull;
    return h;
}
static bool VerifyCode(const sl::ExeTargets& tg, uintptr_t base, size_t imageSize, std::string* failed) {
    for (const sl::RangeRef& r : tg.r) {
        if (static_cast<size_t>(r.rva) + r.len > imageSize || Fnv1a64(reinterpret_cast<const unsigned char*>(base + r.rva), r.len) != r.fnv)
            *failed += (failed->empty() ? "" : ", ") + std::string(r.name);
    }
    if (static_cast<size_t>(tg.streamVtable) + 0x38 > imageSize ||
        *reinterpret_cast<const uintptr_t*>(base + tg.streamVtable + 0x30) != base + tg.r[sl::kR_StreamRead].rva)
        *failed += (failed->empty() ? "" : ", ") + std::string("stream vtable");
    return failed->empty();
}

extern "C" __declspec(dllexport) int OnLoad(HookContext* ctx) {
    if (!HookContext_IsCompatible(ctx)) return 0;
    if (g_installed) return 1;   // Global plugins stay loaded; never hook twice
    g_api = HookAPI_Resolve(ctx);
    if (!HookAPI_RequireAll(g_api, &HookAPI::Log, &HookAPI::InstallHook, &HookAPI::GetImageInfo)) return 0;
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    g_qpcFreq = freq.QuadPart > 0 ? freq.QuadPart : 1;
    g_logPath = g_logPathOverride.empty() ? DefaultLogPath() : g_logPathOverride;
    const std::wstring ini = g_iniPathOverride.empty() ? PluginDir() + L"\\Civ6Perf_SaveList.ini" : g_iniPathOverride;
    const bool enable = GetPrivateProfileIntW(kPluginW, L"Enable", 1, ini.c_str()) != 0;
    const int verify = static_cast<int>(GetPrivateProfileIntW(kPluginW, L"Verify", 0, ini.c_str()));
    Say("%s %s: Enable=%d Verify=%d", kPlugin, kVersion, enable ? 1 : 0, verify);
    if (!enable) {
        g_installed = true;
        Say("%s: Enable=0 - nothing hooked / 未挂钩", kPlugin);
        return 1;
    }
    const HookImageId image = HookCurrentExeImage(g_api);
    const sl::ExeTargets* tg = image == kHookImageExeDx12 ? &sl::kTargetsDX12 : image == kHookImageExeDx11 ? &sl::kTargetsDX11 : nullptr;
    HookImageInfo info{};
    info.structSize = sizeof(HookImageInfo);
    if (!tg || !g_api->GetImageInfo(image, &info) || !info.base) {
        Say("%s: unknown game executable - nothing hooked / 未识别的游戏程序，未挂钩", kPlugin);
        return 0;
    }
    std::string failed;
    if (!VerifyCode(*tg, info.base, info.imageSize, &failed)) {
        Say("%s: 未生效，游戏版本不同或其他插件改了这些函数，游戏按原样运行 / NOT active, %s differs from the analysed build: %s", kPlugin,
            tg->exe, failed.c_str());
        return 0;
    }
    g_streamVtable = reinterpret_cast<const void*>(info.base + tg->streamVtable);
    g_verifyLeft = verify > 0 ? verify : 0;
    auto hook = [&](sl::RangeId id, void* detour, void** original) {
        return g_api->InstallHook(reinterpret_cast<void*>(info.base + tg->r[id].rva), detour, original) && *original;
    };
    // Without g_fast every installed detour just calls its original, so a partial installation is harmless.
    const bool readOk = hook(sl::kR_ReadFileAt, reinterpret_cast<void*>(&Detour_ReadFileAt), reinterpret_cast<void**>(&g_origReadFileAt));
    const bool headerOk = readOk && hook(sl::kR_ReadHeader, reinterpret_cast<void*>(&Detour_ReadHeader), reinterpret_cast<void**>(&g_origReadHeader));
    g_installed = true;
    if (!headerOk) {
        Say("%s: 未生效，加载器拒绝挂钩 / NOT active, the loader refused to hook %s", kPlugin, readOk ? "ReadHeader" : "ReadFileAt");
        return readOk ? 1 : 0;
    }
    const bool timed = hook(sl::kR_ProcessQuery, reinterpret_cast<void*>(&Detour_ProcessQuery), reinterpret_cast<void**>(&g_origProcessQuery));
    InterlockedExchange(&g_fast, 1);
    Say("%s: active on %s, %d functions verified%s / 已生效", kPlugin, tg->exe, static_cast<int>(sl::kRangeCount),
        timed ? "" : " (query timing not available)");
    return 1;
}

extern "C" __declspec(dllexport) void OnUnload() {}
