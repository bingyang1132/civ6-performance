// Civ6Perf_GameCore - the GameCore plugin of 文明6性能优化-可选插件 / Civ6 Performance - Optional Plugins.
// Civ6DllLoader 1.5.5 GameCore plugin (Civ6DllLoader: https://github.com/sociometry/Civ6DllLoader).
// Independent implementation written against the game's own machine code; no code from any other mod.
// Supported game build: GameCore_XP2_FinalRelease.dll of Steam 1.0.12.74 only (see AggrTargets.h).
//
// 1. SkipHumanGreatWorks (default on). Hook GameCore::AI::CultureAi_GreatWorks::Execute (0x422bd0),
//    the "Great Work Collection Analysis" job that every player's AI turn activation submits and
//    waits for. For a human player its result (a list of great-work move requests) is never
//    executed (CultureAi::DoTurnActivate 0x413e02..0x413e09 skips ExecuteRequests for humans), yet
//    the job runs the full generalized-assignment search. For a human we do only what the job ends
//    with in vanilla - CalculateGreatWorkValues(this) (0x4218f0, the saved/hashed value arrays) and
//    the done flag [this+0x30] = 1 (0x423851) - and return. AI players run the original, timed.
//    The GreatWorkOptimizer module of Civ6BasePlugin_GameCore (Civ6DllMods,
//    https://github.com/sociometry/Civ6DllMods) hooks the same address and does the same for human
//    players. If it (or any other plugin) already holds 0x422bd0, this feature yields: nothing is
//    hooked there, the log says so, and FastPlotChangedRequirement still works.
// 2. FastPlotChangedRequirement (default on, result-identical). GameEffects::Requirements::
//    CityHasResourceTypeImproved::OnPlotChanged (0x9683e0) runs for every instance of that
//    requirement on every plot ownership/improvement signal and calls Map::CityPlots::
//    GetPurchasedPlots (0xeb40), a scan of the whole map, only to test whether the ONE changed plot
//    belongs to its city. The call at 0x9684a9 is redirected (loader Patch of the 5-byte E8 rel32,
//    restored with Unpatch at unload) to Fast_GetPurchasedPlots, which applies GetPurchasedPlots'
//    own predicate to that plot only and pushes it with the game's own DoInsertValue. SetState calls
//    are identical in count, order and arguments (argument at Fast_GetPurchasedPlots below).
//    VerifyPlotChanged=N compares the first N calls with the original.
//
// Every address is checked before anything is hooked: function entry bytes, the exact instructions
// the contract depends on (call/flag sites) and the rel32 operands that tie them together. Anything
// unexpected -> that feature is not installed and the reason is logged (fail closed).
//
// Loader 1.5.5 allows one plugin detour per address (InstallHook refuses a second one; it does not
// chain). If another plugin already owns one of our addresses we log it and leave that feature off.
#ifndef CIV6_PLUGIN_GAMECORE
#define CIV6_PLUGIN_GAMECORE
#endif
#include "HookAPI.h"
#include "AggrTargets.h"
#include "AggrCore.h"
#include <type_traits>
#include <intrin.h>

static const char* const kPlugin = "Civ6Perf_GameCore";
static const char* const kVersion = "0.1.0";

// ---- game function types ----
typedef void(__fastcall* FnExecute)(void* job, unsigned threadIndex);
typedef void(__fastcall* FnCalcValues)(void* job);
typedef bool(__fastcall* FnIsHuman)(const void* player);
// FastPlotChangedRequirement
struct GameVec {             // eastl::vector<int> as OnPlotChanged builds it at [rsp+20h]
    int32_t* begin;
    int32_t* end;
    int32_t* cap;
    void* alloc;             // eastl::allocator (stateless; 0x36e20 ignores it)
};
struct PlotKey {             // GetPurchasedPlots' second argument, built at 0x968464..0x968480
    int16_t player;          // compared with (int16)(int8)attr[+0x1c]   (0xeb95)
    int16_t type;            // must be 2                                 (0xeb9f)
    int32_t id;              // compared with attr[+0xc]                  (0xeb9a)
};
static_assert(sizeof(GameVec) == 0x20 && sizeof(PlotKey) == 8, "layouts");
typedef long long(__fastcall* FnGetPurchasedPlots)(void* cityPlots, const void* key, void* vec);
typedef int(__fastcall* FnGetIndex)(const void* plot);
typedef void*(__fastcall* FnGetPlot)(void* map, unsigned index);
typedef const char*(__fastcall* FnGetAttrs)(const void* plot);
typedef void(__fastcall* FnDoInsert)(void* vec, int32_t* pos, const int32_t* value);
typedef void(__fastcall* FnVecFree)(void* alloc, void* p, size_t bytes);

