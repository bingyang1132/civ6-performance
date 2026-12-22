// Civ6Perf_ModQuery - 文明6性能优化-模组查询 / Civ6 Performance - Mod Query.
// Civ6DllLoader 1.5.5 Global plugin (hooks the game executable, CivilizationVI_DX12.exe and CivilizationVI.exe).
//
// Problem: the front end asks the mod database (Mods.sqlite) for one value at a time: the properties of every
// installed mod when the Additional Content page opens, and the list of enabled mods on most menu clicks. Outside a
// transaction SQLite takes and releases the file lock and re-checks the file for every single query, which costs
// far more than the query itself (measured offline on a copy: about 20 times).
//
// Fix: while the game handles one input event, or builds the list of enabled mods, one extra read statement on the
// same connection is left open. SQLite then keeps the shared lock it already holds until that statement is reset,
// so the queries in between skip the lock and the file check. The game's own statements run unchanged and return the
// same rows; writes commit immediately as before. The statement lives in the game's own statement cache, which
// the game frees when it closes the database.
//
// Second problem, same places: for every mod the game looks for the Workshop item that owns its folder by comparing the
// path with every subscribed item's path, one character at a time, and asks the C++ locale for both lower-case
// forms of each character. All those paths start with the same 50 characters. With 223 mods this is about 80 ms per
// menu click. The plugin skips characters that are already identical (their lower-case forms are too) and leaves
// every other character to the game's own function, so the result is the same.
//
// Safety: every function involved is hashed and compared with the analysed executables (tools/gen_targets.py);
// any difference -> nothing is hooked. Enable=2 only measures (nothing is kept open).
#ifndef CIV6_PLUGIN_GLOBAL
#define CIV6_PLUGIN_GLOBAL
#endif
#include "HookAPI.h"
#include "ModQueryTargets.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static const char* const kPlugin = "Civ6Perf_ModQuery";
static const wchar_t* const kPluginW = L"Civ6Perf_ModQuery";
static const char* const kVersion = "0.1.0";

// The game's statement cache: { connection, vector of { sql pointer, statement } }, looked up by sql POINTER.
struct StatementCache { void* connection; };
struct Statement { void** vtable; };
typedef uint64_t(__fastcall* FnProcessInput)(void* ui, void* event);
typedef uint64_t(__fastcall* FnEnabledMods)(void* self, void* group, void* out, void* unused);
typedef Statement*(__fastcall* FnGetStatement)(StatementCache* cache, const char* sql);
typedef uint64_t(__fastcall* FnShutdown)(void* self);
typedef uint64_t(__fastcall* FnUIUpdate)(void* ui, float delta, bool flag);   // delta travels in xmm1
typedef int(__fastcall* FnCompareNoCase)(const wchar_t* a, const wchar_t* b, size_t n);
// slots used by the game itself in GetStatement and its callers (verified by gen_targets.py)
static bool Step(Statement* s) { return reinterpret_cast<bool(__fastcall*)(Statement*)>(s->vtable[0x20 / 8])(s); }
static void Reset(Statement* s) { reinterpret_cast<void(__fastcall*)(Statement*)>(s->vtable[0x38 / 8])(s); }

static const char kPinSql[] = "SELECT ModRowId FROM Mods";   // its address is the cache key

struct Scope {   // outermost input event / UI update / enabled-mods call on one thread
    Statement* pin;
    long long queries;
};

static HookAPI* g_api = nullptr;
static FnProcessInput g_origProcessInput = nullptr;
static FnEnabledMods g_origEnabledMods = nullptr;
static FnGetStatement g_origGetStatement = nullptr;
static FnShutdown g_origShutdown = nullptr;
static FnUIUpdate g_origUIUpdate = nullptr;
static FnCompareNoCase g_origCompareNoCase = nullptr;
static volatile LONG g_active = 0;
static volatile LONG g_pinOwner = 0;   // thread id that holds the open statement
static bool g_installed = false;
static long long g_qpcFreq = 1;
static long g_logLines = 0;
static std::wstring g_logPath;
static SRWLOCK g_logLock = SRWLOCK_INIT;
static std::wstring g_iniPathOverride, g_logPathOverride;   // offline tests only
static thread_local Scope* t_scope = nullptr;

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


