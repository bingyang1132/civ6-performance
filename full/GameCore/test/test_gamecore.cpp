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
static const char* g_extraIni = "";   // no FastPlotChangedRequirement in this build: Load(nullptr) = no ini file
// Loads the plugin with the given ini text (nullptr = no ini file) on a fresh fake image.
// mutate() may change the image before OnLoad.
static int Load(const char* iniText, void (*mutate)() = nullptr) {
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
#undef SWAP
    return r;
}
static void CallExecute(FakeJob* job, unsigned thread) { reinterpret_cast<FnExecute>(Detour(0x422bd0))(job, thread); }



int main() {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    g_dir = std::wstring(tmp) + L"civ6perf_aggr_test";
    CreateDirectoryW(g_dir.c_str(), nullptr);
    g_ini = g_dir + L"\\Civ6Perf_GameCore.ini";
    g_logFile = g_dir + L"\\Civ6Perf_GameCore.log";

    // ---- ini parsing (great-works-only build: SkipHumanGreatWorks is the only key) ----
    {
        aggr::Config c = aggr::ParseConfig("");
        Check(c.skipHumanGreatWorks && c.warnings.empty(), "ini: empty text -> default SkipHumanGreatWorks=1");
        DeleteFileW(g_ini.c_str());
        c = aggr::LoadConfig(g_ini);
        Check(!c.fileFound && c.skipHumanGreatWorks, "ini: missing file -> defaults, fileFound=0");
        c = aggr::ParseConfig("[Civ6Perf_GameCore]\r\nSkipHumanGreatWorks=0\r\n");
        Check(!c.skipHumanGreatWorks && c.warnings.empty(), "ini: explicit 0");
        c = aggr::ParseConfig("\xEF\xBB\xBF; 注释 comment\n  skiphumangreatworks = no ; inline\n# x\n");
        Check(!c.skipHumanGreatWorks && c.warnings.empty(), "ini: BOM, case, spaces, inline comment, yes/no");
        c = aggr::ParseConfig("SkipHumanGreatWorks=maybe\nFoo=1\njunk\n");
        Check(c.skipHumanGreatWorks && c.warnings.size() == 3, "ini: bad value keeps the default; unknown key and junk line warn");
        c = aggr::ParseConfig("FastPlotChangedRequirement=1\nverifyplotchanged=5\n");
        Check(c.skipHumanGreatWorks && c.warnings.size() == 2 && c.warnings[0].find("FastPlotChangedRequirement ignored") == 0 &&
                  c.warnings[1].find("verifyplotchanged ignored") == 0,
              "ini: FastPlotChangedRequirement / VerifyPlotChanged (0.1.x keys) are ignored with a warning");
        std::wstring w = L"\xFEFF[x]\r\nSkipHumanGreatWorks=0\r\n";
        WriteFileBytes(g_ini, std::string(reinterpret_cast<const char*>(w.data()), w.size() * 2));
        c = aggr::LoadConfig(g_ini);
        Check(c.fileFound && !c.skipHumanGreatWorks, "ini: UTF-16LE file");
        wchar_t exe[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring shipped(exe);
        shipped = shipped.substr(0, shipped.find_last_of(L'\\')) +
                  L"\\..\\..\\Civ6PerformancePlugins\\Binaries\\Win64\\Plugins\\GameCore\\Civ6Perf_GameCore.ini";
        c = aggr::LoadConfig(shipped);
        Check(c.fileFound && c.skipHumanGreatWorks && c.warnings.empty(),
              "ini: shipped Civ6Perf_GameCore.ini -> SkipHumanGreatWorks=1, no warnings");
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
        Check(CountRows(log) == 2 && log.find("turn=11 skipped=1 ai_calls=0 ai_ms=0.0\r\n") != std::string::npos,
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

    // ---- this build: FastPlotChangedRequirement is not compiled in ----
    {
        int r = Load(nullptr);
        Check(r == 1 && Detour(0x422bd0) && g_installCalls == 1 && g_patchCalls == 0 &&
                  memcmp(At(0x9684a9), "\xE8\x92\x66\x6A\xFF", 5) == 0,
              "gw-only defaults: Execute hooked, Patch never called, call site 0x9684a9 untouched");
        Check(LoaderLogHas("SkipHumanGreatWorks=on, turn numbers verified; FastPlotChangedRequirement=off (not in this build"),
              "gw-only: summary line says SkipHumanGreatWorks on, FastPlotChangedRequirement off");
        OnUnload();
        // Another plugin (the base plugin's CityPlotScan) hooks or patches the plot addresses: not checked, not logged.
        r = Load(nullptr, [] {
            unsigned char* p = At(0x9683e0);
            p[0] = 0xE9; p[1] = 1; p[2] = 2; p[3] = 3; p[4] = 4;
            p = At(0xeb40);
            p[0] = 0xE9; p[1] = 5; p[2] = 6; p[3] = 7; p[4] = 8;
            memcpy(At(0x9684a9), "\xE8\x00\x00\x00\x00", 5);
            At(0x10aa90 + 3)[0] ^= 0xFF;
        });
        Check(r == 1 && Detour(0x422bd0) && g_patchCalls == 0 && !LoaderLogHas("OnPlotChanged") &&
                  !LoaderLogHas("GetPurchasedPlots") && !LoaderLogHas("FindUpdateChange") && !LoaderLogHas("OpcCall"),
              "gw-only: hooks/patches at the plot addresses are neither checked nor logged; great works still on");
        OnUnload();
        r = Load("FastPlotChangedRequirement=1\nVerifyPlotChanged=5\n");
        Check(r == 1 && Detour(0x422bd0) && g_patchCalls == 0 && LoaderLogHas("ini: FastPlotChangedRequirement ignored") &&
                  LoaderLogHas("ini: VerifyPlotChanged ignored"),
              "gw-only: leftover 0.1.x plot keys in the ini are ignored with a warning, nothing patched");
        OnUnload();
    }

    DeleteFileW(g_ini.c_str());
    DeleteFileW(g_logFile.c_str());
    RemoveDirectoryW(g_dir.c_str());
    printf("%d passed, %d failed\n", g_pass, g_fail);
    printf(g_fail ? "FAILED\n" : "ALL PASS\n");
    return g_fail;
}
