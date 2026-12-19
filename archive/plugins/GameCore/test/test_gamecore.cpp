// Offline tests for Civ6Perf_GameCore (SkipHumanGreatWorks, FastPlotChangedRequirement). The plugin
// source is compiled into this TU; the loader API and the game functions are faked. A 12 MB fake image
// holds the reference prologue bytes, call/flag sites and rel32 operands at their real RVAs. "Hooking"
// records the detour; the test then calls it the way the game would. The first block runs with
// FastPlotChangedRequirement=0 (Load() appends g_extraIni); the plot tests follow: fake GetPurchasedPlots
// that reproduces the disassembly, a synthetic map, the loader's Patch/Unpatch, and the real near stub
// executed through a small r15-setting trampoline.
// Build and run: test/run.ps1 -Sdk <folder with HookAPI.h of Civ6DllLoader 1.5.5>.
#define CIV6PA_NO_DLLMAIN
#include "../src/Civ6Perf_GameCore.cpp"
#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

static int g_fail = 0, g_pass = 0;
static void Check(bool ok, const char* name) {
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    if (ok) ++g_pass; else ++g_fail;
}

// ---------------- fake image ----------------
static unsigned char* g_image = nullptr;
static const size_t kImageSize = 0xC00000;
struct FakeGame { char pad[0xc0]; int turn; char pad2[0x40]; };
static FakeGame g_game;