// ---- the open statement ----
static void Pin(Scope* s, StatementCache* cache) {
    if (!cache || !cache->connection) return;
    if (InterlockedCompareExchange(&g_pinOwner, static_cast<LONG>(GetCurrentThreadId()), 0) != 0) return;
    Statement* const st = g_origGetStatement(cache, kPinSql);
    if (st && Step(st)) {
        s->pin = st;
        return;
    }
    if (st) Reset(st);
    InterlockedExchange(&g_pinOwner, 0);
}
static void Unpin(Scope* s) {
    if (!s->pin) return;
    Statement* const st = s->pin;
    s->pin = nullptr;
    Reset(st);
    InterlockedExchange(&g_pinOwner, 0);
}

// ---- detours ----
static Statement* __fastcall Detour_GetStatement(StatementCache* cache, const char* sql) {
    Scope* const s = t_scope;
    if (s) {
        ++s->queries;
        if (!s->pin && g_active == 1) Pin(s, cache);
    }
    return g_origGetStatement(cache, sql);
}

static void EndScope(Scope* s, const char* what, long long t0) {
    t_scope = nullptr;
    const bool pinned = s->pin != nullptr;
    Unpin(s);
    const double ms = Ms(Qpc() - t0);
    if ((ms < 20.0 && s->queries < 200) || InterlockedIncrement(&g_logLines) > 1000) return;
    char msg[200];
    snprintf(msg, sizeof msg, "%s: %.1f ms, %lld mod database queries%s", what, ms, s->queries, pinned ? ", one lock" : "");
    LogLine(msg);
}

static uint64_t __fastcall Detour_ProcessInput(void* ui, void* event) {
    if (t_scope) return g_origProcessInput(ui, event);
    Scope s = {};
    const long long t0 = Qpc();
    uint64_t ret = 0;
    t_scope = &s;
    __try {   // the statement must never stay open after this call, also when an exception passes through
        ret = g_origProcessInput(ui, event);
    } __finally {
        EndScope(&s, "input", t0);
    }
    return ret;
}

static uint64_t __fastcall Detour_UIUpdate(void* ui, float delta, bool flag) {
    if (t_scope) return g_origUIUpdate(ui, delta, flag);
    Scope s = {};
    const long long t0 = Qpc();
    uint64_t ret = 0;
    t_scope = &s;
    __try {
        ret = g_origUIUpdate(ui, delta, flag);
    } __finally {
        EndScope(&s, "ui update", t0);
    }
    return ret;
}

static uint64_t __fastcall Detour_EnabledMods(void* self, void* group, void* out, void* unused) {
    if (t_scope) return g_origEnabledMods(self, group, out, unused);
    Scope s = {};
    const long long t0 = Qpc();
    uint64_t ret = 0;
    t_scope = &s;
    __try {
        ret = g_origEnabledMods(self, group, out, unused);
    } __finally {
        EndScope(&s, "enabled mods", t0);
    }
    return ret;
}

// Same result as the original for every input: 0 when the first n characters (or all up to the terminator) are equal
// apart from case, otherwise the original's -1 / 1 for the first character that differs.
static int __fastcall Detour_CompareNoCase(const wchar_t* a, const wchar_t* b, size_t n) {
    if (g_active != 1) return g_origCompareNoCase(a, b, n);
    for (size_t i = 0; i < n; ++i) {
        if (a[i] != b[i]) {
            if (a[i] >= L'0' && a[i] <= L'9' && b[i] >= L'0' && b[i] <= L'9') return a[i] > b[i] ? 1 : -1;   // Workshop ids; digits have no case
            const int r = g_origCompareNoCase(a + i, b + i, 1);
            if (r != 0) return r;
        }
        if (!a[i]) return 0;
    }
    return 0;
}

