// Offline test: maps a game executable from disk (never started), binds its system imports and calls its functions.
// The game's own constructor makes the terrain object, the hooked function fills it, the game's own readers walk the
// list and the game's own destructor frees it. The game's aligned heap calls are recorded.
// Usage: test_terrain EXE [random maps]
#include "../src/Civ6Perf_Terrain.cpp"
#include <map>
#include <vector>

static int g_fail = 0;
static void Check(bool ok, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    printf(ok ? "ok    " : "FAIL  ");
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
    if (!ok) ++g_fail;
}

// ---- the game's heap calls ----
static std::map<void*, size_t> g_live;
static int g_badFree = 0, g_failIn = -1;   // g_failIn = n: allocation n (0 = next) returns null
static void* __cdecl HeapAllocHook(size_t n, size_t align) {
    if (g_failIn >= 0 && g_failIn-- == 0) return nullptr;
    void* p = _aligned_malloc(n, align);
    memset(p, 0xCD, n);
    g_live[p] = n;
    return p;
}
static void __cdecl HeapFreeHook(void* p) {
    if (!p) return;
    if (!g_live.erase(p)) { ++g_badFree; return; }
    _aligned_free(p);
}

// ---- mapping ----
static unsigned char* g_b;
static size_t g_size;
static const tt::ExeTargets* g_tg;
static HookImageId g_image;
static void MissingImport() { printf("FAIL  unbound import called\n"); ExitProcess(3); }
static bool MapExe(const wchar_t* path) {
    HMODULE m = LoadLibraryExW(path, nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!m) { printf("cannot map (%lu)\n", GetLastError()); return false; }
    g_b = reinterpret_cast<unsigned char*>(m);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(g_b + reinterpret_cast<IMAGE_DOS_HEADER*>(g_b)->e_lfanew);
    g_size = nt->OptionalHeader.SizeOfImage;
    if (reinterpret_cast<uintptr_t>(g_b) != nt->OptionalHeader.ImageBase) { printf("not at its fixed base\n"); return false; }
    auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(g_b + nt->OptionalHeader.DataDirectory[1].VirtualAddress);
    for (; d->Name; ++d) {
        HMODULE dll = LoadLibraryExA(reinterpret_cast<char*>(g_b + d->Name), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        auto* n = reinterpret_cast<IMAGE_THUNK_DATA*>(g_b + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        auto* a = reinterpret_cast<IMAGE_THUNK_DATA*>(g_b + d->FirstThunk);
        for (; n->u1.AddressOfData; ++n, ++a) {
            const bool ordinal = IMAGE_SNAP_BY_ORDINAL(n->u1.Ordinal);
            const char* name = ordinal ? reinterpret_cast<const char*>(IMAGE_ORDINAL(n->u1.Ordinal)) : reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(g_b + n->u1.AddressOfData)->Name;
            void* p = dll ? reinterpret_cast<void*>(GetProcAddress(dll, name)) : nullptr;
            if (!ordinal && !strcmp(name, "_aligned_malloc")) p = reinterpret_cast<void*>(&HeapAllocHook);
            if (!ordinal && !strcmp(name, "_aligned_free")) p = reinterpret_cast<void*>(&HeapFreeHook);
            DWORD old;
            VirtualProtect(&a->u1.Function, 8, PAGE_READWRITE, &old);
            a->u1.Function = reinterpret_cast<ULONGLONG>(p ? p : reinterpret_cast<void*>(&MissingImport));
        }
    }
    return true;
}
template <class F> static F Fn(tt::RangeId id) { return reinterpret_cast<F>(g_b + g_tg->r[id].rva); }
static void WriteJmp(unsigned char* at, const void* to) { at[0] = 0xff; at[1] = 0x25; memset(at + 2, 0, 4); memcpy(at + 6, &to, 8); }
static void Poke(unsigned char* at, const void* b, size_t n) {
    DWORD old;
    VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old);
    memcpy(at, b, n);
}

// ---- stand-in loader ----
static std::vector<std::string> g_log;
static unsigned char g_hookSaved[14];
static int g_hooks = 0;
static bool g_refuseHook = false;
static void F_Log(const char* f, ...) {
    char b[2048];
    va_list ap;
    va_start(ap, f);
    vsnprintf(b, sizeof b, f, ap);
    va_end(ap);
    g_log.push_back(b);
}
static bool F_Info(HookImageId im, HookImageInfo* o) {
    if (im != g_image) return false;
    o->image = im;
    o->base = reinterpret_cast<uintptr_t>(g_b);
    o->imageSize = g_size;
    return true;
}
static bool F_Hook(void* t, void* detour, void** original) {
    if (g_refuseHook || t != Fn<void*>(tt::kR_TilePlots)) return false;
    static unsigned char* tr = static_cast<unsigned char*>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    memcpy(g_hookSaved, t, 14);   // 14 bytes = whole instructions, none rip-relative
    memcpy(tr, t, 14);
    WriteJmp(tr + 14, static_cast<unsigned char*>(t) + 14);
    unsigned char j[14];
    WriteJmp(j, detour);
    Poke(static_cast<unsigned char*>(t), j, 14);
    *original = tr;
    ++g_hooks;
    return true;
}
static void* F_Query(const char* n) {
    if (!strcmp(n, "Log")) return reinterpret_cast<void*>(&F_Log);
    if (!strcmp(n, "InstallHook")) return reinterpret_cast<void*>(&F_Hook);
    if (!strcmp(n, "GetImageInfo")) return reinterpret_cast<void*>(&F_Info);
    if (!strcmp(n, "IsImageLoaded")) return reinterpret_cast<void*>(+[](HookImageId i) { return i == g_image; });
    return nullptr;
}
static HookContext g_ctx = { sizeof(HookContext), CIV6_HOOK_API_VERSION, &F_Query };
static std::wstring g_ini;
static void Reset() {
    if (g_hooks) Poke(Fn<unsigned char*>(tt::kR_TilePlots), g_hookSaved, 14);
    g_hooks = 0;
    g_installed = false;
    g_fast = 0;
    g_origTilePlots = nullptr;
    g_refuseHook = false;
    g_log.clear();
}
static int Load(const char* body) {
    Reset();
    FILE* f = nullptr;
    if (_wfopen_s(&f, g_ini.c_str(), L"wb") || !f) { printf("cannot write the test ini\n"); ExitProcess(4); }
    fprintf(f, "[Civ6Perf_Terrain]\r\n%s", body);
    fclose(f);
    return OnLoad(&g_ctx);
}
static bool LogHas(const char* s) {
    for (auto& l : g_log) if (l.find(s) != std::string::npos) return true;
    return false;
}

// ---- random maps in an object made by the game ----
static uint32_t g_rng = 1;
static uint32_t Rnd() { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return g_rng; }
static float RndF(float a, float b) { return a + (b - a) * static_cast<float>(Rnd() % 100000) / 100000.f; }
struct Map { int W, H, wrap, tw, th; float size, ox, oy, jitter; uint32_t seed; };
struct World {
    unsigned char* c;
    std::vector<unsigned char> tiles;
    void* self[2];
    World() {
        c = static_cast<unsigned char*>(malloc(0x4000));
        memset(c, 0xCD, 0x4000);
        Fn<void*(__fastcall*)(void*)>(tt::kR_Ctor)(c);
        self[0] = nullptr;
        self[1] = c;
    }
    ~World() {
        At<void*>(c, kOffTiles) = nullptr;   // the tiles belong to this test
        Fn<void(__fastcall*)(void*)>(tt::kR_Dtor)(c);
        free(c);
    }
    void Set(const Map& m) {
        g_rng = m.seed;
        const float s = m.size, hh = s * 2 / sqrtf(3.f), axes[3][2] = { { s / 2, -hh / 4 }, { 0, hh / 2 }, { -s / 2, -hh / 4 } };
        for (int i = 0; i < 3; ++i) { memset(c + kOffAxisCol + i * 0x10, 0, 16); memcpy(c + kOffAxisCol + i * 0x10, axes[i], 8); }
        At<float>(c, kOffOrigin) = m.ox;
        At<float>(c, kOffOrigin + 4) = m.oy;
        At<int>(c, kOffPlotsWide) = m.W;
        At<int>(c, kOffPlotsHigh) = m.H;
        At<unsigned char>(c, kOffWrap) = static_cast<unsigned char>(m.wrap);
        At<int>(c, kOffTilesWide) = m.tw;
        At<int>(c, kOffTilesHigh) = m.th;
        tiles.assign(static_cast<size_t>(m.tw) * m.th * kTileSize, 0);
        At<void*>(c, kOffTiles) = tiles.data();
        for (int y = 0; y < m.th; ++y)
            for (int x = 0; x < m.tw; ++x) {
                unsigned char* t = tiles.data() + (static_cast<size_t>(y) * m.tw + x) * kTileSize;
                At<int>(t, 0) = x;
                At<int>(t, 4) = y;
                for (int k = 0; k < 4; ++k) {
                    float* q = &At<float>(t, kQuarterBox + k * kQuarterStep);
                    q[0] = m.ox - s / 2 + static_cast<float>(2 * x + (k & 1)) * s + RndF(-m.jitter, m.jitter) * s;
                    q[1] = m.oy - hh / 2 + static_cast<float>(2 * y + (k >> 1)) * hh + RndF(-m.jitter, m.jitter) * hh;
                    q[3] = q[0] + s * (1 + RndF(0, m.jitter));
                    q[4] = q[1] + hh * (1 + RndF(0, m.jitter));
                }
            }
    }
};
static Map RandomMap(uint32_t i) {
    g_rng = 777u + i * 2654435761u;
    if (!g_rng) g_rng = 1;
    for (int k = 0; k < 5; ++k) Rnd();
    const bool big = i % 40 == 0;
    Map m{};
    m.W = 1 + Rnd() % (big ? 120 : 24);
    m.H = 1 + Rnd() % (big ? 80 : 20);
    m.tw = 1 + Rnd() % (m.W / 2 + 2);
    m.th = 1 + Rnd() % (m.H / 2 + 2);
    m.wrap = Rnd() & 1;
    m.size = RndF(0.5f, 40.f);
    m.ox = RndF(-300, 300);
    m.oy = RndF(-300, 300);
    m.jitter = i % 3 ? RndF(0, i % 7 ? 0.6f : 6.f) : 0;
    m.seed = Rnd() | 1;
    return m;
}
static bool Same(World& a, World& b) {
    const auto &ra = Records(a.c), &rb = Records(b.c);
    const auto &pa = Plots(a.c), &pb = Plots(b.c);
    return ra.count == rb.count && pa.count == pb.count && ra.capacity == rb.capacity && pa.capacity == pb.capacity &&
           !memcmp(ra.data, rb.data, ra.count * 32ull) && (!pa.count || !memcmp(pa.data, pb.data, pa.count * 8ull)) &&
           (!ra.capacity || g_live[ra.data] == g_live[rb.data]) && (!pa.capacity || g_live[pa.data] == g_live[pb.data]);
}

// ---- the game's readers ----
static std::vector<uint64_t> g_seen;
static void __fastcall SeePlot(void*, uint64_t plot) { g_seen.push_back(plot); }
static void(__fastcall* g_walkTile)(void* self, void* tile);   // the plot loop of ReadTiles, run in place
static void PrepareReadTiles() {
    unsigned char* fn = Fn<unsigned char*>(tt::kR_ReadTiles);
    unsigned char *loop = fn + 0x2c0, *end = fn + 0x338, *call = fn + 0x31f;
    if (call[0] != 0xe8) { printf("FAIL  ReadTiles layout\n"); ExitProcess(5); }
    int32_t rel;
    memcpy(&rel, call + 1, 4);
    unsigned char j[14];
    WriteJmp(j, reinterpret_cast<void*>(&SeePlot));   // the consumer of each plot
    Poke(call + 5 + rel, j, 14);
    unsigned char* s = static_cast<unsigned char*>(VirtualAlloc(nullptr, 256, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    const unsigned char in[] = { 0x53, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57,   // save registers
                                 0x48, 0x81, 0xec, 0x28, 0x01, 0, 0, 0x48, 0x8d, 0xac, 0x24, 0xc0, 0, 0, 0, // frame, rbp inside it
                                 0x49, 0x89, 0xcf, 0x49, 0x89, 0xd4, 0x31, 0xf6 };                         // r15 = self, r12 = tile, rsi = 0
    const unsigned char out[] = { 0x48, 0x81, 0xc4, 0x28, 0x01, 0, 0, 0x41, 0x5f, 0x41, 0x5e, 0x41, 0x5d, 0x41, 0x5c, 0x5f, 0x5e, 0x5d, 0x5b, 0xc3 };
    memcpy(s, in, sizeof in);
    WriteJmp(s + sizeof in, loop);
    unsigned char* o = s + sizeof in + 14;
    memcpy(o, out, sizeof out);
    WriteJmp(j, o);
    Poke(end, j, 14);
    g_walkTile = reinterpret_cast<void(__fastcall*)(void*, void*)>(s);
}
static std::vector<uint64_t> Consume(World& w) {
    struct Span { int32_t count, pad; const uint64_t* first; };
    const auto quarter = Fn<Span*(__fastcall*)(void*, Span*, int64_t, int64_t)>(tt::kR_ReadQuarter);
    std::vector<uint64_t> all;
    g_seen.clear();
    const int tw = At<int>(w.c, kOffTilesWide), n = tw * At<int>(w.c, kOffTilesHigh);
    for (int t = 0; t < n; ++t) {
        for (int k = 0; k < 4; ++k) {
            Span s{};
            quarter(w.self, &s, static_cast<int64_t>(t / tw) << 32 | static_cast<uint32_t>(t % tw), k);
            all.insert(all.end(), s.first, s.first + s.count);
        }
    }
    if (g_walkTile) {
        for (int t = 0; t < n; ++t) g_walkTile(w.self, w.tiles.data() + static_cast<size_t>(t) * kTileSize);
        if (g_seen != all) all.assign(1, ~0ull);   // both readers must see the same list
    }
    return all;
}
static void Call(World& w) { Fn<FnTilePlots>(tt::kR_TilePlots)(w.self); }   // the game's address: hooked
static void Original(World& w) { g_origTilePlots(w.self); }

static int g_stubCalls;
static void __fastcall StubOriginal(void*) { ++g_stubCalls; }
static FnTilePlots g_realOriginal;
static void __fastcall SpoiledOriginal(void* self) { g_realOriginal(self); ++Plots(At<void*>(self, 8)).data[0].col; }

static void TestEquivalence(int maps) {
    int same = 0, differs = 0, eaten = 0, mixed = 0;
    unsigned long long entries = 0;
    double tO = 0, tN = 0;
    for (int i = 0; i < maps; ++i) {
        World a, b, m;   // a: original only, b: ours only, m: the two alternate on one object
        for (int pass = 0; pass < 3; ++pass) {   // later calls find arrays that are too small, right or too large
            Map map = RandomMap(static_cast<uint32_t>(i + (pass == 2 ? 100000 : 0)));
            if (i == 0) map = pass == 2 ? Map{ 74, 46, 1, 37, 18, 8.f, 0, 0, 0.1f, 5 } : Map{ 106, 66, 1, 53, 25, 8.f, 0, 0, 0.1f, 5 };
            a.Set(map); b.Set(map); m.Set(map);
            long long t = Qpc();
            Original(a);
            tO += Ms(Qpc() - t);
            t = Qpc();
            Call(b);
            tN += Ms(Qpc() - t);
            if ((i + pass) & 1) Call(m); else Original(m);
            if (Same(a, b)) ++same;
            else { ++differs; printf("      differs: map %d pass %d %dx%d wrap %d tiles %dx%d\n", i, pass, map.W, map.H, map.wrap, map.tw, map.th); }
            mixed += Same(a, m);
            const auto ea = Consume(a);
            eaten += ea == Consume(b) && ea == Consume(m) && ea.size() == Plots(a.c).count;
            entries += Plots(a.c).count;
        }
    }
    const int want = maps * 3;
    Check(!differs && same == want, "%d of %d random results identical (contents, counts, capacities, block sizes), %llu entries; original %.0f ms, ours %.0f ms", same, want, entries, tO, tN);
    Check(!LogHas("original used"), "none of them was left to the original");
    Check(mixed == want, "%d of %d identical when both versions take turns on one object", mixed, want);
    Check(eaten == want, "both game readers get the same plots from all three objects: %d of %d", eaten, want);
}

static void TestUnusual() {
    Load("");
    const FnTilePlots real = g_origTilePlots;
    const Map ok{ 20, 12, 1, 10, 6, 8.f, 0, 0, 0.1f, 9 };
    g_origTilePlots = &StubOriginal;
    int n = 0, sent = 0;
    const auto expect = [&](const char* what, void* self) {
        g_stubCalls = 0;
        const size_t live = g_live.size();
        Fn<FnTilePlots>(tt::kR_TilePlots)(self);
        ++n;
        if (g_stubCalls == 1 && g_live.size() == live) ++sent;
        else printf("      not left to the original: %s\n", what);
    };
    expect("null self", nullptr);
    void* empty[2] = {};
    expect("null object", empty);
    const auto with = [&](const char* what, void (*change)(World&)) {
        World w;
        w.Set(ok);
        change(w);
        expect(what, w.self);
        Records(w.c) = {};
        Plots(w.c) = {};
    };
    with("no tiles", [](World& w) { At<void*>(w.c, kOffTiles) = nullptr; });
    with("width 0", [](World& w) { At<int>(w.c, kOffPlotsWide) = 0; });
    with("height 0", [](World& w) { At<int>(w.c, kOffPlotsHigh) = 0; });
    with("width -1", [](World& w) { At<int>(w.c, kOffPlotsWide) = -1; });
    with("height 1025", [](World& w) { At<int>(w.c, kOffPlotsHigh) = 1025; });
    with("tiles wide 0", [](World& w) { At<int>(w.c, kOffTilesWide) = 0; });
    with("tiles high -5", [](World& w) { At<int>(w.c, kOffTilesHigh) = -5; });
    with("tiles wide 2^30", [](World& w) { At<int>(w.c, kOffTilesWide) = 1 << 30; });
    with("wrap 2", [](World& w) { w.c[kOffWrap] = 2; });
    with("wrap 255", [](World& w) { w.c[kOffWrap] = 255; });
    with("axis NaN", [](World& w) { At<float>(w.c, kOffAxisCol) = NAN; });
    with("axis infinite", [](World& w) { At<float>(w.c, kOffAxisRow + 4) = INFINITY; });
    with("axis zero", [](World& w) { memset(w.c + kOffAxisCol, 0, 0x30); });
    with("axis mirrored", [](World& w) { At<float>(w.c, kOffAxisCol) *= -1; At<float>(w.c, kOffAxisSum) *= -1; });
    with("origin NaN", [](World& w) { At<float>(w.c, kOffOrigin) = NAN; });
    with("origin 1e12", [](World& w) { At<float>(w.c, kOffOrigin) = 1e12f; });
    with("tile box NaN", [](World& w) { At<float>(w.tiles.data(), kQuarterBox) = NAN; });
    with("tile box y NaN", [](World& w) { At<float>(w.tiles.data(), 5 * kTileSize + kQuarterBox + 0x20 + 16) = NAN; });
    with("tile box 1e30", [](World& w) { At<float>(w.tiles.data(), 3 * kTileSize + kQuarterBox + 12) = 1e30f; });
    with("array count above capacity", [](World& w) { Plots(w.c).count = 7; });
    with("array capacity without data", [](World& w) { Records(w.c).capacity = 7; });
    Check(sent == n, "%d of %d unusual inputs left to the original, no block leaked", sent, n);
    g_origTilePlots = real;

    // with the real original: a skewed grid is refused by us and still gives the original's result
    World a, b;
    a.Set(ok); b.Set(ok);
    At<float>(a.c, kOffAxisCol) = At<float>(b.c, kOffAxisCol) = -4.f;
    Original(a); Call(b);
    Check(Same(a, b) && LogHas("original used"), "unusual grid: same result as without the plugin");
    int good = 0;
    for (int k = 0; k < 2; ++k) {
        World c, d;
        c.Set(ok); d.Set(ok);
        Original(c);
        g_log.clear();
        g_failIn = k;   // our first / second allocation fails; the original then allocates normally
        Call(d);
        good += Same(c, d) && LogHas("original used") && g_failIn == -1;
    }
    Check(good == 2, "allocation refused (first, second): arrays untouched, the original runs");
}

static uint64_t CodeHash() {
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(g_b + reinterpret_cast<IMAGE_DOS_HEADER*>(g_b)->e_lfanew);
    auto* s = IMAGE_FIRST_SECTION(nt);
    return Fnv1a64(g_b + s->VirtualAddress, s->Misc.VirtualSize);
}
static void TestStart() {
    Reset();
    const uint64_t clean = CodeHash();
    const int loaded = Load("");
    Check(loaded == 1 && g_hooks == 1 && LogHas("active on"), "default ini: one hook; %s", g_log.back().c_str());
    Check(OnLoad(&g_ctx) == 1 && g_hooks == 1, "second OnLoad does not hook again");
    Check(Load("TilePlots=0\r\n") == 1 && !g_hooks && CodeHash() == clean, "TilePlots=0: nothing written");
    const HookImageId keep = g_image;
    g_image = keep == kHookImageExeDx12 ? kHookImageExeDx11 : kHookImageExeDx12;
    Check(Load("") == 0 && !g_hooks && LogHas("NOT active") && CodeHash() == clean, "the other executable's identity: nothing written");
    g_image = static_cast<HookImageId>(0x7777);
    Check(Load("") == 0 && !g_hooks && LogHas("unknown game executable") && CodeHash() == clean, "unknown executable: nothing written");
    g_image = keep;
    int off = 0;
    for (const tt::RangeRef& r : g_tg->r) {
        unsigned char *at = g_b + r.rva + r.len / 2, was = *at, now = was ^ 1;
        Poke(at, &now, 1);
        off += Load("") == 0 && !g_hooks && LogHas("NOT active") && LogHas(r.name);
        Poke(at, &was, 1);
    }
    Check(off == tt::kRangeCount, "one changed byte in any of the %d checked functions: nothing hooked", off);
    Reset();
    g_refuseHook = true;
    Check(OnLoad(&g_ctx) == 0 && LogHas("refused") && CodeHash() == clean, "hook refused by the loader: reported, nothing written");
    Reset();
}
static void TestVerify() {
    const Map map{ 106, 66, 1, 53, 25, 8.f, 0, 0, 0.1f, 5 };
    Load("VerifyTilePlots=2\r\n");
    World a, b;
    a.Set(map); b.Set(map);
    Original(a);
    int same = 0;
    for (int i = 0; i < 3; ++i) { Call(b); same += Same(a, b); }
    int lines = 0;
    for (auto& l : g_log) lines += l.find("verify same") != std::string::npos;
    Check(same == 3 && lines == 2, "VerifyTilePlots=2: two calls compared, the third is fast; %s", g_log.back().c_str());
    Load("VerifyTilePlots=1\r\n");
    g_realOriginal = g_origTilePlots;
    g_origTilePlots = &SpoiledOriginal;   // the original now gives another answer
    g_origTilePlots(a.self);
    Call(b);
    const bool kept = Same(a, b), off = LogHas("VERIFY MISMATCH") && !g_fast;
    g_origTilePlots = g_realOriginal;
    Original(a);
    g_log.clear();
    Call(b);
    Check(kept && off && Same(a, b) && g_log.empty(), "mismatch: original's result kept, switched off, later calls run the original");
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) { printf("usage: test_terrain EXE [random maps]\n"); return 2; }
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (!MapExe(argv[1])) return 2;
    const wchar_t* slash = wcsrchr(argv[1], L'\\');
    const bool dx12 = wcsstr(slash ? slash : argv[1], L"DX12") != nullptr;
    g_tg = dx12 ? &tt::kTargetsDX12 : &tt::kTargetsDX11;
    g_image = dx12 ? kHookImageExeDx12 : kHookImageExeDx11;
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring stem = std::wstring(tmp) + L"civ6perf_terrain_" + std::to_wstring(GetCurrentProcessId());
    g_ini = stem + L".ini";
    g_iniPathOverride = g_ini;
    g_logPathOverride = stem + L".log";

    TestStart();
    PrepareReadTiles();   // changes ReadTiles in this mapped copy, so from here on its check is told the new value
    const uint64_t fnv = Fnv1a64(Fn<unsigned char*>(tt::kR_ReadTiles), g_tg->r[tt::kR_ReadTiles].len);
    DWORD old;
    auto* slot = const_cast<uint64_t*>(&g_tg->r[tt::kR_ReadTiles].fnv);
    VirtualProtect(slot, 8, PAGE_READWRITE, &old);
    *static_cast<volatile uint64_t*>(slot) = fnv;
    Load("");
    Check(g_hooks == 1, "hooked");
    TestEquivalence(argc > 2 ? _wtoi(argv[2]) : 1000);
    TestUnusual();
    TestVerify();
    Reset();
    Check(g_live.empty() && !g_badFree, "the game's destructor freed every block: %d left, %d wrong frees", static_cast<int>(g_live.size()), g_badFree);
    DeleteFileW(g_ini.c_str());
    DeleteFileW(g_logPathOverride.c_str());
    printf(g_fail ? "FAILED: %d\n" : "ALL OK\n", g_fail);
    return g_fail ? 1 : 0;
}