// ---- state (reset in OnLoad; a GameCore plugin is reloaded with every GameCore load) ----
static HookAPI* g_api = nullptr;
static aggr::Config g_cfg;
static aggr::LogFile g_log;
static aggr::TurnStats g_stats;
static FnExecute g_origExecute = nullptr;
static FnCalcValues g_calcValues = nullptr;
static FnIsHuman g_isHuman = nullptr;
static void* const volatile* g_ppCurrentGame = nullptr;            // confirmed from code, else null
static bool g_gwHooked = false;
// FastPlotChangedRequirement
static FnGetPurchasedPlots g_gpp = nullptr;      // 0xeb40, the original (verify mode / fallback)
static FnGetIndex g_getIndex = nullptr;          // 0x5f2d0
static FnDoInsert g_doInsert = nullptr;          // 0x34df40
static FnVecFree g_vecFree = nullptr;            // 0x36e20
static const void* g_expGetPlot = nullptr;       // 0x52f40: the map vtable slot must hold this
static const void* g_expGetAttrs = nullptr;      // 0x5f090: the plot vtable slot must hold this
static unsigned char* g_plotSite = nullptr;      // 0x9684a9 while patched
static unsigned char* g_plotStub = nullptr;      // near stub (VirtualAlloc) while patched
static bool g_plotPatched = false;
static volatile LONG64 g_plotVerifyLeft = 0;
static volatile LONG g_plotMismatchLogged = 0;
static const LONG kMaxMismatchLines = 20;
// Offline tests only: redirect the ini and the plugin log (empty in the game).
static std::wstring g_iniPathOverride;
static std::wstring g_logPathOverride;

// ---- logging: loader log (Civ6DllLoader_Loader.log, which prefixes our name) + our own file ----
static void Say(const char* fmt, ...) {
    char msg[1800];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    if (g_api && g_api->Log) g_api->Log("%s", msg);
    g_log.Line("%s", msg);
}

static void WriteTurnRow(const aggr::TurnRow& r, double ms, double plotMs) {
    using namespace aggr;
    g_log.Line("turn=%d skipped=%lld ai_calls=%lld ai_ms=%.1f plot_calls=%lld plot_matched=%lld plot_ms=%.1f plot_fallback=%lld"
               " plot_verified=%lld plot_mismatch=%lld",
               r.turn, r.gwSkipped, r.gwAiCalls, ms, r.ctr[kPlotCalls], r.ctr[kPlotMatched], plotMs, r.ctr[kPlotFallback],
               r.ctr[kPlotVerified], r.ctr[kPlotMismatch]);
}

static int CurrentTurn() {
    if (!g_ppCurrentGame) return -1;
    const char* game = static_cast<const char*>(*g_ppCurrentGame);
    if (!game) return -1;
    return *reinterpret_cast<const volatile int*>(game + aggr::kOffGameTurn);
}

// ---- detours ----
// void CultureAi_GreatWorks::Execute(this = rcx, unsigned threadIndex = edx). Runs on job worker
// threads (or the game thread inside WaitForJobs). IsHuman is a read-only configuration lookup.
static void __fastcall Detour_Execute(void* job, unsigned threadIndex) {
    char* self = static_cast<char*>(job);
    const void* player = *reinterpret_cast<void* const*>(self + aggr::kOffJobPlayer);
    const int turn = CurrentTurn();
    if (player && g_isHuman(player)) {
        g_calcValues(job);                                                       // vanilla 0x423820
        *reinterpret_cast<volatile unsigned char*>(self + aggr::kOffJobDone) = 1;  // vanilla 0x423851
        g_stats.AddGwSkip(turn);
        return;
    }
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    g_origExecute(job, threadIndex);
    QueryPerformanceCounter(&t1);
    g_stats.AddGwAi(turn, t1.QuadPart - t0.QuadPart);
}