// The game closes the mod database here. Not expected inside a scope; if it happens, let go first.
static uint64_t __fastcall Detour_Shutdown(void* self) {
    InterlockedExchange(&g_active, 0);
    if (t_scope) Unpin(t_scope);
    return g_origShutdown(self);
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
static std::wstring LogDir() {
    wchar_t base[MAX_PATH] = {};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH)) return std::wstring();
    return std::wstring(base) + L"\\Firaxis Games\\Sid Meier's Civilization VI\\Logs\\";
}
static uint64_t Fnv1a64(const unsigned char* p, size_t n) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x100000001b3ull;
    return h;
}
static bool VerifyCode(const mq::ExeTargets& tg, uintptr_t base, size_t imageSize, std::string* failed) {
    for (const mq::RangeRef& r : tg.r) {
        if (static_cast<size_t>(r.rva) + r.len > imageSize || Fnv1a64(reinterpret_cast<const unsigned char*>(base + r.rva), r.len) != r.fnv)
            *failed += (failed->empty() ? "" : ", ") + std::string(r.name);
    }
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
    g_logPath = g_logPathOverride;
    if (g_logPath.empty() && !LogDir().empty()) g_logPath = LogDir() + L"Civ6Perf_ModQuery.log";
    const std::wstring ini = g_iniPathOverride.empty() ? PluginDir() + L"\\Civ6Perf_ModQuery.ini" : g_iniPathOverride;
    const int enable = static_cast<int>(GetPrivateProfileIntW(kPluginW, L"Enable", 1, ini.c_str()));
    Say("%s %s: Enable=%d", kPlugin, kVersion, enable);
    if (enable == 0) {
        g_installed = true;
        Say("%s: Enable=0 - nothing hooked / 未挂钩", kPlugin);
        return 1;
    }
    const HookImageId image = HookCurrentExeImage(g_api);
    const mq::ExeTargets* tg = image == kHookImageExeDx12 ? &mq::kTargetsDX12 : image == kHookImageExeDx11 ? &mq::kTargetsDX11 : nullptr;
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
    auto hook = [&](mq::RangeId id, void* detour, void** original) {
        return g_api->InstallHook(reinterpret_cast<void*>(info.base + tg->r[id].rva), detour, original) && *original;
    };
    // Without g_active every installed detour only counts and calls its original, so a partial installation is harmless.
    const char* refused = nullptr;
    if (!hook(mq::kR_GetStatement, reinterpret_cast<void*>(&Detour_GetStatement), reinterpret_cast<void**>(&g_origGetStatement))) refused = "GetStatement";
    else if (!hook(mq::kR_Shutdown, reinterpret_cast<void*>(&Detour_Shutdown), reinterpret_cast<void**>(&g_origShutdown))) refused = "Shutdown";
    else if (!hook(mq::kR_EnabledMods, reinterpret_cast<void*>(&Detour_EnabledMods), reinterpret_cast<void**>(&g_origEnabledMods))) refused = "EnabledMods";
    else if (!hook(mq::kR_ProcessInput, reinterpret_cast<void*>(&Detour_ProcessInput), reinterpret_cast<void**>(&g_origProcessInput))) refused = "ProcessInput";
    else if (!hook(mq::kR_UIUpdate, reinterpret_cast<void*>(&Detour_UIUpdate), reinterpret_cast<void**>(&g_origUIUpdate))) refused = "UIUpdate";
    else if (!hook(mq::kR_CompareNoCase, reinterpret_cast<void*>(&Detour_CompareNoCase), reinterpret_cast<void**>(&g_origCompareNoCase))) refused = "CompareNoCase";
    g_installed = true;
    if (refused) {
        Say("%s: 未生效，加载器拒绝挂钩 / NOT active, the loader refused to hook %s", kPlugin, refused);
        return g_origGetStatement ? 1 : 0;
    }
    InterlockedExchange(&g_active, enable == 1 ? 1 : 2);
    Say("%s: %s on %s, %d functions verified / %s", kPlugin, enable == 1 ? "active" : "measuring only", tg->exe,
        static_cast<int>(mq::kRangeCount), enable == 1 ? "已生效" : "只计时，不优化");
    return 1;
}

extern "C" __declspec(dllexport) void OnUnload() {}
