// Offline test: maps a game executable from disk as an image (it is never started: no entry point, no window), loads the
// game's own DatabaseDLL, opens a COPY of Mods.sqlite with it and runs the game's OWN query functions, first unpatched,
// then inside the plugin's scopes. Usage: test_modquery EXE DATABASEDLL MODS_SQLITE_COPY
#include "../src/Civ6Perf_ModQuery.cpp"
#include <algorithm>
#include <thread>
#include <vector>
static int g_fail = 0;
static void Check(bool ok, const char* fmt, ...) {
    va_list ap; va_start(ap, fmt); printf(ok ? "ok    " : "FAIL  "); vprintf(fmt, ap); printf("\n"); va_end(ap);
    if (!ok) ++g_fail;
}
static unsigned char* g_b; static size_t g_size; static bool g_is12;
static const mq::ExeTargets* g_tg;
struct TestRvas { uint32_t version, exists, group, freeCache; };
static const TestRvas kT12 = { 0xb43d90, 0xb45870, 0xb43e90, 0 }, kT11 = { 0xb351d0, 0xb36cb0, 0xb352c0, 0 };
static TestRvas g_t;
template <class F> static F Fn(uint32_t rva) { return reinterpret_cast<F>(g_b + rva); }

static void MissingImport() { printf("FAIL  unbound import called\n"); fflush(stdout); ExitProcess(3); }
static bool MapExe(const wchar_t* path) {
    HMODULE m = LoadLibraryExW(path, nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!m) { printf("cannot map (%lu)\n", GetLastError()); return false; }
    g_b = reinterpret_cast<unsigned char*>(m);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(g_b + reinterpret_cast<IMAGE_DOS_HEADER*>(g_b)->e_lfanew);
    g_size = nt->OptionalHeader.SizeOfImage;
    if (reinterpret_cast<uintptr_t>(g_b) != 0x140000000ull) { printf("not at its fixed base\n"); return false; }
    auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(g_b + nt->OptionalHeader.DataDirectory[1].VirtualAddress);
    for (; d->Name; ++d) {
        HMODULE dll = LoadLibraryExA(reinterpret_cast<char*>(g_b + d->Name), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        auto* n = reinterpret_cast<IMAGE_THUNK_DATA*>(g_b + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        auto* a = reinterpret_cast<IMAGE_THUNK_DATA*>(g_b + d->FirstThunk);
        for (; n->u1.AddressOfData; ++n, ++a) {
            FARPROC p = nullptr;
            if (dll) p = GetProcAddress(dll, IMAGE_SNAP_BY_ORDINAL(n->u1.Ordinal) ? reinterpret_cast<const char*>(IMAGE_ORDINAL(n->u1.Ordinal))
                                             : reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(g_b + n->u1.AddressOfData)->Name);
            DWORD old; VirtualProtect(&a->u1.Function, 8, PAGE_READWRITE, &old);
            a->u1.Function = p ? reinterpret_cast<ULONGLONG>(p) : reinterpret_cast<ULONGLONG>(&MissingImport);
        }
    }
    return true;
}
static void WriteJmp(unsigned char* at, const void* to) { at[0] = 0xff; at[1] = 0x25; memset(at + 2, 0, 4); memcpy(at + 6, &to, 8); }
struct Patch { unsigned char* at; unsigned char orig[16]; size_t n; };
static std::vector<Patch> g_patches;
static void* Inline(void* target, void* detour, size_t n) {
    auto* t = static_cast<unsigned char*>(target);
    auto* tr = static_cast<unsigned char*>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    memcpy(tr, t, n); WriteJmp(tr + n, t + n);
    Patch p{ t, {}, n }; memcpy(p.orig, t, n); g_patches.push_back(p);
    DWORD old; VirtualProtect(t, n, PAGE_EXECUTE_READWRITE, &old); WriteJmp(t, detour);
    return tr;
}
static void Unpatch() { for (auto it = g_patches.rbegin(); it != g_patches.rend(); ++it) memcpy(it->at, it->orig, it->n); g_patches.clear(); }
static int g_refuse = -1, g_hooks = 0;
static std::vector<std::string> g_log;
static void F_Log(const char* f, ...) { char b[4096]; va_list ap; va_start(ap, f); vsnprintf(b, sizeof b, f, ap); va_end(ap); g_log.push_back(b); }
static bool F_Info(HookImageId im, HookImageInfo* o) {
    if (im != (g_is12 ? kHookImageExeDx12 : kHookImageExeDx11)) return false;
    o->image = im; o->base = reinterpret_cast<uintptr_t>(g_b); o->imageSize = g_size; return true;
}
// the bodies of these three need the running game; the test supplies what happens inside them
static void (*g_body)() = nullptr;
static uint64_t __fastcall T_Input(void*, void*) { if (g_body) g_body(); return 0x1234; }
static uint64_t __fastcall T_Enabled(void*, void*, void*, void*) { if (g_body) g_body(); return 0x5678; }
static float g_delta; static bool g_flag;
static uint64_t __fastcall T_Update(void*, float d, bool f) { g_delta = d; g_flag = f; if (g_body) g_body(); return 0x9abc; }
static bool g_shut = false;
static uint64_t __fastcall T_Shutdown(void*) { g_shut = true; return 0; }
static bool F_Hook(void* t, void* det, void** o) {
    for (int i = 0; i < mq::kRangeCount; ++i) if (t == g_b + g_tg->r[i].rva) {
        if (i == g_refuse) return false;
        ++g_hooks;
        if (i == mq::kR_GetStatement) { *o = Inline(t, det, 15); return true; }
        if (i == mq::kR_ProcessInput) *o = reinterpret_cast<void*>(&T_Input);
        else if (i == mq::kR_EnabledMods) *o = reinterpret_cast<void*>(&T_Enabled);
        else if (i == mq::kR_UIUpdate) *o = reinterpret_cast<void*>(&T_Update);
        else if (i == mq::kR_CompareNoCase) *o = Inline(t, det, 15);
        else if (i == mq::kR_Shutdown) *o = reinterpret_cast<void*>(&T_Shutdown);
        else return false;
        return true;
    }
    return false;
}
static void* F_Query(const char* n) {
    if (!strcmp(n, "Log")) return reinterpret_cast<void*>(&F_Log);
    if (!strcmp(n, "InstallHook")) return reinterpret_cast<void*>(&F_Hook);
    if (!strcmp(n, "GetImageInfo")) return reinterpret_cast<void*>(&F_Info);
    return nullptr;
}
static HookContext g_ctx = { sizeof(HookContext), CIV6_HOOK_API_VERSION, &F_Query };
static void WriteFileW2(const std::wstring& p, const std::string& s) { HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); DWORD w; WriteFile(h, s.data(), static_cast<DWORD>(s.size()), &w, nullptr); CloseHandle(h); }
static std::string ReadAll(const std::wstring& p) { std::string s; HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, 1, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return s; char b[65536]; DWORD g; while (ReadFile(h, b, sizeof b, &g, nullptr) && g) s.append(b, g); CloseHandle(h); return s; }

static LONG WINAPI Crash(EXCEPTION_POINTERS* e) {
    printf("FAIL  crash %08lx at %p (exe rva 0x%llx) access %llx\n", e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress,
           reinterpret_cast<unsigned long long>(e->ExceptionRecord->ExceptionAddress) - 0x140000000ull, static_cast<unsigned long long>(e->ExceptionRecord->ExceptionInformation[1]));
    void* fr[12]; const USHORT n = CaptureStackBackTrace(0, 12, fr, nullptr); for (int i = 0; i < n; ++i) printf("      %p\n", fr[i]);
    const auto* sp = reinterpret_cast<const uintptr_t*>(e->ContextRecord->Rsp); for (int i = 0; i < 60; ++i) if (sp[i] > 0x140001000 && sp[i] < 0x141000000) printf("      stack exe 0x%llx\n", sp[i] - 0x140000000ull);
    return EXCEPTION_EXECUTE_HANDLER;
}

// ---- the game's database objects ----
typedef void*(*FnCreate)(const char*, int, void*);
static FnCreate g_create;
struct Cache { void* conn; void *b, *e, *c, *x; };
static unsigned char g_service[0x4000];
static Cache& Svc() { return *reinterpret_cast<Cache*>(g_service + 0x40); }
template <class R, class... A> static R V(void* o, size_t slot, A... a) { return reinterpret_cast<R(__fastcall*)(void*, A...)>((*reinterpret_cast<void***>(o))[slot / 8])(o, a...); }
static Statement* Get(Cache& c, const char* sql) { return Fn<Statement*(__fastcall*)(Cache*, const char*)>(g_tg->r[mq::kR_GetStatement].rva)(&c, sql); }
static int One(Cache& c, const char* sql, int a = 0, int b = 0, int binds = 0) {   // -1 = no row
    Statement* s = Get(c, sql); if (!s) return -2;
    if (binds > 0) V<int, int, int>(s, 0x58, 1, a); if (binds > 1) V<int, int, int>(s, 0x58, 2, b);
    const int r = V<bool>(s, 0x20) ? V<int, int>(s, 0x110, 0) : -1; Reset(s); return r;
}
static std::vector<int> g_out;
static void Walk() {   // what the pages do: list, then several single queries per mod, all game code
    g_out.clear(); int* list[4] = {};
    Fn<void(__fastcall*)(void*, void*)>(g_tg->r[mq::kR_ModList].rva)(g_service, list);
    int group = 0; Fn<bool(__fastcall*)(void*, int*)>(g_t.group)(g_service, &group); g_out.push_back(group);
    for (int* p = list[0]; p != list[1]; ++p) {
        int v = -7; g_out.push_back(*p);
        for (int k = 0; k < 3; ++k) { g_out.push_back(Fn<bool(__fastcall*)(void*, int*)>(g_t.exists)(g_service, p)); Fn<bool(__fastcall*)(void*, int*, int*)>(g_t.version)(g_service, p, &v); g_out.push_back(v); }
    }
}
static const char kSet[] = "INSERT OR REPLACE INTO ModGroupItems(ModGroupRowId, ModRowId, Disabled) VALUES(?,?,1)";
static const char kClr[] = "INSERT OR REPLACE INTO ModGroupItems(ModGroupRowId, ModRowId, Disabled) VALUES(?,?,0)";
static const char kGet[] = "SELECT Disabled FROM ModGroupItems WHERE ModGroupRowId = ? AND ModRowId = ?";
static const char kSp[] = "SAVEPOINT t", kRel[] = "RELEASE t", kBack[] = "ROLLBACK TO t";
static Cache g_other; static int g_grp, g_mod; static bool g_writeOk, g_pinSeen, g_rollOk, g_nested;
static void WriteBody() {
    Walk(); g_pinSeen = t_scope && t_scope->pin && g_pinOwner;
    One(Svc(), kSet, g_grp, g_mod, 2); g_writeOk = One(Svc(), kGet, g_grp, g_mod, 2) == 1 && One(g_other, kGet, g_grp, g_mod, 2) == 1;
    One(Svc(), kClr, g_grp, g_mod, 2); g_writeOk = g_writeOk && One(g_other, kGet, g_grp, g_mod, 2) == 0 && t_scope->pin;
    One(Svc(), kSp); One(Svc(), kSet, g_grp, g_mod, 2); One(Svc(), kBack); One(Svc(), kRel); g_rollOk = One(Svc(), kGet, g_grp, g_mod, 2) == 0 && One(g_other, kGet, g_grp, g_mod, 2) == 0;
    One(Svc(), kSp); One(Svc(), kSet, g_grp, g_mod, 2); One(Svc(), kRel); g_rollOk = g_rollOk && One(g_other, kGet, g_grp, g_mod, 2) == 1;
    Walk();
}
static void NestBody() { Statement* p = nullptr; Walk(); p = t_scope->pin; auto old = g_body; g_body = nullptr; Detour_EnabledMods(nullptr, nullptr, nullptr, nullptr); g_body = old; g_nested = p && t_scope && t_scope->pin == p; }
static void ThrowBody() { Walk(); RaiseException(0xE0001234, 0, 0, nullptr); }
static bool Guarded() { __try { Detour_ProcessInput(nullptr, nullptr); } __except (EXCEPTION_EXECUTE_HANDLER) { return true; } return false; }
static void ShutBody() { Walk(); g_pinSeen = t_scope->pin != nullptr; Detour_Shutdown(nullptr); g_pinSeen = g_pinSeen && !t_scope->pin && !g_pinOwner && g_shut; }
static double Best(void (*f)(), int n) { double b = 1e9; for (int i = 0; i < n; ++i) { const long long t = Qpc(); f(); b = (std::min)(b, Ms(Qpc() - t)); } return b; }
static void InputWalk() { g_body = &Walk; Detour_ProcessInput(nullptr, nullptr); }

int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0); SetUnhandledExceptionFilter(&Crash);
    LARGE_INTEGER q; QueryPerformanceFrequency(&q); g_qpcFreq = q.QuadPart;
    if (argc < 4) return 2;
    g_is12 = wcsstr(argv[1], L"DX12") != nullptr; g_tg = g_is12 ? &mq::kTargetsDX12 : &mq::kTargetsDX11; g_t = g_is12 ? kT12 : kT11;
    HMODULE db = LoadLibraryW(argv[2]);
    if (!db || !MapExe(argv[1])) { printf("cannot load\n"); return 2; }
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp); const std::wstring dir = std::wstring(tmp) + L"modquery_";
    const std::wstring dbw = dir + L"copy.sqlite", ini = dir + L"t.ini", log = dir + L"t.log"; CopyFileW(argv[3], dbw.c_str(), FALSE); DeleteFileW(log.c_str());
    char dbp[MAX_PATH * 3]; WideCharToMultiByte(CP_UTF8, 0, dbw.c_str(), -1, dbp, sizeof dbp, nullptr, nullptr);
    reinterpret_cast<bool(*)()>(GetProcAddress(db, "?Initialize@Database@@YA_NXZ"))();
    g_create = reinterpret_cast<FnCreate>(GetProcAddress(db, "?CreateConnection@Database@@YAPEAVIDatabaseConnection1@1@PEBDHPEAVIDatabaseLogger@1@@Z"));
    void* conn = g_create(dbp, 2, nullptr); g_other.conn = g_create(dbp, 2, nullptr);
    *reinterpret_cast<void**>(g_service + 0x30) = conn; Svc().conn = conn;

    Walk(); const std::vector<int> van = g_out; const double tv = Best(&Walk, 5);
    g_grp = van[0]; g_mod = van[1];
    Check(van.size() > 700, "game code reads the database copy: %zu mods, %zu values", (van.size() - 1) / 7, van.size());

    g_iniPathOverride = ini; g_logPathOverride = log;
    WriteFileW2(ini, "[Civ6Perf_ModQuery]\r\nEnable=0\r\n");
    Check(OnLoad(&g_ctx) == 1 && !g_hooks && !g_active, "Enable=0: nothing hooked"); g_installed = false;
    WriteFileW2(ini, ReadAll(L"..\\..\\Civ6PerformancePlugins\\Binaries\\Win64\\Plugins\\Global\\Civ6Perf_ModQuery.ini"));
    { unsigned char* c = g_b + g_tg->r[mq::kR_EnabledMods].rva + 100; DWORD old; VirtualProtect(c, 1, PAGE_EXECUTE_READWRITE, &old); *c ^= 1;
      Check(OnLoad(&g_ctx) == 0 && !g_hooks && !g_active, "one changed byte in the game code: nothing hooked"); *c ^= 1; }
    for (int r : { int(mq::kR_GetStatement), int(mq::kR_Shutdown), int(mq::kR_EnabledMods), int(mq::kR_ProcessInput), int(mq::kR_UIUpdate), int(mq::kR_CompareNoCase) }) {
        g_refuse = r; g_installed = false; g_origGetStatement = nullptr; OnLoad(&g_ctx); Walk();
        Check(!g_active && g_out == van, "loader refuses hook %d: inactive, same results", r); Unpatch(); }
    g_refuse = -1; g_installed = false; g_hooks = 0;
    WriteFileW2(ini, "[Civ6Perf_ModQuery]\r\nEnable=2\r\n"); OnLoad(&g_ctx); InputWalk();
    Check(g_active == 2 && g_out == van && !g_pinOwner, "Enable=2: measuring only, same results"); const double t2 = Best(&InputWalk, 5); Unpatch();
    g_installed = false; g_hooks = 0; WriteFileW2(ini, ReadAll(L"..\\..\\Civ6PerformancePlugins\\Binaries\\Win64\\Plugins\\Global\\Civ6Perf_ModQuery.ini"));
    Check(OnLoad(&g_ctx) == 1 && g_active == 1 && g_hooks == 6, "shipped ini: active, 6 hooks"); OnLoad(&g_ctx); Check(g_hooks == 6, "second OnLoad does not hook again");

    g_body = &Walk; const uint64_t r1 = Detour_ProcessInput(nullptr, nullptr); const bool a = g_out == van; const uint64_t r2 = Detour_EnabledMods(nullptr, nullptr, nullptr, nullptr);
    const bool b = g_out == van; const uint64_t r3 = Detour_UIUpdate(nullptr, 0.25f, true);
    Check(a && b && g_out == van && r1 == 0x1234 && r2 == 0x5678 && r3 == 0x9abc && g_delta == 0.25f && g_flag, "inside all three scopes: results equal to the unpatched game, return values kept");
    Check(!t_scope && !g_pinOwner, "nothing left open after the scopes");
    const double tf = Best(&InputWalk, 10);
    Check(tf * 5 < tv, "time for %zu queries: game %.2f ms (%.1f us each), measuring %.2f ms -> plugin %.2f ms (%.1f us each)", (van.size() - 1) / 7 * 6 + 2, tv, tv * 1000 / ((van.size() - 1) / 7 * 6), t2, tf, tf * 1000 / ((van.size() - 1) / 7 * 6));
    {   // the path comparison: same answer as the game's function for random strings, much faster on Workshop paths
        const wchar_t abc[] = { L'a', L'A', L'b', L'B', L'\\', L'/', L'0', L'3', L'9', L'z', L'Z', L'[', L'\u00e9', L'\u00c9', L'\u0130', L'\u0131', L'\u4e2d', L'\uff21', L'\uff41', L'\0' };
        uint32_t seed = 7; auto rnd = [&](uint32_t m) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % m; };
        int bad = 0, eq = 0, lt = 0, gt = 0; const int N = 400000;
        for (int i = 0; i < N; ++i) {
            wchar_t x[13] = {}, y[13] = {}; const uint32_t len = rnd(13), sim = rnd(4);
            for (uint32_t k = 0; k < len; ++k) { x[k] = abc[rnd(rnd(3) ? 19 : 20)]; y[k] = rnd(12) < sim * 4 ? x[k] : abc[rnd(20)]; if (rnd(6) == 0 && y[k] == L'a') y[k] = L'A'; }
            const size_t n = rnd(14); const int o = g_origCompareNoCase(x, y, n), f = Detour_CompareNoCase(x, y, n);
            bad += o != f; eq += o == 0; lt += o < 0; gt += o > 0; }
        Check(!bad && eq > 1000 && lt > 1000 && gt > 1000, "path comparison: %d random pairs, same answer as the game (%d equal, %d less, %d greater)", N, eq, lt, gt);
        std::vector<std::wstring> dirs; for (int i = 0; i < 210; ++i) dirs.push_back(L"C:\\Program Files (x86)\\Steam\\steamapps\\workshop\\content\\289070\\" + std::to_wstring(873246701u + i * 9500123u));
        auto find = [&](FnCompareNoCase f) { size_t sum = 0; for (auto& m : dirs) { const std::wstring p = m + L"\\Some.modinfo"; for (size_t k = 0; k < dirs.size(); ++k) if (!f(dirs[k].c_str(), p.c_str(), dirs[k].size())) { sum += k; break; } } return sum; };
        long long t = Qpc(); const size_t so = find(g_origCompareNoCase); const double mo = Ms(Qpc() - t); t = Qpc(); const size_t sf = find(&Detour_CompareNoCase); const double mf = Ms(Qpc() - t);
        Check(so == sf && mf * 10 < mo, "path comparison: 210 mods against 210 Workshop folders: game %.1f ms -> plugin %.2f ms", mo, mf);
    }
    g_body = &WriteBody; Detour_ProcessInput(nullptr, nullptr);
    Check(g_pinSeen && g_writeOk, "writes inside a scope: committed at once, visible to a second connection, statement still open");
    Check(g_rollOk, "savepoint, rollback and release inside a scope work");
    Check(One(g_other, kClr, g_grp, g_mod, 2) == -1 && One(Svc(), kGet, g_grp, g_mod, 2) == 0, "after the scope another connection can write: no lock left");
    g_body = &NestBody; Detour_ProcessInput(nullptr, nullptr); Check(g_nested && !g_pinOwner, "nested call keeps the outer scope");
    g_body = &ThrowBody; Check(Guarded() && !t_scope && !g_pinOwner, "exception through a scope: statement released"); g_body = &Walk;
    { bool ok = false; InterlockedExchange(&g_pinOwner, 99); Detour_ProcessInput(nullptr, nullptr); ok = g_out == van && g_pinOwner == 99; InterlockedExchange(&g_pinOwner, 0); Check(ok, "statement in use by another thread: left alone, same results"); }
    g_body = &ShutBody; Detour_ProcessInput(nullptr, nullptr); Check(g_pinSeen && !g_active, "database shutdown inside a scope: released first, then inactive");
    g_body = &Walk; Detour_ProcessInput(nullptr, nullptr); Check(g_out == van && !g_pinOwner, "after shutdown: plain game behaviour");
    // free the cached statements like the game does and close: the file must be free again
    for (Cache* c : { &Svc(), &g_other }) { struct E { const char* k; void* s; }; for (E* e = static_cast<E*>(c->b); e != static_cast<E*>(c->e); ++e) V<void>(e->s, 0x8);
        V<void>(c->conn, 0x10); V<void>(c->conn, 0x8); }
    Check(DeleteFileW(dbw.c_str()) != 0, "statements freed with the game's cache, database closes, file is free");
    const std::string l = ReadAll(log); const size_t at = l.find("input: ");
    Check(at != std::string::npos, "log line: %s", at == std::string::npos ? "" : l.substr(at, l.find('\r', at) - at).c_str());
    DeleteFileW(ini.c_str()); DeleteFileW(log.c_str());
    printf(g_fail ? "\n%d FAILED\n" : "\nall passed\n", g_fail);
    return g_fail ? 1 : 0;
}
