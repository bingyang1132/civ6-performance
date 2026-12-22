// Offline test: maps a game executable from disk as an image (it is never started: no entry point, no window),
// binds its system imports, and runs the game's OWN stream / header-parser code on COPIES of save files, first
// unpatched, then through the plugin's detours. Usage: test_savelist EXE SAVE [SAVE...]
#include "../src/Civ6Perf_SaveList.cpp"
#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>
static int g_fail = 0;
static void Check(bool ok, const char* fmt, ...) {
    va_list ap; va_start(ap, fmt); printf(ok ? "ok    " : "FAIL  "); vprintf(fmt, ap); printf("\n"); va_end(ap);
    if (!ok) ++g_fail;
}
static unsigned char* g_b; static size_t g_size; static bool g_is12;
static const sl::ExeTargets* g_tg;
struct TestRvas { uint32_t open, magic, close, mapCtor, mapDtor; };
static const TestRvas kT11 = { 0x991b20, 0x169bb0, 0x991af0, 0x7a4ce0, 0x7a4e00 }, kT12 = { 0x9a0510, 0x16a4f0, 0x9a04d0, 0x7a60d0, 0x7a61f0 };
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
// ---- fake loader with a real inline patch (whole instructions, no rip-relative ones in the stolen bytes) ----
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
struct Rec { uint64_t off, len, got, pos, hash; uint32_t rc; bool operator==(const Rec& o) const { return !memcmp(this, &o, 44); } };
static std::vector<Rec>* g_trace = nullptr;
static bool g_refuseHeader = false;
static std::vector<std::string> g_log;
static std::vector<std::wstring> g_files;
static void F_Log(const char* f, ...) { char b[4096]; va_list ap; va_start(ap, f); vsnprintf(b, sizeof b, f, ap); va_end(ap); g_log.push_back(b); }
static bool F_Info(HookImageId im, HookImageInfo* o) {
    if (im != (g_is12 ? kHookImageExeDx12 : kHookImageExeDx11)) return false;
    o->image = im; o->base = reinterpret_cast<uintptr_t>(g_b); o->imageSize = g_size; return true;
}
struct ParseOut { uint32_t magic; uint64_t streamPos, filePos, osPos, count; std::string top; };
static ParseOut Parse(const std::wstring& path);
static void T_Query() { for (auto& f : g_files) Parse(f); }
static bool F_Hook(void* t, void* det, void** o) {
    if (t == g_b + g_tg->r[sl::kR_ReadFileAt].rva) { *o = Inline(t, det, 14); return true; }
    if (t == g_b + g_tg->r[sl::kR_ReadHeader].rva) { if (g_refuseHeader) return false; *o = Inline(t, det, 15); return true; }
    if (t == g_b + g_tg->r[sl::kR_ProcessQuery].rva) { *o = reinterpret_cast<void*>(&T_Query); return true; }
    return false;
}
static void* F_Query(const char* n) {
    if (!strcmp(n, "Log")) return reinterpret_cast<void*>(&F_Log);
    if (!strcmp(n, "InstallHook")) return reinterpret_cast<void*>(&F_Hook);
    if (!strcmp(n, "GetImageInfo")) return reinterpret_cast<void*>(&F_Info);
    return nullptr;
}
static HookContext g_ctx = { sizeof(HookContext), CIV6_HOOK_API_VERSION, &F_Query };