// ---- FastPlotChangedRequirement ----
// Replaces, at the single call site 0x9684a9 only, `GetPurchasedPlots(cityPlots, &key, &vec)`.
// Reached through the near stub (mov r9, r15; jmp): plot = OnPlotChanged's r15, the Plot* the signal
// delivered (0x9683f2 mov r15, rdx; tested non-null at 0x968422; r15 is not written again before
// 0x9684a9 and callees preserve it). Stack and the other registers are exactly as for the original
// call, so this is an ordinary x64 function returning to 0x9684ae.
//
// GetPurchasedPlots (0xeb40..0xebf2) is, for N = (uint32)[map+0x30], map = [cityPlots+0x10]:
//     for i = N-1 down to 0:
//         a = map->vtbl[0x90](map, i)->vtbl[0x30](...)       GetPlotUnchecked, GetCityAttributes
//         if (int16)(int8)a[0x1c] == key.player && (int32)a[0xc] == key.id && key.type == 2: push i
//     return (vec.end - vec.begin) >> 2
// The caller only ever asks whether GetIndex(plot) is in that vector (0x9684d1..0x968508), so the
// only element that can matter is i = GetIndex(plot), present iff i < N (unsigned, like the loop) and
// the predicate holds for map plot i. That is what we push - with the same predicate, through the
// same virtual calls, with the same push code (fast path, else DoInsertValue 0x34df40) so the
// caller's free (0x968532 -> 0x36e20) releases what the game's own allocator handed out.
// The two vtable slots must hold the verified (pure, read-only) functions; otherwise the original
// GetPurchasedPlots is run instead (counted as plot_fallback).
static long long VecSize(const GameVec* v) { return (reinterpret_cast<const char*>(v->end) - reinterpret_cast<const char*>(v->begin)) >> 2; }

static void PushLikeGetPurchasedPlots(GameVec* vec, int32_t index) {
    int32_t* e = vec->end;                       // 0xeba6..0xebbf
    if (e < vec->cap) {
        vec->end = e + 1;
        if (e) *e = index;
        return;
    }
    const int32_t value = index;                 // 0xebc1..0xebc9: DoInsertValue(vec, end, &i)
    g_doInsert(vec, e, &value);
}

static void VerifyPlot(void* cityPlots, const PlotKey* key, int index, bool filteredHit, bool inRange) {
    GameVec full = {};
    g_gpp(cityPlots, key, &full);
    long long hits = 0;
    bool descending = true;
    for (const int32_t* p = full.begin; p != full.end; ++p) {
        if (*p == index) ++hits;
        if (p != full.begin && static_cast<uint32_t>(p[-1]) <= static_cast<uint32_t>(*p)) descending = false;
    }
    const long long size = VecSize(&full);
    if (full.begin)                              // exactly as the caller frees it (0x96851e..0x968532)
        g_vecFree(&full.alloc, full.begin,
                  static_cast<size_t>(reinterpret_cast<char*>(full.cap) - reinterpret_cast<char*>(full.begin)) & ~size_t(3));
    g_stats.Count(aggr::kPlotVerified, 1);
    if ((hits > 0) == filteredHit && hits <= 1 && descending) return;
    g_stats.Count(aggr::kPlotMismatch, 1);
    if (InterlockedIncrement(&g_plotMismatchLogged) <= kMaxMismatchLines)
        g_log.Line("VerifyPlotChanged MISMATCH: plot index=%d (in range %d) key={player=%d type=%d id=%d} filtered=%d "
                   "original: %lld hit(s), descending=%d, vector size %lld", index, inRange ? 1 : 0, key->player, key->type,
                   key->id, filteredHit ? 1 : 0, hits, descending ? 1 : 0, size);
}