static void PutRel(const aggr::Rel& r) {
    const int32_t disp = static_cast<int32_t>(static_cast<intptr_t>(r.target) - static_cast<intptr_t>(r.rva + r.insnLen));
    memcpy(g_image + r.rva + r.dispOff, &disp, 4);
}
static void BuildImage() {
    if (!g_image)
        g_image = static_cast<unsigned char*>(VirtualAlloc(nullptr, kImageSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    memset(g_image, 0xCC, kImageSize);
    for (const aggr::Prologue& p : aggr::kPrologues) memcpy(g_image + p.rva, p.bytes, p.len);
    for (const aggr::Site& s : aggr::kSites) memcpy(g_image + s.rva, s.bytes, s.len);
    for (const aggr::Rel& r : aggr::kRels) PutRel(r);
    g_image[aggr::kRvaAutoplayActive] = 0;
    *reinterpret_cast<FakeGame**>(g_image + aggr::kRvaCurrentGame) = &g_game;
    g_game.turn = 10;
}
static unsigned char* At(uintptr_t rva) { return g_image + rva; }

// ---------------- fake game functions ----------------
struct FakePlayer { bool human; };
struct FakeJob { char pad[0x28]; FakePlayer* player; unsigned char done; char pad2[0x40]; };
struct FakeManager { char pad[0x90]; FakePlayer* player; };
static_assert(offsetof(FakeJob, player) == 0x28 && offsetof(FakeJob, done) == 0x30, "job layout");
static_assert(offsetof(FakeManager, player) == 0x90, "manager layout");

static int g_calcCalls, g_execCalls, g_dtaCalls, g_humanCalls;
static unsigned g_lastThread;
static bool g_lastFlag;
static void __fastcall G_Calc(void* job) { ++g_calcCalls; (void)job; }
static bool __fastcall G_IsHuman(const void* player) { ++g_humanCalls; return static_cast<const FakePlayer*>(player)->human; }
static void __fastcall G_Execute(void* job, unsigned threadIndex) {   // vanilla: search, then Calc + done flag
    ++g_execCalls;
    g_lastThread = threadIndex;
    Sleep(2);
    G_Calc(job);
    static_cast<FakeJob*>(job)->done = 1;
}

// ---------------- fake loader ----------------
static std::vector<std::string> g_loaderLog;
static void F_Log(const char* fmt, ...) {
    char b[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    g_loaderLog.push_back(b);
}
static bool F_IsImageLoaded(HookImageId i) { return i == kHookImageGameCoreXP2; }
static void* F_ResolveByRvaEx(HookImageId, uintptr_t rva, HookImageSection) { return rva < kImageSize ? g_image + rva : nullptr; }
// SDK 1.1.2 shape (with span); the matching overload is picked by decltype in F_Query.
[[maybe_unused]] static void* F_ResolveByRvaEx(HookImageId i, uintptr_t rva, size_t, HookImageSection s) {
    return F_ResolveByRvaEx(i, rva, s);
}

struct HookRec { void* target; void* detour; };
static std::vector<HookRec> g_hooks;
static std::vector<void*> g_occupied;   // addresses another plugin already holds a detour on
static int g_installCalls;
static bool F_InstallHook(void* target, void* detour, void** orig) {
    ++g_installCalls;
    for (void* o : g_occupied) if (o == target) return false;   // loader 1.5.5: "already has a detour"
    if (target == At(0x422bd0)) *orig = reinterpret_cast<void*>(&G_Execute);
    else return false;
    g_hooks.push_back({ target, detour });
    return true;
}
static void* Detour(uintptr_t rva) {
    for (const HookRec& h : g_hooks) if (h.target == At(rva)) return h.detour;
    return nullptr;
}
// Loader 1.5.5 Patch/Unpatch: one saved copy per target, refuse a second patch of the same target.
struct PatchRec { unsigned char* target; std::vector<unsigned char> saved; };
static std::vector<PatchRec> g_patches;
static bool g_patchRefuse = false;
static int g_patchCalls, g_unpatchCalls;
static bool F_Patch(void* target, const void* bytes, size_t len) {
    ++g_patchCalls;
    if (g_patchRefuse) return false;
    for (const PatchRec& r : g_patches) if (r.target == target) return false;
    unsigned char* p = static_cast<unsigned char*>(target);
    g_patches.push_back({ p, std::vector<unsigned char>(p, p + len) });
    memcpy(p, bytes, len);
    return true;
}
static bool F_Unpatch(void* target) {
    ++g_unpatchCalls;
    for (size_t i = 0; i < g_patches.size(); ++i)
        if (g_patches[i].target == target) {
            memcpy(g_patches[i].target, g_patches[i].saved.data(), g_patches[i].saved.size());
            g_patches.erase(g_patches.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
    return false;
}
static void* F_Query(const char* n) {
#define Q(name, f) if (!strcmp(n, #name)) return (void*)static_cast<decltype(HookAPI::name)>(f);
    Q(Log, F_Log) Q(IsImageLoaded, F_IsImageLoaded) Q(ResolveByRvaEx, F_ResolveByRvaEx) Q(InstallHook, F_InstallHook)
    Q(Patch, F_Patch) Q(Unpatch, F_Unpatch)
#undef Q
    return nullptr;
}

// ---------------- helpers ----------------
static std::wstring g_dir, g_ini, g_logFile;
static void WriteFileBytes(const std::wstring& path, const std::string& bytes) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD w = 0;
    WriteFile(h, bytes.data(), static_cast<DWORD>(bytes.size()), &w, nullptr);
    CloseHandle(h);
}
static std::string ReadLog() {
    std::string s;
    aggr::ReadTextFile(g_logFile, &s);
    return s;
}
static bool LoaderLogHas(const char* needle) {
    for (const std::string& l : g_loaderLog) if (l.find(needle) != std::string::npos) return true;
    return false;
}
static int CountRows(const std::string& log) {
    int n = 0;
    for (size_t p = log.find("] turn="); p != std::string::npos; p = log.find("] turn=", p + 1)) ++n;
    return n;
}

static HookContext g_ctx{ sizeof(HookContext), CIV6_HOOK_API_VERSION, &F_Query };
// Fakes for the FastPlotChangedRequirement direct calls (defined with its tests).
static long long __fastcall F_GPP(void* cityPlots, const void* key, void* vec);
static int __fastcall F_GetIndex(const void* plot);
static void __fastcall F_DoInsert(void* vec, int32_t* pos, const int32_t* value);
static void __fastcall F_VecFree(void* alloc, void* p, size_t bytes);
static void* __fastcall F_GetPlot(void* map, unsigned index);
static const char* __fastcall F_GetAttrs(const void* plot);
static const char* g_extraIni = "FastPlotChangedRequirement=0\n";   // great-works-only configuration for the first tests
// Loads the plugin with the given ini text (nullptr = no ini file) on a fresh fake image.
// mutate() may change the image before OnLoad.
static int Load(const char* iniText, void (*mutate)() = nullptr) {
    if (g_plotPatched) OnUnload();   // undo the previous load's patch (as the loader's unload would)
    BuildImage();
    if (mutate) mutate();
    g_hooks.clear();
    g_patches.clear();
    g_loaderLog.clear();
    g_installCalls = g_patchCalls = g_unpatchCalls = 0;
    g_calcCalls = g_execCalls = g_dtaCalls = g_humanCalls = 0;
    DeleteFileW(g_ini.c_str());
    DeleteFileW(g_logFile.c_str());
    if (iniText || *g_extraIni) WriteFileBytes(g_ini, std::string(iniText ? iniText : "") + g_extraIni);
    g_iniPathOverride = g_ini;
    g_logPathOverride = g_logFile;
    const int r = OnLoad(&g_ctx);
    // Direct-call targets are bytes in a non-executable buffer: after checking that the plugin bound
    // the right addresses, swap in the fakes.
    if (g_isHuman) {
        if (reinterpret_cast<unsigned char*>(g_isHuman) != At(0x2f9830)) Check(false, "IsHuman bound to 0x2f9830");
        g_isHuman = &G_IsHuman;
    }
    if (g_calcValues) {
        if (reinterpret_cast<unsigned char*>(g_calcValues) != At(0x4218f0)) Check(false, "CalculateGreatWorkValues bound to 0x4218f0");
        g_calcValues = &G_Calc;
    }
#define SWAP(var, rva, fake)                                                                              \
    if (var) {                                                                                            \
        if (reinterpret_cast<const unsigned char*>(var) != At(rva)) Check(false, #var " bound to " #rva); \
        var = fake;                                                                                       \
    }
    SWAP(g_gpp, 0xeb40, &F_GPP)
    SWAP(g_getIndex, 0x5f2d0, &F_GetIndex)
    SWAP(g_doInsert, 0x34df40, &F_DoInsert)
    SWAP(g_vecFree, 0x36e20, &F_VecFree)
    SWAP(g_expGetPlot, 0x52f40, reinterpret_cast<const void*>(&F_GetPlot))
    SWAP(g_expGetAttrs, 0x5f090, reinterpret_cast<const void*>(&F_GetAttrs))
#undef SWAP
    return r;
}
static void CallExecute(FakeJob* job, unsigned thread) { reinterpret_cast<FnExecute>(Detour(0x422bd0))(job, thread); }

// ======================= FastPlotChangedRequirement fakes =======================
// ---- synthetic map for FastPlotChangedRequirement ----
// Layouts at the offsets GetPurchasedPlots / GetIndex use: CityPlots+0x10 -> map; map vtable slot
// 0x90 -> GetPlotUnchecked(map, i); map+0x30 = plot count; plot vtable slot 0x30 -> GetCityAttributes;
// plot +0x28/+0x2a = x/y (int16); attributes +0xc = city id, +0x1c = owner (int8).
struct FakeAttr { char pad0[0xc]; int32_t cityId; char pad1[0xc]; int8_t owner; char pad2[3]; };
struct FakePlot { void* const* vtbl; char pad[0x20]; int16_t x; int16_t y; char pad2[4]; FakeAttr* attr; };
struct FakeMap { void* const* vtbl; char pad[0x28]; uint32_t count; int32_t width; FakePlot* plots; };
struct FakeCityPlots { char pad[0x10]; FakeMap* map; };
static_assert(offsetof(FakeAttr, cityId) == 0xc && offsetof(FakeAttr, owner) == 0x1c, "attr layout");
static_assert(offsetof(FakePlot, x) == 0x28 && offsetof(FakePlot, y) == 0x2a, "plot layout");
static_assert(offsetof(FakeMap, count) == 0x30 && offsetof(FakeCityPlots, map) == 0x10, "map layout");

static int g_mapWidth = 4;           // what EditMap()->[+0x28] would give GetIndex
static long long g_getPlotCalls, g_getAttrsCalls, g_gppCalls, g_allocLive, g_getIndexCalls;
static int g_gppDropIndex = INT_MIN; // fault injection: the fake original "forgets" this index
static void* __fastcall F_GetPlot(void* map, unsigned index) { ++g_getPlotCalls; return &static_cast<FakeMap*>(map)->plots[index]; }
static void* __fastcall F_GetPlotAlt(void* map, unsigned index) { return &static_cast<FakeMap*>(map)->plots[index]; }
static const char* __fastcall F_GetAttrs(const void* plot) {
    ++g_getAttrsCalls;
    return reinterpret_cast<const char*>(static_cast<const FakePlot*>(plot)->attr);
}
static const char* __fastcall F_GetAttrsAlt(const void* plot) {
    return reinterpret_cast<const char*>(static_cast<const FakePlot*>(plot)->attr);
}
static int __fastcall F_GetIndex(const void* plot) {   // 0x5f2d0: width * y + x
    ++g_getIndexCalls;
    const FakePlot* p = static_cast<const FakePlot*>(plot);
    return g_mapWidth * p->y + p->x;
}
static void* g_mapVt[32];
static void* g_mapVtAlt[32];
static void* g_plotVt[16];
static void* g_plotVtAlt[16];

// eastl vector<int> insert at pos (0x34df40): grow to max(1, 2*size) when full, from the heap.
static void __fastcall F_DoInsert(void* vecp, int32_t* pos, const int32_t* value) {
    GameVec* v = static_cast<GameVec*>(vecp);
    const int32_t val = *value;
    const size_t size = static_cast<size_t>(v->end - v->begin), at = static_cast<size_t>(pos - v->begin);
    if (v->end == v->cap) {
        const size_t ncap = size ? 2 * size : 1;
        int32_t* nb = static_cast<int32_t*>(malloc(ncap * 4));
        ++g_allocLive;
        if (at) memcpy(nb, v->begin, at * 4);
        nb[at] = val;
        if (size > at) memcpy(nb + at + 1, v->begin + at, (size - at) * 4);
        if (v->begin) { free(v->begin); --g_allocLive; }
        v->begin = nb;
        v->end = nb + size + 1;
        v->cap = nb + ncap;
    } else {
        memmove(v->begin + at + 1, v->begin + at, (size - at) * 4);
        v->begin[at] = val;
        ++v->end;
    }
}
static void __fastcall F_VecFree(void*, void* p, size_t) { free(p); --g_allocLive; }
static void FreeVec(GameVec& v) { if (v.begin) F_VecFree(&v.alloc, v.begin, 0); v = GameVec{}; }

// Map::CityPlots::GetPurchasedPlots (0xeb40..0xebf2), transcribed instruction by instruction.
static long long __fastcall F_GPP(void* cityPlots, const void* keyp, void* vecp) {
    ++g_gppCalls;
    FakeCityPlots* cp = static_cast<FakeCityPlots*>(cityPlots);
    const PlotKey* key = static_cast<const PlotKey*>(keyp);
    GameVec* v = static_cast<GameVec*>(vecp);
    uint32_t i = cp->map->count;                                   // 0xeb59 mov ebx,[rax+30h]
    while (i != 0) {                                               // 0xeb5c / 0xebd2
        FakeMap* m = cp->map;                                      // 0xeb70 (re-read every iteration)
        --i;
        void* q = reinterpret_cast<void* (__fastcall*)(void*, unsigned)>(m->vtbl[0x90 / 8])(m, i);
        const char* a = reinterpret_cast<const char* (__fastcall*)(const void*)>((*static_cast<void* const* const*>(q))[0x30 / 8])(q);
        const int16_t cx = static_cast<int16_t>(static_cast<int32_t>(*reinterpret_cast<const int8_t*>(a + 0x1c)));   // movsx ecx, byte
        if (cx != key->player) continue;                           // cmp cx, word [rsi]
        if (*reinterpret_cast<const int32_t*>(a + 0xc) != key->id) continue;   // cmp edx, [rsi+4]
        if (key->type != 2) continue;                              // cmp r14w, word [rsi+2]
        if (static_cast<int>(i) == g_gppDropIndex) continue;      // test fault injection only
        int32_t* e = v->end;                                       // 0xeba6
        if (e < v->cap) { v->end = e + 1; if (e) *e = static_cast<int32_t>(i); }
        else { const int32_t local = static_cast<int32_t>(i); F_DoInsert(v, e, &local); }
    }
    return (reinterpret_cast<char*>(v->end) - reinterpret_cast<char*>(v->begin)) >> 2;
}

// OnPlotChanged's loop after the call (0x9684ae..0x968508): for each v in the vector, if
// v == GetIndex(plot) && [this+0x1c]: SetState(this, this->vtbl[0xb0](), true). Returns the calls.
struct SetStateCall { const void* self; int state; bool flag; size_t position; };
static std::vector<SetStateCall> CallerLoop(const GameVec& v, const void* plot, const void* self, bool enabled) {
    std::vector<SetStateCall> calls;
    size_t pos = 0;
    for (const int32_t* p = v.begin; p != v.end; ++p, ++pos)
        if (*p == F_GetIndex(plot) && enabled) calls.push_back({ self, 7, true, pos });
    return calls;
}
static bool SameCalls(const std::vector<SetStateCall>& a, const std::vector<SetStateCall>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].self != b[i].self || a[i].state != b[i].state || a[i].flag != b[i].flag) return false;
    return true;
}

struct SynthMap {
    int w = 0, h = 0;
    std::vector<FakePlot> plots;
    std::vector<FakeAttr> attrs;
    FakeMap map{};
    FakeCityPlots cp{};
    void Build(int width, int height, unsigned seed, void* const* mapVt = g_mapVt, void* const* plotVt = g_plotVt) {
        w = width;
        h = height;
        const int n = w * h;
        plots.assign(static_cast<size_t>(n > 0 ? n : 1), FakePlot{});
        attrs.assign(plots.size(), FakeAttr{});
        static const int8_t owners[] = { -1, 0, 1, 63, -128 };
        static const int32_t ids[] = { 0, 1, 65537, -1 };
        unsigned s = seed * 2654435761u + 1;
        for (int i = 0; i < n; ++i) {
            s = s * 1103515245u + 12345u;
            attrs[i].owner = owners[(s >> 16) % 5];
            s = s * 1103515245u + 12345u;
            attrs[i].cityId = ids[(s >> 16) % 4];
            plots[i].vtbl = plotVt;
            plots[i].x = static_cast<int16_t>(i % (w ? w : 1));
            plots[i].y = static_cast<int16_t>(w ? i / w : 0);
            plots[i].attr = &attrs[i];
        }
        map.vtbl = mapVt;
        map.count = static_cast<uint32_t>(n);
        map.width = w;
        map.plots = plots.data();
        cp.map = &map;
        g_mapWidth = w;
    }
};

typedef long long(__fastcall* FnFast)(void* cityPlots, const void* key, void* vec, const void* plot);
// x64 trampoline: sets r15 = plot (4th argument), calls the plugin's near stub, restores r15.
//   push r15; sub rsp,20h; mov r15,r9; mov rax,imm64; call rax; add rsp,20h; pop r15; ret
static FnFast MakeTrampoline(const void* stub) {
    static unsigned char* mem = nullptr;
    if (!mem) mem = static_cast<unsigned char*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    const unsigned char code[] = { 0x41, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x4D, 0x89, 0xCF, 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0,
                                   0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x20, 0x41, 0x5F, 0xC3 };
    memcpy(mem, code, sizeof code);
    memcpy(mem + 11, &stub, 8);
    FlushInstructionCache(GetCurrentProcess(), mem, sizeof code);
    return reinterpret_cast<FnFast>(mem);
}


int main() {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    g_dir = std::wstring(tmp) + L"civ6perf_aggr_test";
    CreateDirectoryW(g_dir.c_str(), nullptr);
    g_ini = g_dir + L"\\Civ6Perf_GameCore.ini";
    g_logFile = g_dir + L"\\Civ6Perf_GameCore.log";

    // ---- ini parsing ----
    {
        aggr::Config c = aggr::ParseConfig("");
        Check(c.skipHumanGreatWorks && c.fastPlotChanged && c.verifyPlotChanged == 0 && c.warnings.empty(),
              "ini: empty text -> defaults (SkipHumanGreatWorks=1, FastPlotChangedRequirement=1, VerifyPlotChanged=0)");
        DeleteFileW(g_ini.c_str());
        c = aggr::LoadConfig(g_ini);
        Check(!c.fileFound && c.skipHumanGreatWorks && c.fastPlotChanged, "ini: missing file -> defaults, fileFound=0");
        c = aggr::ParseConfig("[Civ6Perf_GameCore]\r\nSkipHumanGreatWorks=0\r\nFastPlotChangedRequirement=1\r\n");
        Check(!c.skipHumanGreatWorks && c.fastPlotChanged && c.warnings.empty(), "ini: explicit 0 / 1");
        c = aggr::ParseConfig("\xEF\xBB\xBF; 注释 comment\n  skiphumangreatworks = no ; inline\n# x\nFASTPLOTCHANGEDREQUIREMENT=Off\n");
        Check(!c.skipHumanGreatWorks && !c.fastPlotChanged && c.warnings.empty(), "ini: BOM, case, spaces, inline comment, yes/no");
        c = aggr::ParseConfig("SkipHumanGreatWorks=maybe\nFastPlotChangedRequirement=2\nFoo=1\njunk\n");
        Check(c.skipHumanGreatWorks && c.fastPlotChanged && c.warnings.size() == 4,
              "ini: bad values keep defaults; unknown key and junk line warn");
        // (The release checks also verify that no key of the development build is in the release DLL.)
        c = aggr::ParseConfig("NoSuchKey=1\nAnotherUnknownKey=0\nThirdUnknownKey=5\n");
        Check(c.warnings.size() == 3 && c.warnings[0].find("unknown key") != std::string::npos,
              "ini: each unknown key warns");
        // UTF-16LE file (Notepad "Unicode")
        std::wstring w = L"\xFEFF[x]\r\nSkipHumanGreatWorks=0\r\nFastPlotChangedRequirement=0\r\n";
        WriteFileBytes(g_ini, std::string(reinterpret_cast<const char*>(w.data()), w.size() * 2));
        c = aggr::LoadConfig(g_ini);
        Check(c.fileFound && !c.skipHumanGreatWorks && !c.fastPlotChanged, "ini: UTF-16LE file");
        // The ini shipped in the mod folder parses cleanly and holds the documented defaults.
        wchar_t exe[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring shipped(exe);
        shipped = shipped.substr(0, shipped.find_last_of(L'\\')) +
                  L"\\..\\..\\Civ6PerformancePlugins\\Binaries\\Win64\\Plugins\\GameCore\\Civ6Perf_GameCore.ini";
        c = aggr::LoadConfig(shipped);
        Check(c.fileFound && c.skipHumanGreatWorks && c.fastPlotChanged && c.verifyPlotChanged == 0 && c.warnings.empty(),
              "ini: shipped Civ6Perf_GameCore.ini -> SkipHumanGreatWorks=1, FastPlotChangedRequirement=1, VerifyPlotChanged=0, no warnings");
    }

    // ---- entry classification ----
    {
        const unsigned char* want = aggr::kPro_Execute;
        unsigned char b[24];
        memcpy(b, want, 24);
        Check(aggr::ClassifyEntry(b, want, 24) == aggr::Entry::Match, "entry: reference bytes -> Match");
        b[0] = 0xE9; b[1] = 1; b[2] = 2; b[3] = 3; b[4] = 4;
        Check(aggr::ClassifyEntry(b, want, 24) == aggr::Entry::HookedByOther, "entry: E9 jmp + matching tail -> HookedByOther");
        b[10] ^= 0xFF;
        Check(aggr::ClassifyEntry(b, want, 24) == aggr::Entry::Mismatch, "entry: E9 jmp + different tail -> Mismatch");
        memcpy(b, want, 24); b[0] = 0xE9; b[5] = 0x90; b[6] = 0x90;   // cut instruction nop-filled
        Check(aggr::ClassifyEntry(b, want, 24) == aggr::Entry::HookedByOther, "entry: E9 jmp + nop-filled cut + matching tail -> HookedByOther");
        memcpy(b, want, 24); b[3] ^= 1;
        Check(aggr::ClassifyEntry(b, want, 24) == aggr::Entry::Mismatch, "entry: one byte changed -> Mismatch");
    }

    FakePlayer human{ true }, ai{ false };

    // ---- defaults: great works hooked, turn start not ----
    {
        const int r = Load(nullptr);
        Check(r == 1 && Detour(0x422bd0) && !Detour(0x4012d0) && g_installCalls == 1,
              "defaults: Execute hooked, DoTurnActivate not hooked (InstallHook called once)");

        FakeJob job{};
        job.player = &human;
        g_game.turn = 10;
        CallExecute(&job, 3);
        Check(g_execCalls == 0 && g_calcCalls == 1 && job.done == 1,
              "human: original not called, CalculateGreatWorkValues exactly once, done flag set");
        aggr::TurnRow row = g_stats.Snapshot();
        Check(row.turn == 10 && row.gwSkipped == 1 && row.gwAiCalls == 0, "human: counted as skipped");

        FakeJob job2{};
        job2.player = &ai;
        CallExecute(&job2, 7);
        Check(g_execCalls == 1 && g_lastThread == 7 && g_calcCalls == 2 && job2.done == 1,
              "AI: original called once with the thread index; no extra Calc by the plugin");
        FakeJob job3{};
        job3.player = nullptr;
        CallExecute(&job3, 1);
        Check(g_execCalls == 2 && g_humanCalls == 2, "null player: original called, IsHuman not called");
        row = g_stats.Snapshot();
        Check(row.gwAiCalls == 2 && row.gwAiTicks > 0, "AI: calls counted and timed");

        g_game.turn = 11;
        job.done = 0;
        CallExecute(&job, 0);
        std::string log = ReadLog();
        Check(CountRows(log) == 1 && log.find("turn=10 skipped=1 ai_calls=2 ai_ms=") != std::string::npos,
              "per-turn row for turn 10 written when turn 11 starts");
        OnUnload();
        log = ReadLog();
        Check(CountRows(log) == 2 && log.find("turn=11 skipped=1 ai_calls=0 ai_ms=0.0 plot_calls=0") != std::string::npos,
              "last row written at unload");
        Check(LoaderLogHas("SkipHumanGreatWorks=on, turn numbers verified"), "summary line in loader log");
    }


    // ---- both off ----
    {
        const int r = Load("SkipHumanGreatWorks=0\n");
        Check(r == 1 && g_installCalls == 0, "both off: loads, InstallHook never called");
    }

    // ---- verification failures refuse to hook ----
    {
        int r = Load(nullptr, [] { At(0x422bd0 + 9)[0] ^= 0xFF; });
        Check(r == 0 && g_installCalls == 0 && LoaderLogHas("entry bytes do not match"),
              "Execute prologue mismatch: not hooked, logged, OnLoad returns 0");
        r = Load(nullptr, [] { At(0x2f9830 + 4)[0] ^= 0xFF; });
        Check(r == 0 && g_installCalls == 0, "IsHuman prologue mismatch: not hooked");
        r = Load(nullptr, [] { At(0x4218f0 + 12)[0] ^= 0xFF; });
        Check(r == 0 && g_installCalls == 0, "CalculateGreatWorkValues prologue mismatch: not hooked");
        r = Load(nullptr, [] { At(0x423851 + 3)[0] = 0x00; });
        Check(r == 0 && g_installCalls == 0 && LoaderLogHas("ExecDoneFlag"), "done-flag site differs: not hooked");
        r = Load(nullptr, [] { At(0x423820 + 1)[0] ^= 0x01; });
        Check(r == 0 && g_installCalls == 0 && LoaderLogHas("ExecCallCalc"), "call site points elsewhere: not hooked");
        r = Load(nullptr, [] { At(0x422bfb + 3)[0] = 0x30; });
        Check(r == 0 && g_installCalls == 0, "player offset site differs: not hooked");
        r = Load(nullptr, [] { At(0x04997f + 2)[0] = 0xC8; });
        Check(r == 1 && Detour(0x422bd0) && LoaderLogHas("turn numbers unverified"), "turn read not confirmed: hooked, turn unverified");
        FakeJob job{};
        job.player = &human;
        CallExecute(&job, 0);
        g_game.turn = 99;
        CallExecute(&job, 0);
        Check(CountRows(ReadLog()) == 0, "unverified turn: no row before unload");
        OnUnload();
        Check(ReadLog().find("turn=-1 skipped=2") != std::string::npos, "unverified turn: one turn=-1 row at unload");
    }

    // ---- conflicts with other plugins ----
    {
        // Another plugin (e.g. Civ6BasePlugin_GameCore of Civ6DllMods) holds 0x422bd0 and loaded first: entry is its MinHook jump.
        auto hookedEntry = [] { unsigned char* p = At(0x422bd0); p[0] = 0xE9; p[1] = 0x11; p[2] = 0x22; p[3] = 0x33; p[4] = 0x44; };
        g_occupied = { At(0x422bd0) };
        int r = Load(nullptr, hookedEntry);
        Check(r == 0 && g_installCalls == 1 && !Detour(0x422bd0), "Execute held by another plugin: InstallHook refused, OnLoad returns 0");
        Check(LoaderLogHas("entry already hooked by another plugin"), "conflict: entry detected as hooked by another plugin");
        Check(LoaderLogHas("SkipHumanGreatWorks 让出") && LoaderLogHas("SkipHumanGreatWorks yields") &&
                  LoaderLogHas("Civ6BasePlugin_GameCore") && LoaderLogHas("0x422bd0") &&
                  LoaderLogHas("SkipHumanGreatWorks=yielded (address held by another plugin)"),
              "conflict: Chinese + English line says the feature yields to Civ6BasePlugin_GameCore");
        Check(ReadLog().find("Civ6DllMods") != std::string::npos, "conflict line also in the plugin log");
        // Same entry state but the loader accepts (capture-only site): hooked and working.
        g_occupied.clear();
        r = Load(nullptr, hookedEntry);
        FakeJob job{};
        job.player = &human;
        if (Detour(0x422bd0)) CallExecute(&job, 0);
        Check(r == 1 && Detour(0x422bd0) && job.done == 1 && g_calcCalls == 1, "hooked entry, loader accepts: hooked and working");
        // Address taken but entry bytes look untouched (some other arbitration): still refused cleanly.
        g_occupied = { At(0x422bd0) };
        r = Load(nullptr);
        Check(r == 0 && !Detour(0x422bd0) && LoaderLogHas("yields"), "InstallHook refused with pristine entry: logged, no hook");
        g_occupied.clear();
    }

    // ======================= FastPlotChangedRequirement =======================
    g_extraIni = "";
    g_mapVt[0x90 / 8] = reinterpret_cast<void*>(&F_GetPlot);
    g_mapVtAlt[0x90 / 8] = reinterpret_cast<void*>(&F_GetPlotAlt);
    g_plotVt[0x30 / 8] = reinterpret_cast<void*>(&F_GetAttrs);
    g_plotVtAlt[0x30 / 8] = reinterpret_cast<void*>(&F_GetAttrsAlt);

    // ---- ini: plot keys ----
    {
        aggr::Config c = aggr::ParseConfig("");
        Check(c.fastPlotChanged && c.verifyPlotChanged == 0, "ini: defaults FastPlotChangedRequirement=1 VerifyPlotChanged=0");
        c = aggr::ParseConfig("FastPlotChangedRequirement=off\nVerifyPlotChanged= 250000 ; n\n");
        Check(!c.fastPlotChanged && c.verifyPlotChanged == 250000 && c.warnings.empty(), "ini: explicit values, counts, case, inline comment");
        c = aggr::ParseConfig("VerifyPlotChanged=-1\nVerifyPlotChanged=abc\nFastPlotChangedRequirement=2\nVerifyPlotChanged=1e5\n");
        Check(c.fastPlotChanged && c.verifyPlotChanged == 0 && c.warnings.size() == 4,
              "ini: negative / non-numeric counts and bad bools warn and keep defaults");
    }

    // ---- FastPlotChangedRequirement: install, patch bytes, stub ----
    SynthMap sm;
    FnFast tramp = nullptr;
    {
        const int r = Load(nullptr);
        Check(r == 1 && g_plotPatched && g_patchCalls == 1 && g_installCalls == 1 && Detour(0x422bd0) && !Detour(0x10aa90),
              "defaults: call site patched through Patch, great works hooked, nothing else hooked");
        const unsigned char* site = At(0x9684a9);
        int32_t rel = 0;
        memcpy(&rel, site + 1, 4);
        Check(site[0] == 0xE8 && site + 5 + rel == g_plotStub && g_patches.size() == 1 && g_patches[0].target == At(0x9684a9) &&
                  g_patches[0].saved == std::vector<unsigned char>({ 0xE8, 0x92, 0x66, 0x6A, 0xFF }),
              "patch: 5-byte call at 0x9684a9 now targets the stub; loader saved E8 92 66 6A FF");
        uintptr_t imm = 0;
        memcpy(&imm, g_plotStub + 5, 8);
        MEMORY_BASIC_INFORMATION mbi{};
        VirtualQuery(g_plotStub, &mbi, sizeof mbi);
        Check(memcmp(g_plotStub, "\x4D\x89\xF9\x48\xB8", 5) == 0 && g_plotStub[13] == 0xFF && g_plotStub[14] == 0xE0 &&
                  imm == reinterpret_cast<uintptr_t>(&Fast_GetPurchasedPlots) && mbi.Protect == PAGE_EXECUTE_READ,
              "stub: mov r9,r15; mov rax,&Fast_GetPurchasedPlots; jmp rax; page is RX");
        Check(LoaderLogHas("FastPlotChangedRequirement=on;"), "summary line names the plot option");

        // The real stub, entered with r15 = plot exactly as the patched call enters it.
        tramp = MakeTrampoline(g_plotStub);
        sm.Build(4, 3, 1);
        PlotKey key{ sm.attrs[5].owner, 2, sm.attrs[5].cityId };
        GameVec v{}, o{};
        const long long n = tramp(&sm.cp, &key, &v, &sm.plots[5]);
        F_GPP(&sm.cp, &key, &o);
        bool inO = false;
        for (int32_t* p = o.begin; p != o.end; ++p) inO |= (*p == 5);
        Check(inO && n == 1 && v.end - v.begin == 1 && v.begin[0] == 5 && g_getPlotCalls >= 1,
              "stub end-to-end: r15 plot reaches the filtered function, one element (the plot) pushed via DoInsertValue");
        FreeVec(v);
        FreeVec(o);
        PlotKey other{ static_cast<int16_t>(sm.attrs[5].owner == 1 ? 0 : 1), 2, sm.attrs[5].cityId };
        Check(tramp(&sm.cp, &other, &v, &sm.plots[5]) == 0 && v.begin == nullptr, "stub end-to-end: other player's plot -> empty vector");
        Check(g_allocLive == 0, "stub end-to-end: no allocation left behind");

        unsigned char* stub = g_plotStub;
        OnUnload();
        VirtualQuery(stub, &mbi, sizeof mbi);
        Check(memcmp(At(0x9684a9), "\xE8\x92\x66\x6A\xFF", 5) == 0 && g_unpatchCalls == 1 && !g_plotPatched && mbi.State == MEM_FREE,
              "unload: Unpatch restores E8 92 66 6A FF, stub released");
    }

    // ---- exhaustive equivalence: filtered vector == membership of the changed plot in the full vector ----
    {
        Load(nullptr);
        struct Dim { int w, h, seeds; };
        const Dim dims[] = { { 4, 3, 160 }, { 1, 1, 12 }, { 0, 0, 2 }, { 7, 5, 40 }, { 106, 2, 2 } };
        static const int16_t players[] = { -1, 0, 1, 63, -128, 128, 255 };
        static const int16_t types[] = { 2, 0, 1, 3 };
        static const int32_t idsK[] = { 0, 1, 65537, -1 };
        long long cases = 0, bad = 0, badCalls = 0, hits = 0, outOfRange = 0;
        g_allocLive = 0;
        for (const Dim& d : dims)
            for (int seed = 0; seed < d.seeds; ++seed) {
                sm.Build(d.w, d.h, static_cast<unsigned>(seed * 31 + d.w));
                const int n = d.w * d.h;
                // changed plots: every map plot, out-of-range coordinates, and a copy of a map plot whose own
                // attributes differ (the predicate must look at the MAP's plot at that index).
                std::vector<FakePlot> extra;
                FakeAttr junk{};
                junk.owner = 5;
                junk.cityId = 12345;
                const int16_t coords[][2] = { { -1, 0 }, { -5, 0 }, { 0, -1 }, { static_cast<int16_t>(d.w), static_cast<int16_t>(d.h) },
                                              { 0, static_cast<int16_t>(d.h) }, { 1000, 1000 }, { -32768, -32768 } };
                for (const auto& xy : coords) {
                    FakePlot p{};
                    p.vtbl = g_plotVt;
                    p.x = xy[0];
                    p.y = xy[1];
                    p.attr = &junk;
                    extra.push_back(p);
                }
                if (n > 0) {
                    FakePlot copy = sm.plots[static_cast<size_t>(n - 1)];
                    copy.attr = &junk;
                    extra.push_back(copy);
                }
                std::vector<const FakePlot*> changed;
                for (int i = 0; i < n; ++i) changed.push_back(&sm.plots[static_cast<size_t>(i)]);
                for (const FakePlot& p : extra) changed.push_back(&p);
                for (int16_t pl : players)
                    for (int16_t ty : types)
                        for (int32_t id : idsK) {
                            const PlotKey key{ pl, ty, id };
                            for (const FakePlot* plot : changed) {
                                GameVec full{}, fast{};
                                F_GPP(&sm.cp, &key, &full);
                                const long long ret = Fast_GetPurchasedPlots(&sm.cp, &key, &fast, plot);
                                const int idx = F_GetIndex(plot);
                                long long occ = 0;
                                for (int32_t* q = full.begin; q != full.end; ++q) occ += (*q == idx);
                                const bool expectHit = occ > 0;
                                const bool ok = occ <= 1 && ret == (fast.end - fast.begin) &&
                                                (expectHit ? (ret == 1 && fast.begin[0] == idx) : (ret == 0 && fast.begin == fast.end));
                                if (!ok) ++bad;
                                for (int en = 0; en < 2; ++en)
                                    if (!SameCalls(CallerLoop(full, plot, &sm, en != 0), CallerLoop(fast, plot, &sm, en != 0))) ++badCalls;
                                hits += expectHit;
                                outOfRange += static_cast<uint32_t>(idx) >= static_cast<uint32_t>(n);
                                ++cases;
                                FreeVec(full);
                                FreeVec(fast);
                            }
                        }
            }
        char name[256];
        snprintf(name, sizeof name, "equivalence: %lld cases (%lld hits, %lld out-of-range plots): filtered == membership in full vector", cases,
                 hits, outOfRange);
        Check(bad == 0 && cases > 100000 && hits > 1000 && outOfRange > 1000, name);
        Check(badCalls == 0, "equivalence: SetState calls (count, order, arguments) identical for enabled and disabled requirements");
        Check(g_allocLive == 0, "equivalence: every vector the filtered path filled is released by the caller's free");
        Check(g_stats.Pending(aggr::kPlotCalls) == cases && g_stats.Pending(aggr::kPlotMatched) == hits &&
                  g_stats.Pending(aggr::kPlotFallback) == 0, "counters: plot_calls / plot_matched match, no fallback");
    }

    // ---- fallback when a vtable slot is not the verified function ----
    {
        Load(nullptr);
        sm.Build(4, 3, 7, g_mapVtAlt, g_plotVt);
        PlotKey key{ sm.attrs[2].owner, 2, sm.attrs[2].cityId };
        GameVec full{}, fast{};
        F_GPP(&sm.cp, &key, &full);
        const long long before = g_gppCalls;
        Fast_GetPurchasedPlots(&sm.cp, &key, &fast, &sm.plots[2]);
        const bool same = (full.end - full.begin) == (fast.end - fast.begin) &&
                          std::equal(full.begin, full.end, fast.begin);
        Check(g_gppCalls == before + 1 && same && g_stats.Pending(aggr::kPlotFallback) == 1,
              "map vtable slot not GetPlotUnchecked: original GetPurchasedPlots run, identical vector, plot_fallback=1");
        FreeVec(full);
        FreeVec(fast);
        sm.Build(4, 3, 7, g_mapVt, g_plotVtAlt);
        F_GPP(&sm.cp, &key, &full);
        Fast_GetPurchasedPlots(&sm.cp, &key, &fast, &sm.plots[2]);
        Check((full.end - full.begin) == (fast.end - fast.begin) && std::equal(full.begin, full.end, fast.begin) &&
                  g_stats.Pending(aggr::kPlotFallback) == 2, "plot vtable slot not GetCityAttributes: original run, identical vector");
        FreeVec(full);
        FreeVec(fast);
    }

    // ---- verify mode ----
    {
        Load("VerifyPlotChanged=3\n");
        Check(LoaderLogHas("FastPlotChangedRequirement=on (verify first 3 calls)"), "verify: summary names the count");
        sm.Build(4, 3, 11);
        const long long gpp0 = g_gppCalls;
        g_allocLive = 0;
        for (int i = 0; i < 5; ++i) {
            PlotKey key{ sm.attrs[i].owner, 2, sm.attrs[i].cityId };
            GameVec v{};
            Fast_GetPurchasedPlots(&sm.cp, &key, &v, &sm.plots[i]);
            FreeVec(v);
        }
        Check(g_gppCalls - gpp0 == 3 && g_stats.Pending(aggr::kPlotVerified) == 3 && g_stats.Pending(aggr::kPlotMismatch) == 0 &&
                  g_allocLive == 0, "verify: first 3 calls also run the original (3 compared, 0 mismatches, temp vectors freed)");
        OnUnload();
        Check(LoaderLogHas("VerifyPlotChanged: 3 call(s) compared with the original GetPurchasedPlots, 0 mismatch(es)"),
              "verify: unload summary 3 compared / 0 mismatches");

        Load("VerifyPlotChanged=10\n");
        sm.Build(4, 3, 11);
        PlotKey key{ sm.attrs[6].owner, 2, sm.attrs[6].cityId };
        g_gppDropIndex = 6;   // the "original" now disagrees for plot 6
        GameVec v{};
        Fast_GetPurchasedPlots(&sm.cp, &key, &v, &sm.plots[6]);
        FreeVec(v);
        g_gppDropIndex = INT_MIN;
        Check(g_stats.Pending(aggr::kPlotMismatch) == 1 && ReadLog().find("VerifyPlotChanged MISMATCH: plot index=6") != std::string::npos,
              "verify: a disagreeing original is counted and logged");
    }

    // ---- per-turn row ----
    {
        Load(nullptr);
        sm.Build(4, 3, 3);
        g_game.turn = 40;
        int matched = 0;
        for (int i = 0; i < 4; ++i) {
            PlotKey key{ sm.attrs[0].owner, 2, sm.attrs[0].cityId };
            GameVec v{};
            matched += Fast_GetPurchasedPlots(&sm.cp, &key, &v, &sm.plots[i]) ? 1 : 0;
            FreeVec(v);
        }
        g_game.turn = 41;
        PlotKey key{ 99, 2, 99 };
        GameVec v{};
        Fast_GetPurchasedPlots(&sm.cp, &key, &v, &sm.plots[0]);
        char want[128];
        snprintf(want, sizeof want, "turn=40 skipped=0 ai_calls=0 ai_ms=0.0 plot_calls=4 plot_matched=%d plot_ms=", matched);
        const std::string log = ReadLog();
        Check(matched >= 1 && log.find(want) != std::string::npos && log.find("plot_fallback=0 plot_verified=0 plot_mismatch=0\r\n") != std::string::npos,
              "per-turn row: plot_calls / plot_matched / plot_ms written when the turn changes");
        OnUnload();
        Check(ReadLog().find("turn=41 skipped=0 ai_calls=0 ai_ms=0.0 plot_calls=1 plot_matched=0") != std::string::npos,
              "per-turn row: last turn written at unload");
    }

    // ---- refusals and conflicts (call site) ----
    {
        int r = Load(nullptr, [] { memcpy(At(0x9684a9), "\xE8\x00\x00\x00\x00", 5); });
        Check(r == 1 && !g_plotPatched && g_patchCalls == 0 && LoaderLogHas("OpcCall") &&
                  LoaderLogHas("FastPlotChangedRequirement=NOT ACTIVE (verification failed)"),
              "call site already changed (another plugin's patch): refused, Patch not called, great works still on");
        r = Load(nullptr, [] { At(0xeb65 + 2)[0] = 0x03; });   // mov r14d,2 -> 3 in GetPurchasedPlots
        Check(!g_plotPatched && g_patchCalls == 0 && LoaderLogHas("GppBody"), "GetPurchasedPlots body differs (predicate): refused");
        r = Load(nullptr, [] { At(0x9684df + 3)[0] = 0x01; });   // cmp byte [rsi+1Ch],0 -> 1
        Check(!g_plotPatched && g_patchCalls == 0 && LoaderLogHas("OpcTail"), "OnPlotChanged loop after the call differs: refused");
        r = Load(nullptr, [] { At(0x9683f2 + 2)[0] = 0xF9; });   // mov r15,rdx -> mov r15,rcx
        Check(!g_plotPatched && g_patchCalls == 0 && LoaderLogHas("OpcBody"), "OnPlotChanged: r15 no longer the plot argument: refused");
        r = Load(nullptr, [] { At(0x52f40 + 13)[0] = 0xB0; });  // GetPlotUnchecked reads another field
        Check(!g_plotPatched && g_patchCalls == 0, "GetPlotUnchecked differs: refused");
        r = Load(nullptr, [] { At(0x4c226 + 3)[0] ^= 0x10; });  // attribute array pointer elsewhere
        Check(!g_plotPatched && g_patchCalls == 0, "city-attribute lookup reads another array: refused");
        r = Load(nullptr, [] { unsigned char* p = At(0x9683e0); p[0] = 0xE9; p[1] = 1; p[2] = 2; p[3] = 3; p[4] = 4; });
        Check(g_plotPatched && g_patchCalls == 1, "OnPlotChanged entry hooked by another plugin (e.g. a profiler count): call-site patch still applied");
        g_patchRefuse = true;
        r = Load(nullptr);
        g_patchRefuse = false;
        Check(r == 1 && !g_plotPatched && g_patchCalls == 1 && memcmp(At(0x9684a9), "\xE8\x92\x66\x6A\xFF", 5) == 0 &&
                  LoaderLogHas("refused the patch"), "loader refuses the patch: not active, bytes untouched, logged");
        g_patchRefuse = true;
        r = Load("SkipHumanGreatWorks=0\n");
        g_patchRefuse = false;
        Check(r == 0, "only the patch was requested and it was refused: OnLoad returns 0");
        auto savedPatch = g_api->Patch;
        g_api->Patch = nullptr;
        r = Load(nullptr);
        g_api->Patch = savedPatch;
        Check(!g_plotPatched && LoaderLogHas("does not offer Patch/Unpatch"), "loader without Patch/Unpatch: not active, logged");
        r = Load("FastPlotChangedRequirement=0\n");
        Check(r == 1 && !g_plotPatched && g_patchCalls == 0, "FastPlotChangedRequirement=0: Patch never called");
        r = Load("SkipHumanGreatWorks=0\nFastPlotChangedRequirement=0\n");
        Check(r == 1 && g_patchCalls == 0 && g_installCalls == 0 && LoaderLogHas("all options are off"), "all options off: nothing installed");
        r = Load("SkipHumanGreatWorks=0\n");
        Check(r == 1 && g_plotPatched && g_installCalls == 0, "only FastPlotChangedRequirement: OnLoad returns 1 with no hooks");
    }

    if (g_plotPatched) OnUnload();

    DeleteFileW(g_ini.c_str());
    DeleteFileW(g_logFile.c_str());
    RemoveDirectoryW(g_dir.c_str());
    printf("%d passed, %d failed\n", g_pass, g_fail);
    printf(g_fail ? "FAILED\n" : "ALL PASS\n");
    return g_fail;
}