// trace of everything the parser receives: patched in front of ReadFileAt (vanilla run) or around the detour
static FnReadFileAt g_next = nullptr;
static uint32_t __fastcall T_Trace(GameFile* f, uint64_t off, uint64_t len, void* dst, uint64_t* got) {
    uint64_t g = 0xdead; const uint32_t rc = g_next(f, off, len, dst, &g);
    if (got && g != 0xdead) *got = g;
    if (g_trace) { Rec r{}; r.off = off; r.len = len; r.got = g; r.pos = f->position; r.rc = rc;
        r.hash = g == 0xdead ? 0 : Fnv1a64(static_cast<unsigned char*>(dst), static_cast<size_t>(g)); g_trace->push_back(r); }
    return rc;
}
static void Dump(const unsigned char* map, std::string* out, uint64_t* count) {   // top-level red-black tree in order
    struct N { N *r, *l, *p; uint64_t c; };
    auto* anchor = reinterpret_cast<const N*>(map + 0x30);
    std::vector<const N*> st; const N* cur = anchor->p;
    while (cur || !st.empty()) {
        while (cur) { st.push_back(cur); cur = cur->l; }
        cur = st.back(); st.pop_back(); ++*count;
        auto* b = reinterpret_cast<const unsigned char*>(cur);
        const uint32_t key = *reinterpret_cast<const uint32_t*>(b + 0x20), type = *reinterpret_cast<const uint32_t*>(b + 0x28);
        const uint32_t cnt = *reinterpret_cast<const uint32_t*>(b + 0x38), fl = *reinterpret_cast<const uint32_t*>(b + 0x3c);
        out->append(reinterpret_cast<const char*>(&key), 4); out->append(reinterpret_cast<const char*>(&type), 4);
        out->append(reinterpret_cast<const char*>(&cnt), 4); out->append(reinterpret_cast<const char*>(&fl), 4);
        const void* v = *reinterpret_cast<void* const*>(b + 0x30);
        if ((fl >> 24 & 0x7f) == 0x21) out->append(static_cast<const char*>(v), static_cast<size_t>(fl & 0xffffff) * cnt);
        else if ((fl >> 24 & 0x5f) == 0) out->append(reinterpret_cast<const char*>(&v), 8);
        cur = cur->r;
    }
}
static bool g_dump = true;
static ParseOut Parse(const std::wstring& path) {   // what the game's directory scan does per file
    ParseOut o{};
    alignas(16) unsigned char stream[0x100] = {}, map[0x100] = {};
    Fn<void*(__fastcall*)(void*)>(g_tg->r[sl::kR_StreamCtor].rva)(stream);
    if (Fn<int(__fastcall*)(void*, const wchar_t*)>(g_t.open)(stream, path.c_str())) { o.magic = 99; return o; }
    Fn<void*(__fastcall*)(void*)>(g_t.mapCtor)(map);
    o.magic = Fn<uint32_t(__fastcall*)(void*)>(g_t.magic)(stream);
    if (!o.magic) Fn<uint64_t(__fastcall*)(void*, void*)>(g_tg->r[sl::kR_ReadHeader].rva)(stream, map);
    o.streamPos = *reinterpret_cast<uint64_t*>(stream + 0x60);
    auto* f = reinterpret_cast<GameFile*>(stream + 8);
    o.filePos = f->position;
    if (g_dump) { LARGE_INTEGER z{}, p{}; SetFilePointerEx(f->handle, z, &p, FILE_CURRENT); o.osPos = static_cast<uint64_t>(p.QuadPart); Dump(map, &o.top, &o.count); }
    Fn<void(__fastcall*)(void*)>(g_t.mapDtor)(map);
    Fn<void(__fastcall*)(void*)>(g_t.close)(stream);
    return o;
}
static bool Same(const ParseOut& a, const ParseOut& b) {
    return a.magic == b.magic && a.streamPos == b.streamPos && a.filePos == b.filePos && a.osPos == b.osPos && a.count == b.count && a.top == b.top;
}
static double Best(int rounds) {
    double best = 1e9; g_dump = false;
    for (int i = 0; i < rounds; ++i) { const long long t = Qpc(); for (auto& f : g_files) Parse(f); best = (std::min)(best, Ms(Qpc() - t)); }
    g_dump = true; return best;
}
static void Unpatch() { for (auto it = g_patches.rbegin(); it != g_patches.rend(); ++it) memcpy(it->at, it->orig, it->n); g_patches.clear(); }
static void WriteFileW2(const std::wstring& p, const std::string& s) { HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); DWORD w; WriteFile(h, s.data(), static_cast<DWORD>(s.size()), &w, nullptr); CloseHandle(h); }
static std::string ReadAll(const std::wstring& p) { std::string s; HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, 1, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return s; char b[65536]; DWORD g; while (ReadFile(h, b, sizeof b, &g, nullptr) && g) s.append(b, g); CloseHandle(h); return s; }