static long long __fastcall Fast_GetPurchasedPlots(void* cityPlots, const void* keyp, void* vecp, const void* plot) {
    const unsigned long long t0 = __rdtsc();
    using namespace aggr;
    GameVec* vec = static_cast<GameVec*>(vecp);
    const PlotKey* key = static_cast<const PlotKey*>(keyp);
    g_stats.Touch(CurrentTurn());
    char* map = *reinterpret_cast<char* const*>(static_cast<char*>(cityPlots) + kOffCityPlotsMap);
    void* const* mapVt = *reinterpret_cast<void* const* const*>(map);
    const void* getPlot = mapVt[kVtMapGetPlot / sizeof(void*)];
    long long result;
    if (getPlot != g_expGetPlot) {
        result = g_gpp(cityPlots, keyp, vecp);
        g_stats.Count(kPlotFallback, 1);
    } else {
        const uint32_t n = *reinterpret_cast<const uint32_t*>(map + kOffMapPlotCount);
        const int index = g_getIndex(plot);
        bool hit = false, fallback = false;
        const bool inRange = static_cast<uint32_t>(index) < n;
        if (inRange) {
            const void* q = reinterpret_cast<FnGetPlot>(const_cast<void*>(getPlot))(map, static_cast<unsigned>(index));
            void* const* plotVt = *reinterpret_cast<void* const* const*>(q);
            const void* getAttrs = plotVt[kVtPlotGetAttrs / sizeof(void*)];
            if (getAttrs != g_expGetAttrs) {
                fallback = true;
            } else {
                const char* a = reinterpret_cast<FnGetAttrs>(const_cast<void*>(getAttrs))(q);
                hit = static_cast<int16_t>(*reinterpret_cast<const int8_t*>(a + kOffAttrOwner)) == key->player &&
                      *reinterpret_cast<const int32_t*>(a + kOffAttrCityId) == key->id && key->type == kKeyTypeCity;
            }
        }
        if (fallback) {
            result = g_gpp(cityPlots, keyp, vecp);
            g_stats.Count(kPlotFallback, 1);
        } else {
            if (hit) PushLikeGetPurchasedPlots(vec, index);
            result = VecSize(vec);
            if (g_plotVerifyLeft > 0 && InterlockedDecrement64(&g_plotVerifyLeft) >= 0)
                VerifyPlot(cityPlots, key, index, hit, inRange);
            if (hit) g_stats.Count(kPlotMatched, 1);
        }
    }
    g_stats.Count(kPlotCalls, 1);
    g_stats.Count(kPlotTicks, static_cast<long long>(__rdtsc() - t0));
    return result;
}

// Plugin-owned executable memory within +-2 GB of `near` (a rel32 call must reach it). Walks the
// address space region by region, first downwards then upwards, and takes the first free
// allocation-granularity block. Returned RW; the caller writes the stub and makes it RX.
static unsigned char* AllocNear(const void* nearAddr, size_t size) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t gran = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000;
    const uintptr_t minApp = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
    const uintptr_t maxApp = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);
    const uintptr_t t = reinterpret_cast<uintptr_t>(nearAddr);
    const uintptr_t reach = 0x7FF00000;   // margin below 2 GB for the stub size and the rel32 base
    const uintptr_t lo = (t > reach + minApp) ? t - reach : minApp;
    const uintptr_t hi = (maxApp - t > reach) ? t + reach : maxApp;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = (t / gran) * gran; a >= lo && a >= gran;) {
        if (!VirtualQuery(reinterpret_cast<void*>(a), &mbi, sizeof mbi)) break;
        if (mbi.State == MEM_FREE) {
            void* p = VirtualAlloc(reinterpret_cast<void*>(a), size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (p) return static_cast<unsigned char*>(p);
        }
        const uintptr_t base = reinterpret_cast<uintptr_t>(mbi.State == MEM_FREE ? mbi.BaseAddress : mbi.AllocationBase);
        if (base < gran) break;
        const uintptr_t next = ((base - 1) / gran) * gran;
        if (next >= a) break;
        a = next;
    }
    for (uintptr_t a = ((t + gran - 1) / gran) * gran; a <= hi;) {
        if (!VirtualQuery(reinterpret_cast<void*>(a), &mbi, sizeof mbi)) break;
        if (mbi.State == MEM_FREE) {
            void* p = VirtualAlloc(reinterpret_cast<void*>(a), size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (p) return static_cast<unsigned char*>(p);
        }
        const uintptr_t endR = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        const uintptr_t next = ((endR + gran - 1) / gran) * gran;
        if (next <= a) break;
        a = next;
    }
    return nullptr;
}

static bool FitsRel32(const unsigned char* from, const unsigned char* to) {
    const long long d = reinterpret_cast<long long>(to) - reinterpret_cast<long long>(from);
    return d >= INT32_MIN && d <= INT32_MAX;
}


// ---- address checks ----
// Raw RVAs of the reference build (ResolveByRvaEx, no correction). The loader's ResolveByRva would
// treat them as RVAs of the build its own symbol database came from and remap them; that is never
// used here, because the call/flag sites below are build-specific anyway.
template <class F>
static inline void* CallRvaRaw(F f, uintptr_t rva) {
    if constexpr (std::is_invocable_v<F, HookImageId, uintptr_t, size_t, HookImageSection>)
        return f(kHookImageGameCoreXP2, rva, size_t(1), kSectionImage);   // SDK 1.1.2
    else
        return f(kHookImageGameCoreXP2, rva, kSectionImage);              // SDK 1.5.5
}
static unsigned char* Raw(uintptr_t rva) { return static_cast<unsigned char*>(CallRvaRaw(g_api->ResolveByRvaEx, rva)); }

struct Checked {
    unsigned char* addr = nullptr;
    aggr::Entry entry = aggr::Entry::Mismatch;
    bool usable() const { return addr && entry != aggr::Entry::Mismatch; }
};
static Checked g_pro[aggr::kPrologueCount];
static std::string g_failed;   // ids of failed checks, for the log

static void Fail(const char* id) {
    if (!g_failed.empty()) g_failed += ",";
    g_failed += id;
}
static void CheckPrologues() {
    for (int i = 0; i < aggr::kPrologueCount; ++i) {
        const aggr::Prologue& t = aggr::kPrologues[i];
        Checked c;
        c.addr = Raw(t.rva);
        c.entry = aggr::ClassifyEntry(c.addr, t.bytes, t.len);
        g_pro[i] = c;
        if (c.entry == aggr::Entry::Mismatch) {
            Say("%s (rva 0x%llx): entry bytes do not match the reference build (at %p) / 入口字节与参考版本不符", t.label,
                static_cast<unsigned long long>(t.rva), static_cast<void*>(c.addr));
            Fail(t.id);
        } else if (c.entry == aggr::Entry::HookedByOther) {
            Say("%s (rva 0x%llx): entry already hooked by another plugin (rest of the prologue matches) / 入口已被其他插件挂钩",
                t.label, static_cast<unsigned long long>(t.rva));
        }
    }
}
static bool SiteOk(const char* id) {
    for (const aggr::Site& s : aggr::kSites) {
        if (strcmp(s.id, id) != 0) continue;
        const unsigned char* p = Raw(s.rva);
        if (p && memcmp(p, s.bytes, s.len) == 0) return true;
        Say("code check %s (rva 0x%llx) failed / 代码校验失败", id, static_cast<unsigned long long>(s.rva));
        Fail(id);
        return false;
    }
    Fail(id);
    return false;
}
// rel32 at the instruction must point exactly at the expected RVA.
static bool RelOk(const char* id) {
    for (const aggr::Rel& r : aggr::kRels) {
        if (strcmp(r.id, id) != 0) continue;
        const unsigned char* p = Raw(r.rva);
        const unsigned char* want = Raw(r.target);
        if (p && want) {
            int32_t disp = 0;
            memcpy(&disp, p + r.dispOff, sizeof disp);
            if (p + r.insnLen + disp == want) return true;
        }
        Say("rel32 check %s (rva 0x%llx -> 0x%llx) failed / 相对地址校验失败", id, static_cast<unsigned long long>(r.rva),
            static_cast<unsigned long long>(r.target));
        Fail(id);
        return false;
    }
    Fail(id);
    return false;
}
static bool Usable(aggr::PrologueId id) { return g_pro[id].usable(); }


// ---- FastPlotChangedRequirement: call-site patch through the loader ----
// Civ6DllLoader 1.5.5 HookAPI::Patch(target, bytes, len) / Unpatch(target) (thirdparty/Civ6DllLoader
// DllLoaderRuntime/PatchRegistry.cpp): saves the bytes it overwrites per owner, refuses a range that
// overlaps another target's patch or the 32-byte prologue window of an installed hook (and InstallHook
// refuses a prologue that overlaps a registered patch), handles page protection and the instruction
// cache. The loader never undoes a plugin's patch itself (it only drops the record at GameCore
// teardown), so OnUnload calls Unpatch. The 5-byte E8 can only reach +-2 GB, hence the near stub.
static const char* InstallPlotPatch() {
    using namespace aggr;
    if (!g_api->Patch || !g_api->Unpatch) return "the loader does not offer Patch/Unpatch";
    unsigned char* site = Raw(kRvaPlotCallSite);
    unsigned char* stub = AllocNear(site + kPlotCallLen, 4096);
    if (!stub) return "no free memory within 2 GB of the call site for the stub";
    if (!FitsRel32(site + kPlotCallLen, stub)) {
        VirtualFree(stub, 0, MEM_RELEASE);
        return "stub out of rel32 range";
    }
    memcpy(stub, kPlotStub, sizeof kPlotStub);
    const uintptr_t fn = reinterpret_cast<uintptr_t>(&Fast_GetPurchasedPlots);
    memcpy(stub + kPlotStubImm, &fn, sizeof fn);
    DWORD old = 0;
    if (!VirtualProtect(stub, 4096, PAGE_EXECUTE_READ, &old)) {
        VirtualFree(stub, 0, MEM_RELEASE);
        return "VirtualProtect(stub) failed";
    }
    FlushInstructionCache(GetCurrentProcess(), stub, sizeof kPlotStub);
    unsigned char call[kPlotCallLen] = { 0xE8 };
    const int32_t rel = static_cast<int32_t>(reinterpret_cast<intptr_t>(stub) - reinterpret_cast<intptr_t>(site + kPlotCallLen));
    memcpy(call + 1, &rel, sizeof rel);
    if (!g_api->Patch(site, call, sizeof call)) {
        VirtualFree(stub, 0, MEM_RELEASE);
        return "the loader refused the patch (another plugin patched or hooked this range; see Civ6DllLoader_Loader.log)";
    }
    if (memcmp(site, call, sizeof call) != 0) {   // the loader said yes but the bytes are not ours
        if (g_api->Unpatch(site)) VirtualFree(stub, 0, MEM_RELEASE);   // else leak the stub on purpose
        return "patched bytes read back differently";
    }
    g_plotSite = site;
    g_plotStub = stub;
    g_plotPatched = true;
    return nullptr;
}

static void RemovePlotPatch() {
    if (!g_plotPatched) return;
    g_plotPatched = false;
    const bool ok = g_api && g_api->Unpatch && g_api->Unpatch(g_plotSite);
    const bool restored = ok && memcmp(g_plotSite, aggr::kSite_OpcCall, aggr::kPlotCallLen) == 0;
    if (restored) {
        VirtualFree(g_plotStub, 0, MEM_RELEASE);
        g_log.Line("FastPlotChangedRequirement: call site restored (Unpatch)");
    } else {
        // Leave the stub mapped: the patched call may still lead to it (GameCore is about to go away).
        Say("FastPlotChangedRequirement: Unpatch %s - stub left in place / 调用点未能还原", ok ? "restored other bytes" : "failed");
    }
    g_plotSite = g_plotStub = nullptr;
}

static std::wstring PluginDir() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&PluginDir), &self);
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(self, path, MAX_PATH);
    std::wstring p(path);
    const size_t slash = p.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : p.substr(0, slash);
}
static std::wstring LogPath() {
    wchar_t base[MAX_PATH] = {};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH)) return std::wstring();
    return std::wstring(base) + L"\\Firaxis Games\\Sid Meier's Civilization VI\\Logs\\Civ6Perf_GameCore.log";
}