static LONG WINAPI Crash(EXCEPTION_POINTERS* e) {
    printf("FAIL  crash %08lx at %p (exe rva 0x%llx) access %llx\n", e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress,
           reinterpret_cast<unsigned long long>(e->ExceptionRecord->ExceptionAddress) - 0x140000000ull, static_cast<unsigned long long>(e->ExceptionRecord->ExceptionInformation[1]));
    void* fr[12]; const USHORT n = CaptureStackBackTrace(0, 12, fr, nullptr); for (int i = 0; i < n; ++i) printf("      %p\n", fr[i]);
    const auto* sp = reinterpret_cast<const uintptr_t*>(e->ContextRecord->Rsp); for (int i = 0; i < 60; ++i) if (sp[i] > 0x140001000 && sp[i] < 0x141000000) printf("      stack exe 0x%llx\n", sp[i] - 0x140000000ull);
    return EXCEPTION_EXECUTE_HANDLER;
}
int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetUnhandledExceptionFilter(&Crash);
    LARGE_INTEGER q; QueryPerformanceFrequency(&q); g_qpcFreq = q.QuadPart;
    if (argc < 3) return 2;
    g_is12 = wcsstr(argv[1], L"DX12") != nullptr; g_tg = g_is12 ? &sl::kTargetsDX12 : &sl::kTargetsDX11; g_t = g_is12 ? kT12 : kT11;
    if (!MapExe(argv[1])) return 2;
    {   // the one static object the parser needs (Data::VariantManager default): run its initializer, without the final jmp atexit
        const uint32_t init = g_is12 ? 0xef60u : 0xef40u; unsigned char* j = g_b + init + 0x87; DWORD old;
        if (*j != 0xe9) return 2;
        VirtualProtect(j, 1, PAGE_EXECUTE_READWRITE, &old); *j = 0xc3; Fn<void(*)()>(init)();
    }
    std::vector<std::wstring> saves(argv + 2, argv + argc);
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp); const std::wstring dir = std::wstring(tmp) + L"civ6perf_savelist_test_";
    // broken inputs: cut at awkward places (inside the first block, around block borders, inside a record)
    std::vector<std::wstring> all = saves;
    const std::string first = ReadAll(saves[0]);
    // (longer cuts make the game's own parser loop for ever on garbage counts; short files are covered by the random reads below)
    for (size_t cut : { size_t(0), size_t(3) }) {
        const std::wstring p = dir + L"cut" + std::to_wstring(cut); WriteFileW2(p, first.substr(0, cut)); all.push_back(p); }
    { const std::wstring p = dir + L"notasave"; WriteFileW2(p, std::string(5000, 'x')); all.push_back(p); }
    all.push_back(dir + L"missing");

    // vanilla run
    std::vector<ParseOut> van; std::vector<std::vector<Rec>> vanT(all.size());
    g_next = reinterpret_cast<FnReadFileAt>(Inline(g_b + g_tg->r[sl::kR_ReadFileAt].rva, reinterpret_cast<void*>(&T_Trace), 14));
    for (size_t i = 0; i < all.size(); ++i) { g_trace = &vanT[i]; van.push_back(Parse(all[i])); }
    g_trace = nullptr; Unpatch();
    g_files = saves; const double tv = Best(8);
    Check(van[0].count > 10 && van[0].magic == 0, "game code parses a real save: %llu top-level records, %zu reads, header ends at %llu", van[0].count, vanT[0].size(), van[0].streamPos);

    // changed code / refused hook / Enable=0 -> nothing active
    const std::wstring ini = dir + L"t.ini", log = dir + L"t.log"; DeleteFileW(log.c_str());
    g_iniPathOverride = ini; g_logPathOverride = log;
    WriteFileW2(ini, "[Civ6Perf_SaveList]\r\nEnable=0\r\n");
    Check(OnLoad(&g_ctx) == 1 && g_patches.empty() && !g_fast, "Enable=0: nothing hooked"); g_installed = false;
    WriteFileW2(ini, ReadAll(L"..\\..\\Civ6PerformancePlugins\\Binaries\\Win64\\Plugins\\Global\\Civ6Perf_SaveList.ini"));
    { unsigned char* c = g_b + g_tg->r[sl::kR_ValueParse].rva + 100; DWORD old; VirtualProtect(c, 1, PAGE_EXECUTE_READWRITE, &old); *c ^= 1;
      Check(OnLoad(&g_ctx) == 0 && g_patches.empty() && !g_fast, "one changed byte in the game code: nothing hooked"); *c ^= 1; }
    g_refuseHeader = true;
    Check(OnLoad(&g_ctx) == 1 && !g_fast, "loader refuses ReadHeader: fast path off"); g_installed = false; Unpatch(); g_refuseHeader = false;
    Check(OnLoad(&g_ctx) == 1 && g_fast && g_verifyLeft == 0 && g_patches.size() == 2, "shipped ini: active, Verify=0");
    const size_t np = g_patches.size(); Check(OnLoad(&g_ctx) == 1 && g_patches.size() == np, "second OnLoad does not hook again");

    // fast run: same delivered bytes, counts, positions and result, for every file; plain and Verify
    unsigned char* site = g_b + g_tg->r[sl::kR_ReadFileAt].rva;
    for (int mode = 0; mode < 2; ++mode) {
        g_verifyLeft = mode ? 1000 : 0;
        g_next = &Detour_ReadFileAt; WriteJmp(site, reinterpret_cast<void*>(&T_Trace));
        int bad = 0; size_t reads = 0;
        for (size_t i = 0; i < all.size(); ++i) {
            std::vector<Rec> t; g_trace = &t; const ParseOut o = Parse(all[i]); g_trace = nullptr; reads += t.size();
            if (!Same(o, van[i]) || !(t == vanT[i])) { ++bad; printf("      differs: file %zu\n", i); }
        }
        WriteJmp(site, reinterpret_cast<void*>(&Detour_ReadFileAt));
        Check(!bad && g_fast && !g_mismatches, "%s: %zu files (4 broken ones), %zu reads: bytes, counts, positions and results equal to the unpatched game", mode ? "Verify" : "fast", all.size(), reads);
    }
    g_verifyLeft = 0;
    const double tf = Best(8);
    Check(tf * 5 < tv, "time for %zu saves: game %.1f ms (%.1f per save) -> plugin %.1f ms (%.2f per save); 36 saves: %.0f -> %.0f ms", saves.size(), tv, tv / saves.size(), tf, tf / saves.size(), tv / saves.size() * 36, tf / saves.size() * 36);

    // random reads (forward, backward, across block borders and the end of the file) on short files: detour == original
    { int bad = 0; long n = 0; uint32_t seed = 12345; auto rnd = [&](uint32_t m) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % m; };
      for (size_t size : { size_t(0), size_t(5), size_t(4096), size_t(65535), size_t(65536), size_t(65537), size_t(140000) }) {
        const std::wstring p = dir + L"rnd"; WriteFileW2(p, first.substr(0, size));
        GameFile f{ CreateFileW(p.c_str(), GENERIC_READ, 1, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr), 1, 1, 0 }, g = f;
        g.handle = CreateFileW(p.c_str(), GENERIC_READ, 1, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        std::vector<unsigned char> blk(kBlock); Scope sc{}; sc.block = blk.data(); sc.file = &f; uint64_t pos = 0;
        for (int i = 0; i < 20000; ++i, ++n) {
            const uint64_t len = rnd(20) == 0 ? rnd(20000) : rnd(12);
            if (rnd(50) == 0) pos = rnd(static_cast<uint32_t>(size + 100));
            static char x[20000], y[20000]; memset(x, 7, static_cast<size_t>(len)); memset(y, 7, static_cast<size_t>(len)); uint64_t gx = 77, gy = 77;
            t_scope = &sc; const uint32_t rx = Detour_ReadFileAt(&f, pos, len, x, &gx); t_scope = nullptr;
            const uint32_t ry = g_origReadFileAt(&g, pos, len, y, &gy);
            if (rx != ry || gx != gy || f.position != g.position || memcmp(x, y, static_cast<size_t>(len))) ++bad;
            if (gy != 77) pos += gy; }
        CloseHandle(f.handle); CloseHandle(g.handle); DeleteFileW(p.c_str()); }
      Check(bad == 0, "%ld random reads on 7 file sizes: return code, bytes, count and position equal to the original", n); }

    // several threads at once, and reads of other files / outside a header stay original
    { std::atomic<int> bad{ 0 }; std::vector<std::thread> th;
      for (int k = 0; k < 6; ++k) th.emplace_back([&, k] { for (int r = 0; r < 10; ++r) { const size_t i = (k + r) % all.size(); if (!Same(Parse(all[i]), van[i])) ++bad; } });
      for (auto& t : th) t.join(); Check(bad == 0, "6 threads in parallel: same results"); }
    Check(t_scope == nullptr, "no scope left behind");
    // injected mismatch: the original bytes win and the fast path switches off
    { Scope s{}; std::vector<unsigned char> blk(kBlock, 0xEE); s.block = blk.data(); GameFile f{ CreateFileW(saves[0].c_str(), GENERIC_READ, 1, nullptr, OPEN_EXISTING, 0, nullptr), 1, 1, 0 };
      s.file = &f; s.size = kBlock; s.verify = true; t_scope = &s; char b[4] = {}; uint64_t g = 0; const uint32_t rc = Detour_ReadFileAt(&f, 0, 4, b, &g); t_scope = nullptr; CloseHandle(f.handle);
      Check(rc == 0 && g == 4 && !memcmp(b, "CIV6", 4) && !g_fast && g_mismatches == 1, "injected mismatch: original bytes returned, fast path off");
      Check(Same(Parse(saves[0]), van[0]), "after switching off: game behaviour"); g_fast = 1; g_mismatches = 0; }
    Detour_ProcessQuery();
    const std::string l = ReadAll(log); const size_t at = l.rfind("list query:"); 
    Check(at != std::string::npos, "log line: %s", at == std::string::npos ? "" : l.substr(at, l.find('\r', at) - at).c_str());
    for (size_t i = saves.size(); i < all.size(); ++i) DeleteFileW(all[i].c_str());
    DeleteFileW(ini.c_str()); DeleteFileW(log.c_str());
    printf(g_fail ? "\n%d FAILED\n" : "\nall passed\n", g_fail);
    return g_fail ? 1 : 0;
}