static void ResetState() {
    g_cfg = aggr::Config{};
    g_origExecute = nullptr;
    g_calcValues = nullptr;
    g_isHuman = nullptr;
    g_ppCurrentGame = nullptr;
    g_gwHooked = false;
    g_gpp = nullptr;
    g_getIndex = nullptr;
    g_doInsert = nullptr;
    g_vecFree = nullptr;
    g_expGetPlot = g_expGetAttrs = nullptr;
    g_plotSite = g_plotStub = nullptr;
    g_plotPatched = false;
    g_plotVerifyLeft = 0;
    g_plotMismatchLogged = 0;
    g_failed.clear();
    for (Checked& c : g_pro) c = Checked{};
}

extern "C" __declspec(dllexport) int OnLoad(HookContext* ctx) {
    if (!HookContext_IsCompatible(ctx)) return 0;
    g_api = HookAPI_Resolve(ctx);
    if (!HookAPI_RequireAll(g_api, &HookAPI::Log, &HookAPI::InstallHook, &HookAPI::ResolveByRvaEx,
                            &HookAPI::IsImageLoaded))
        return 0;
    ResetState();
    g_log.Open(g_logPathOverride.empty() ? LogPath() : g_logPathOverride);
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    g_stats.Init(&WriteTurnRow, freq.QuadPart);

    const std::wstring ini = g_iniPathOverride.empty() ? PluginDir() + L"\\Civ6Perf_GameCore.ini" : g_iniPathOverride;
    g_cfg = aggr::LoadConfig(ini);
    g_log.Line("==== %s %s loaded (文明6性能优化-可选插件 / Civ6 Performance - Optional Plugins) ====", kPlugin, kVersion);
    Say("config: %s; SkipHumanGreatWorks=%d FastPlotChangedRequirement=%d VerifyPlotChanged=%lld",
        g_cfg.fileFound ? "ini read" : "no ini, defaults", g_cfg.skipHumanGreatWorks ? 1 : 0, g_cfg.fastPlotChanged ? 1 : 0,
        g_cfg.verifyPlotChanged);
    for (const std::string& w : g_cfg.warnings) Say("ini: %s", w.c_str());

    if (!g_api->IsImageLoaded(kHookImageGameCoreXP2)) {
        Say("GameCore XP2 (Gathering Storm) is not the loaded ruleset - plugin inactive / 当前规则集不是风云变幻，插件不工作");
        return 0;
    }
    if (!g_cfg.skipHumanGreatWorks && !g_cfg.fastPlotChanged) {
        Say("all options are off in the ini - nothing hooked / 所有选项都已关闭，未挂钩");
        return 1;
    }

    // ---- verify everything the two features depend on ----
    using namespace aggr;
    CheckPrologues();
    // IsHuman: entry bytes + DoTurnActivate itself calls it on [this+0x90] (0x4012fc / 0x401303).
    const bool humanOk = Usable(kP_IsHuman) && Usable(kP_DoTurnActivate) && SiteOk("DtaLoadPlayer") &&
                         SiteOk("DtaCallIsHuman") && RelOk("DtaCallIsHuman");
    // Great-work job contract: player at [this+0x28]; the job ends with CalculateGreatWorkValues(this)
    // and byte [this+0x30] = 1 on its only exit.
    const bool gwOk = humanOk && Usable(kP_Execute) && Usable(kP_CalcValues) && SiteOk("ExecLoadPlayer") &&
                      SiteOk("ExecLoadThis") && SiteOk("ExecThisArg") && SiteOk("ExecCallCalc") &&
                      RelOk("ExecCallCalc") && SiteOk("ExecDoneFlag");
    // Turn number for the per-turn log: EndTurn prints "Game Turn Ended: %i" from [ms_pkCurrentGame]+0xc0.
    const bool turnOk = Usable(kP_EndTurn) && SiteOk("EndTurnGame") && RelOk("EndTurnGame") && SiteOk("EndTurnTurn");

    if (humanOk) g_isHuman = reinterpret_cast<FnIsHuman>(g_pro[kP_IsHuman].addr);
    if (gwOk) g_calcValues = reinterpret_cast<FnCalcValues>(g_pro[kP_CalcValues].addr);
    if (turnOk) g_ppCurrentGame = reinterpret_cast<void* const volatile*>(Raw(kRvaCurrentGame));
    else Say("turn number not confirmed from code - per-turn rows use turn=-1 and are written at unload / 回合号未确认");

    // FastPlotChangedRequirement: the caller around the call site (whole body except the prologue a
    // hook may cover), the call itself, GetPurchasedPlots' body (the predicate we reproduce), and the
    // functions we call or whose purity the argument needs. Short-circuit: the first failure is logged.
    bool plotOk = false;
    if (g_cfg.fastPlotChanged) {
        plotOk = Usable(kP_OnPlotChanged) && Usable(kP_GetPurchasedPlots) && Usable(kP_PlotGetIndex) && Usable(kP_EditMap) &&
                 Usable(kP_GetPlotUnchecked) && Usable(kP_GetCityAttributes) && Usable(kP_CityAttrLookup) &&
                 Usable(kP_DoInsertValue) && Usable(kP_VecFree) && Usable(kP_SetState) && SiteOk("OpcBody") &&
                 SiteOk("OpcCall") && SiteOk("OpcTail") && SiteOk("GppBody") && RelOk("OpcCall") && RelOk("OpcGetIndex") &&
                 RelOk("OpcSetState") && RelOk("OpcFree") && RelOk("GppInsert") && RelOk("IndexEditMap") &&
                 RelOk("EditMapGame") && RelOk("AttrJmp") && RelOk("AttrCount") && RelOk("AttrData");
        if (plotOk) {
            g_gpp = reinterpret_cast<FnGetPurchasedPlots>(g_pro[kP_GetPurchasedPlots].addr);
            g_getIndex = reinterpret_cast<FnGetIndex>(g_pro[kP_PlotGetIndex].addr);
            g_doInsert = reinterpret_cast<FnDoInsert>(g_pro[kP_DoInsertValue].addr);
            g_vecFree = reinterpret_cast<FnVecFree>(g_pro[kP_VecFree].addr);
            g_expGetPlot = g_pro[kP_GetPlotUnchecked].addr;
            g_expGetAttrs = g_pro[kP_GetCityAttributes].addr;
            g_plotVerifyLeft = g_cfg.verifyPlotChanged;
        }
    }

    // ---- install ----
    const char* gwState = "off";
    if (g_cfg.skipHumanGreatWorks) {
        if (!gwOk) {
            gwState = "NOT ACTIVE (verification failed)";
            Say("SkipHumanGreatWorks 未生效：地址校验失败 (%s)，可能是游戏版本不同 / SkipHumanGreatWorks NOT active: address "
                "verification failed (%s) - different game build?", g_failed.c_str(), g_failed.c_str());
        }
        else if (g_api->InstallHook(g_pro[kP_Execute].addr, reinterpret_cast<void*>(&Detour_Execute),
                                    reinterpret_cast<void**>(&g_origExecute)) && g_origExecute) {
            g_gwHooked = true;
            gwState = "on";
        } else {
            g_origExecute = nullptr;
            // Read-only check, only to name the likely owner in the log (the loader log names the real one).
            const bool basePlugin = GetModuleHandleW(L"Civ6BasePlugin_GameCore.dll") != nullptr;
            gwState = "yielded (address held by another plugin)";
            Say("SkipHumanGreatWorks 让出：AI::CultureAi_GreatWorks::Execute (0x422bd0) 已被另一个插件挂钩%s。"
                "Civ6DllMods 的 Civ6BasePlugin_GameCore（GreatWorkOptimizer 模块）对人类玩家做同样的跳过，这一项交给它；"
                "本插件的其他功能不受影响。占用者的名字见 Civ6DllLoader_Loader.log（Civ6DllLoader 1.5.5 每个地址只允许一个插件挂钩）。"
                " / SkipHumanGreatWorks yields: AI::CultureAi_GreatWorks::Execute (0x422bd0) is already hooked by another plugin%s."
                " The GreatWorkOptimizer module of Civ6BasePlugin_GameCore (Civ6DllMods) does the same skip for human players,"
                " so this feature is left to it; the other features of this plugin are unaffected. Civ6DllLoader_Loader.log names"
                " the owner (Civ6DllLoader 1.5.5 allows one plugin hook per address).",
                basePlugin ? "（Civ6BasePlugin_GameCore.dll 已加载）" : "", basePlugin ? " (Civ6BasePlugin_GameCore.dll is loaded)" : "");
        }
    }

    std::string plotState = "off";
    if (g_cfg.fastPlotChanged) {
        if (!plotOk) {
            plotState = "NOT ACTIVE (verification failed)";
            Say("FastPlotChangedRequirement 未生效：地址校验失败 (%s)，可能是游戏版本不同 / FastPlotChangedRequirement NOT active: "
                "address verification failed (%s) - different game build?", g_failed.c_str(), g_failed.c_str());
        } else if (const char* why = InstallPlotPatch()) {
            plotState = std::string("NOT ACTIVE (") + why + ")";
            Say("FastPlotChangedRequirement 未生效：无法修改调用点 0x9684a9（%s）。若其他插件修改了 OnPlotChanged (0x9683e0) 的这一段，"
                "请禁用其中一个。 / FastPlotChangedRequirement NOT active: cannot patch the call site 0x9684a9 (%s). If another "
                "plugin patches this part of OnPlotChanged (0x9683e0), disable one of them.", why, why);
        } else {
            char b[64];
            snprintf(b, sizeof b, "on (verify first %lld calls)", g_cfg.verifyPlotChanged);
            plotState = g_cfg.verifyPlotChanged ? b : "on";
        }
    }
    Say("loaded %s: SkipHumanGreatWorks=%s, turn numbers %s; FastPlotChangedRequirement=%s; per-turn rows in "
        "Logs\\Civ6Perf_GameCore.log", kVersion, gwState, turnOk ? "verified" : "unverified", plotState.c_str());
    return (g_gwHooked || g_plotPatched) ? 1 : 0;
}

extern "C" __declspec(dllexport) void OnUnload() {
    // Called while GameCore is still mapped (UnloadDLL detour, before the original). The loader
    // removes our InstallHook detours itself (RemovePluginHooks, right after this); the call-site
    // patch is ours to undo.
    RemovePlotPatch();
    g_stats.Flush();
    using namespace aggr;
    if (g_cfg.verifyPlotChanged && g_gpp)
        Say("VerifyPlotChanged: %lld call(s) compared with the original GetPurchasedPlots, %lld mismatch(es) / 校验 %lld 次，不一致 %lld 次",
            g_stats.Total(kPlotVerified), g_stats.Total(kPlotMismatch), g_stats.Total(kPlotVerified), g_stats.Total(kPlotMismatch));
    g_log.Line("unloaded");
}

#ifndef CIV6PA_NO_DLLMAIN
BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(module);
    return TRUE;
}
#endif
