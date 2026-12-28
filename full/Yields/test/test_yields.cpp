// Offline tests for Civ6Perf_Yields against the REAL game code: GameCore_XP2_FinalRelease.dll and
// Localization_FinalRelease.dll are loaded from the installed game (read only; the game itself is not started). The plugin
// source is compiled into this TU; the loader API is a small stand-in that hooks with MinHook. Originals and replacements
// run on the same inputs. Build and run: test/run.ps1.
#define CIV6PA_NO_DLLMAIN
#include "../src/Civ6Perf_Yields.cpp"
#include "MinHook.h"
#include <chrono>
#include <random>
#include <map>

// GameCore's static constructors ask the host executable for its shared empty string (capacity and length before the text).
extern "C" __declspec(dllexport) void* EXP_GetEmptyBasicString() {
    static struct { uint32_t capacity, length; wchar_t text[4]; } empty = {};
    return empty.text;
}

static int g_pass, g_fail;
static void Check(bool ok, const char* what) {
    printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    fflush(stdout);
    (ok ? g_pass : g_fail)++;
}
static unsigned char* B;   // GameCore
static HMODULE L;          // Localization
template <class T> static T Fn(uintptr_t rva) { return reinterpret_cast<T>(B + rva); }
template <class T> static T Loc(const char* n) {
    FARPROC p = GetProcAddress(L, n);
    if (!p) { printf("missing export %s\n", n); exit(2); }
    return reinterpret_cast<T>(p);
}

// ---------------- loader stand-in ----------------
static std::vector<std::string> g_loaderLog;
static uintptr_t g_occupied, g_flip, g_flipBase;                       // address held by "another plugin"; RVA whose byte reads changed
static std::map<uintptr_t, std::vector<unsigned char>> g_copies;
static std::vector<void*> g_hooked;
static void F_Log(const char* fmt, ...) {
    char m[2048]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap);
    g_loaderLog.push_back(m);
}
static bool F_IsImageLoaded(HookImageId) { return true; }
static void* F_Resolve(HookImageId, uintptr_t rva, HookImageSection) {
    if (g_flip && rva == g_flipBase) {   // a private copy with one byte changed
        auto& c = g_copies[rva];
        c.assign(B + rva, B + rva + 0x500);
        c[g_flip - rva] ^= 0x01;
        return c.data();
    }
    return B + rva;
}
static bool F_InstallHook(void* target, void* detour, void** orig) {
    if (g_occupied && target == B + g_occupied) return false;
    if (MH_CreateHook(target, detour, orig) != MH_OK || MH_EnableHook(target) != MH_OK) return false;
    g_hooked.push_back(target);
    return true;
}
static void* F_Query(const char* n) {
#define Q(name, f) if (!strcmp(n, #name)) return (void*)static_cast<decltype(HookAPI::name)>(f);
    Q(Log, F_Log) Q(IsImageLoaded, F_IsImageLoaded) Q(ResolveByRvaEx, F_Resolve) Q(InstallHook, F_InstallHook)
#undef Q
    return nullptr;
}
static HookContext g_ctx{ sizeof(HookContext), CIV6_HOOK_API_VERSION, &F_Query };
static void Unload() {
    OnUnload();
    for (void* t : g_hooked) { MH_DisableHook(t); MH_RemoveHook(t); }
    g_hooked.clear();
}
static int Load(const std::string& ini) {
    g_loaderLog.clear();
    FILE* f = nullptr;
    _wfopen_s(&f, g_iniPathOverride.c_str(), L"wb");
    fwrite(ini.data(), 1, ini.size(), f);
    fclose(f);
    return OnLoad(&g_ctx);
}
static bool LogHas(const char* s) {
    for (auto& l : g_loaderLog) if (l.find(s) != std::string::npos) return true;
    return false;
}

// ---------------- heap balance (ntdll) ----------------
static thread_local bool t_track;
static long long g_live, g_allocs;
static void*(NTAPI* o_Alloc)(void*, ULONG, SIZE_T);
static BOOLEAN(NTAPI* o_Free)(void*, ULONG, void*);
// Outermost calls only: the heap allocates and frees its own bucket segments through the same functions.
static thread_local int t_depth;
static void* NTAPI H_Alloc(void* h, ULONG fl, SIZE_T n) {
    ++t_depth;
    void* p = o_Alloc(h, fl, n);
    if (--t_depth == 0 && t_track && p) { ++g_live; ++g_allocs; }
    return p;
}
static BOOLEAN NTAPI H_Free(void* h, ULONG fl, void* p) {
    if (t_depth == 0 && t_track && p) --g_live;
    ++t_depth;
    const BOOLEAN ok = o_Free(h, fl, p);
    --t_depth;
    return ok;
}

// ---------------- real Localization::String ----------------
struct Str { uint64_t q[16]; };
static_assert(sizeof(Str) == 0x80, "String");
static void(__fastcall* s_ctor)(Str*, const char*);
static void(__fastcall* s_copy)(Str*, const Str*);
static void(__fastcall* s_dtor)(Str*);
static bool(__fastcall* s_argI)(Str*, int);
static bool(__fastcall* s_argD)(Str*, double);
static bool(__fastcall* s_argS)(Str*, const char*);
static bool(__fastcall* s_argStr)(Str*, Str*);     // by value: the callee destroys the copy it is given
static void(__fastcall* s_name)(Str*, unsigned, const char*);
static bool(__fastcall* s_plural)(Str*, unsigned, unsigned);
static const char*(__fastcall* s_utf8)(Str*);
static const char*(__fastcall* s_base)(const Str*, unsigned*);
static unsigned(__fastcall* s_nargs)(const Str*);
static unsigned(__fastcall* s_forms)(const Str*);

struct Tracked { bool hasMin; int minV; bool hasMax; int maxV; int value; bool track; StepVec steps; };
static_assert(sizeof(Tracked) == 0x30, "TrackedValue");
static void(__fastcall* AddStepV)(Tracked*, const Tracked*, unsigned, int, const Str*);   // 0x12fa20
static void(__fastcall* AddStepS)(Tracked*, unsigned, int, const Str*);                    // 0x27a430
static FnRotate RealRotate;
static FnVecCopy RealCopy;
static FnVecTidy RealTidy;
static FnFindUpdateChange RealFind;

// Everything visible about a step list, as text (independent of SameStep). The composed text comes from a copy, because
// toUTF8 may fill the object's cache.
static bool g_compose = true;
static const char* SafeUtf8(Str* s) {
    __try { return s_utf8(s); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
static void Dump(const StepVec& v, std::string& o) {
    char t[160];
    for (const Step* e = v.begin; e != v.end; ++e) {
        const char* p = reinterpret_cast<const char*>(e);
        const Str* s = reinterpret_cast<const Str*>(p + 8);
        const Tracked* tv = reinterpret_cast<const Tracked*>(p + 0x88);
        unsigned n = 0;
        const char* base = s_base(s, &n);
        snprintf(t, sizeof t, "[%d %u vt%llx args%u forms%u v%d t%d min%d:%d max%d:%d ", At<int>(p, 0), At<unsigned>(p, 4),
                 static_cast<unsigned long long>(s->q[0] - reinterpret_cast<uint64_t>(L)), s_nargs(s), s_forms(s), tv->value, tv->track,
                 tv->hasMin, tv->hasMin ? tv->minV : 0, tv->hasMax, tv->hasMax ? tv->maxV : 0);
        o += t;
        o += base ? base : "(null)";
        if (g_compose) {
            Str c;
            s_copy(&c, s);
            const char* u = SafeUtf8(&c);
            o += " => ";
            o += u ? u : "(fault)";
            s_dtor(&c);
        }
        o += " {";
        Dump(tv->steps, o);
        o += "}]";
    }
}
static std::string Text(const StepVec& v) { std::string s; Dump(v, s); return s; }

// Real tooltip texts with arguments of the right kind: s = text, S = another String (nested), i = int, d = double,
// v = double named "Value", a = double named "ActualValue"; f = give the String a second plural form.
static std::vector<Str*> MakePool(std::mt19937& r) {
    static const struct { const char *text, *args; } base[] = {
        { "LOC_CITY_YIELD_FROM_BUILDINGS_TOOLTIP", "sv" }, { "LOC_CITY_YIELD_FROM_HAPPINESS_TOOLTIP", "va" }, { "LOC_CITY_YIELD_FROM_DISTRICTS_TOOLTIP", "Sv" },
        { "LOC_ACTION_PANEL_RESEARCH_TURNS", "Si" }, { "LOC_DIPLOMACY_DECLARED_FRIENDSHIP_TOOLTIP", "sSi" }, { "LOC_GREAT_WORKS_ARTIFACT_TOOLTIP", "sSsdS" },
        { "LOC_CITY_YIELD_FROM_BUILDINGS_SUMMARY_TOOLTIP", "v" }, { "LOC_MODIFIER_OBJECT_BUILDING", "f" }, { "plain text", "" }, { "", "" }, { "LOC_NO_SUCH_TAG", "i" } };
    static const char* const text[] = { "LOC_BUILDING_LIBRARY_NAME", "Rome", "an argument that is longer than sixteen characters" };
    std::vector<Str*> pool;
    for (int i = 0; i < 66; ++i) {
        Str* s = new Str;
        s_ctor(s, base[i % 11].text);
        unsigned n = 0;
        for (const char* a = base[i % 11].args; *a; ++a) {
            if (*a == 's') s_argS(s, text[r() % 3]);
            else if (*a == 'S') { Str t; s_ctor(&t, text[r() % 3]); if (r() % 2 && pool.size() > 11) { s_dtor(&t); s_copy(&t, pool[r() % 3]); } s_argStr(s, &t); }
            else if (*a == 'i') s_argI(s, static_cast<int>(r() % 9));
            else if (*a == 'f') { s_plural(s, 2, r() % 4); continue; }
            else s_argD(s, static_cast<double>(r() % 1000) / 8 - 20);
            if (*a == 'v') s_name(s, n + 1, "Value");
            if (*a == 'a') s_name(s, n + 1, "ActualValue");
            ++n;
        }
        pool.push_back(s);
    }
    return pool;
}
// One random tooltip tree through the game's AddStep functions (which call 0x126780, hooked or not).
static Tracked Build(std::mt19937& r, const std::vector<Str*>& pool, int n, int depth) {
    Tracked t = {};
    t.track = true;
    for (int i = 0; i < n; ++i) {
        const Str* s = pool[r() % pool.size()];
        const int key = static_cast<int>(r() % 12) - 3;
        const unsigned kind = r() % 7;
        if (r() % 4 == 0) { AddStepS(&t, kind, key, s); continue; }
        Tracked v = depth && r() % 3 == 0 ? Build(r, pool, static_cast<int>(r() % 6), depth - 1) : Tracked{};
        v.track = true;
        v.value = static_cast<int>(r() % 100) + 1;
        if (r() % 5 == 0) { v.hasMin = true; v.minV = 3; }
        if (r() % 5 == 0) { v.hasMax = true; v.maxV = 50; }
        AddStepV(&t, &v, kind, key, s);
        RealTidy(&v.steps);
    }
    return t;
}
static double Now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// ---------------- FindUpdateChange on synthetic objects, real code ----------------
struct FakeWorld {
    char game[0x260] = {}, mgr[0x40] = {}, holder[0x160] = {}, city[0xe0] = {}, bld[0xa0] = {};
    std::vector<char> player = std::vector<char>(0x700);
    void* players[4] = {};
    std::vector<int32_t> table = std::vector<int32_t>(512);
    void Link() {
        *reinterpret_cast<void**>(game + 0x240) = mgr;
        *reinterpret_cast<void***>(mgr + 0x20) = players;
        players[2] = player.data();
        *reinterpret_cast<void**>(player.data() + 0x6d0) = holder;
        *reinterpret_cast<int32_t**>(holder + 0x150) = table.data();
        *reinterpret_cast<int*>(city + 0xd8) = 2;
        *reinterpret_cast<int*>(game + 0xc0) = 77;
        *reinterpret_cast<void**>(bld) = city;
        *reinterpret_cast<void**>(B + 0xb8aa68) = game;
    }
    void List(YieldMod* p, size_t n) {
        *reinterpret_cast<YieldMod**>(bld + 0x80) = p;
        *reinterpret_cast<uint32_t*>(bld + 0x90) = static_cast<uint32_t>(n);
    }
};

static void TestRotate(std::mt19937& r, const std::vector<Str*>& pool) {
    int bad = 0, badSame = 0, cases = 0, badRet = 0;
    for (int i = 0; i < 4000; ++i) {
        const int n = i % 40;
        Tracked t = Build(r, pool, n, 2);
        StepVec a = {}, b = {};
        RealCopy(&a, &t.steps);
        RealCopy(&b, &t.steps);
        const ptrdiff_t len = t.steps.end - t.steps.begin, mid = i % 3 && len ? len - 1 : static_cast<ptrdiff_t>(r() % (len + 1));
        Step* ra = RealRotate(a.begin, a.begin + mid, a.end, 0);
        Step* rb = Detour_Rotate(b.begin, b.begin + mid, b.end, 0);
        badRet += (ra - a.begin) != (rb - b.begin);
        bad += Text(a) != Text(b);
        for (ptrdiff_t k = 0; k < len; ++k) badSame += !SameStep(a.begin[k], b.begin[k]);
        ++cases;
        RealTidy(&a);
        RealTidy(&b);
        RealTidy(&t.steps);
    }
    char m[200];
    snprintf(m, sizeof m, "rotate: %d random step lists (any mid, nested steps, arguments): %d text, %d structure, %d return differences", cases, bad, badSame, badRet);
    Check(!bad && !badSame && !badRet, m);
    // SameStep itself notices changes
    Tracked t = Build(r, pool, 30, 2);
    StepVec c = {};
    RealCopy(&c, &t.steps);
    int noticed = 0, differ = 0;
    for (ptrdiff_t i = 1; i < c.end - c.begin; ++i) {
        StepVec x{ t.steps.begin + i, t.steps.begin + i + 1, nullptr }, y{ c.begin + i - 1, c.begin + i, nullptr };
        if (Text(x) != Text(y)) { ++differ; noticed += !SameStep(*x.begin, *y.begin); }
    }
    Check(differ > 5 && noticed == differ, "SameStep (verify mode) reports every pair of different steps");
    RealTidy(&c);
    RealTidy(&t.steps);
}

static void TestAddStep(const std::vector<Str*>& pool) {
    const int N = 1500;
    std::vector<Tracked> a, b;
    std::mt19937 r1(99), r2(99);
    for (int i = 0; i < N; ++i) a.push_back(Build(r1, pool, i % 45, 2));
    Check(Load("FastFindUpdateChange=0\n") == 1 && LogHas("FastStepInsert=on, FastFindUpdateChange=off, MergeYieldEvents=on"), "plugin loads on the real DLL: FastStepInsert=on");
    for (int i = 0; i < N; ++i) b.push_back(Build(r2, pool, i % 45, 2));
    Unload();
    int bad = 0, unsorted = 0;
    for (int i = 0; i < N; ++i) {
        bad += Text(a[i].steps) != Text(b[i].steps) || a[i].value != b[i].value;
        for (const Step* e = b[i].steps.begin; e != b[i].steps.end && e + 1 != b[i].steps.end; ++e) unsorted += At<int>(e, 0) > At<int>(e + 1, 0);
        RealTidy(&a[i].steps);
        RealTidy(&b[i].steps);
    }
    char m[160];
    snprintf(m, sizeof m, "AddStep (both functions) with and without the hook: %d tooltip trees, %d differ, %d out of order", N, bad, unsorted);
    Check(!bad && !unsorted, m);
    std::mt19937 r3(5);
    Load("FastFindUpdateChange=0\nVerifyStepInsert=20000\n");
    for (int i = 0; i < 600; ++i) { Tracked t = Build(r3, pool, i % 45, 1); RealTidy(&t.steps); }
    const long long v = g_stats.Total(yld::kStepVerified), mm = g_stats.Total(yld::kStepMismatch);
    Unload();
    snprintf(m, sizeof m, "VerifyStepInsert through the hook: %lld calls compared, %lld mismatches", v, mm);
    Check(v > 3000 && mm == 0, m);
}

static void TestLeaks(const std::vector<Str*>& pool) {
    // warm up lazily created things, then count
    for (int pass = -1; pass < 2; ++pass) {   // -1 = the original alone, as a control
        g_live = g_allocs = 0;
        std::mt19937 r(7);
        Load(pass == 1 ? "VerifyStepInsert=500\n" : pass ? "FastStepInsert=0\n" : "");
        { Tracked t = Build(r, pool, 40, 2); RealTidy(&t.steps); }
        t_track = true;
        long long mid = 0;
        for (int i = 0; i < 300; ++i) {
            Tracked t = Build(r, pool, i % 45, 2);
            if (t.steps.begin != t.steps.end) mid = g_live > mid ? g_live : mid;
            RealTidy(&t.steps);
        }
        t_track = false;
        const long long live = g_live, allocs = g_allocs;
        Unload();
        char m[200];
        snprintf(m, sizeof m, "leaks/double frees%s: %lld heap allocations, peak %lld live, %lld live at the end", pass == 1 ? " (verify mode)" : pass ? " (control: original code)" : "", allocs, mid, live);
        Check(allocs > 1000 && mid > 50 && live == 0, m);
    }
}

static void TestFind(std::mt19937& r) {
    FakeWorld w;
    w.Link();
    g_editPlayer = Fn<FnEditPlayer>(0x44f00);
    long long bad = 0, cases = 0, none = 0, generic = 0, exact = 0, neg = 0;
    for (int i = 0; i < 20000; ++i) {
        const int nb = 1 + static_cast<int>(r() % 40);
        for (int k = 0; k < 512; ++k) w.table[k] = r() % 3 ? k : static_cast<int>(r() % nb) - (r() % 9 == 0);
        std::vector<YieldMod> v(r() % 60);
        for (YieldMod& e : v) e = { static_cast<int>(r() % (nb + 2)) - 2, static_cast<int>(r() % 6), static_cast<int>(r() % 9) };
        w.List(v.data(), v.size());
        for (int k = 0; k < 20; ++k) {
            const int b = static_cast<int>(r() % (nb + 4)) - 3, y = static_cast<int>(r() % 7);
            YieldMod* o = static_cast<YieldMod*>(RealFind(w.bld, b, y));
            bad += o != Detour_FindUpdateChange(w.bld, b, y);
            ++cases;
            if (o == v.data() + v.size()) ++none;
            else if (o->building == b) ++exact;
            else { ++generic; if (o->building < 0) ++neg; for (YieldMod* e = o; e != v.data() + v.size(); ++e) if (e->building == b && e->yield == y) { ++exact; break; } }
        }
    }
    char m[240];
    snprintf(m, sizeof m, "find: %lld random queries, %lld differ from the original (%lld not found, %lld exact, %lld through the generic map, %lld negative building via -1)", cases, bad, none, exact, generic, neg);
    Check(!bad && none > 1000 && exact > 1000 && generic > 1000 && neg > 100, m);
    YieldMod order[] = { { 5, 1, 1 }, { 7, 1, 2 }, { 7, 1, 3 } };   // generic hit (5 -> 7) before the exact hits
    w.table[5] = 7;
    w.List(order, 3);
    Check(RealFind(w.bld, 7, 1) == order && Detour_FindUpdateChange(w.bld, 7, 1) == order, "find: a generic hit before the exact hit wins, as in the original");
    w.List(order, 0);
    Check(RealFind(w.bld, 7, 1) == order && Detour_FindUpdateChange(w.bld, 7, 1) == order, "find: empty list returns begin (= end)");
    Check(Load("FastStepInsert=0\nVerifyFindUpdateChange=1000\nLogCounts=1\n") == 1, "find: plugin loads on the real DLL");
    w.List(order, 3);
    for (int i = 0; i < 1500; ++i) Fn<FnFindUpdateChange>(0x10aa90)(w.bld, i % 9, 1);
    const long long c = g_stats.Total(yld::kFucCalls), v = g_stats.Total(yld::kFucVerified), mm = g_stats.Total(yld::kFucMismatch);
    Unload();
    Check(c == 1500 && v == 1000 && mm == 0, "find: hooked entry counted, first 1000 verified, 0 mismatches");
    std::string log;
    yld::ReadTextFile(g_logPathOverride, &log);
    Check(log.find("turn=77 ") != std::string::npos && log.find("fuc_calls=1500") != std::string::npos, "log: per-turn row with the turn number and the count");
    *reinterpret_cast<void**>(B + 0xb8aa68) = nullptr;
}

static void TestGuards() {
    using namespace yld;
    int bad = 0, n = 0;
    auto flip = [&](uintptr_t base, uintptr_t at, const char* id) {
        g_flipBase = base;
        g_flip = at;
        Load("");
        const bool turnOnly = !strncmp(id, "EndTurn", 7);
        const bool find = !strncmp(id, "Fuc", 3) || !strncmp(id, "Find", 4) || strstr(id, "Player");
        const bool verifyOnly = !strncmp(id, "Vec", 3);
        bool merge = !strncmp(id, "SendYield", 9);
        for (const char* m : { "CacheDispatch", "CityHandler", "FaithHandler", "TreasuryHandler", "CultureHandler", "TechsHandler", "CivicsExecute", "SetGovernment" }) merge = merge || !strcmp(id, m);
        auto in = [&](std::initializer_list<const char*> l) { for (const char* m : l) if (!strcmp(id, m)) return true; return false; };
        const bool res = in({ "ResourceYield", "ResourceYieldBody", "CountBody", "EditPlayer", "EditMap", "PlotsFromRadius", "PlotFromIndex", "CityPlots", "WorkingCity", "VisibleResource", "ResourceDefs" });
        const bool ame = in({ "Amenities", "AmenitiesBody", "EditPlayer", "EditMap", "BuildingDefs", "BuildingXP2Defs", "DefFind", "HasBuilding", "BuildingPillaged", "BuildingLocation", "FullyPowered",
                              "DistrictById", "PlotDistance", "DistrictDefs", "HasDistrict", "DistrictsPillaged", "CityDistrict", "CurrentProject", "ProjectDefs" });
        const bool ok = g_stepHooked == (find || turnOnly || verifyOnly || merge || res || ame) && g_fucHooked == !find && g_mergeOn == !merge && g_resHooked == !res && g_ameHooked == !ame;
        if (!ok) { ++bad; printf("      guard %s: step=%d find=%d merge=%d res=%d ame=%d\n", id, g_stepHooked, g_fucHooked, g_mergeOn, g_resHooked, g_ameHooked); }
        ++n;
        Unload();
        g_flip = 0;
    };
    for (const Prologue& p : kPrologues) { flip(p.rva, p.rva, p.id); flip(p.rva, p.rva + p.len - 1, p.id); }
    for (const Site& s : kSites) { flip(s.rva, s.rva, s.id); flip(s.rva, s.rva + s.len - 1, s.id); }
    char m[120];
    snprintf(m, sizeof m, "fail closed: %d single-byte changes, each switches off exactly its own feature (%d wrong)", n, bad);
    Check(!bad, m);
    g_flipBase = g_flip = kPrologues[kP_VecTidy].rva;
    Load("VerifyStepInsert=1\n");
    Check(!g_stepHooked && g_fucHooked, "fail closed: verify mode also needs VecCopy/VecTidy");
    Unload();
    g_flip = 0;
    g_occupied = 0x10aa90;
    Load("");
    Check(g_stepHooked && !g_fucHooked && LogHas("FastFindUpdateChange=yielded"), "0x10aa90 held by another plugin: FastFindUpdateChange yields, FastStepInsert works");
    Unload();
    g_occupied = 0x126780;
    Load("");
    Check(!g_stepHooked && g_fucHooked && LogHas("FastStepInsert=yielded"), "0x126780 held by another plugin: FastStepInsert yields, FastFindUpdateChange works");
    Unload();
    g_occupied = 0x14c5f0;
    Load("");
    Check(g_ameHooked && g_fucHooked && !g_resHooked && LogHas("FastResourceYields=yielded"), "0x14c5f0 held by another plugin: FastResourceYields yields, the others work");
    Unload();
    g_occupied = 0x1239a0;
    Load("");
    Check(g_resHooked && g_fucHooked && !g_ameHooked && LogHas("FastEntertainmentAmenities=yielded"), "0x1239a0 held by another plugin: FastEntertainmentAmenities yields, the others work");
    Unload();
    int half = 0;
    for (const uintptr_t at : { 0x5fb8c0, 0x7c670, 0x72770, 0xc0da0, 0xc6e90, 0xb42e0, 0xc4b40, 0x34840, 0x2850c0 }) {
        g_occupied = at;
        Load("");
        half += g_mergeOn || !g_stepHooked || !g_fucHooked || !LogHas("MergeYieldEvents=yielded");
        Unload();
    }
    Check(!half, "each of the nine MergeYieldEvents addresses held by another plugin: that feature stays off, the others work");
    g_occupied = 0;
    Check(Load("FastStepInsert=0\nFastFindUpdateChange=off\nMergeYieldEvents=0\nFastResourceYields=0\nFastEntertainmentAmenities=0\n") == 1 && g_hooked.empty(), "all options off: nothing hooked");
    Unload();
    Config c = ParseConfig("\xEF\xBB\xBF[x]\r\nFastStepInsert = no ; c\r\nVerifyStepInsert=12\r\nLogCounts=yes\r\nFoo=1\r\nVerifyFindUpdateChange=-3\r\n");
    Check(!c.fastStepInsert && c.verifyStepInsert == 12 && c.logCounts && c.fastFindUpdateChange && !c.verifyFindUpdateChange && c.warnings.size() == 2, "ini parsing: values, comments, defaults, warnings");
    c = ParseConfig("FastResourceYields=0\nVerifyResourceYields=7\nFastEntertainmentAmenities=off\nVerifyEntertainmentAmenities=9\n");
    Check(!c.fastResourceYields && c.verifyResourceYields == 7 && !c.fastEntertainmentAmenities && c.verifyEntertainmentAmenities == 9 && c.warnings.empty(), "ini parsing: the two new features");
    std::string shipped;
    ReadTextFile(L"..\\..\\Civ6PerformancePlugins\\Binaries\\Win64\\Plugins\\GameCore\\Civ6Perf_Yields.ini", &shipped);
    c = ParseConfig(shipped);
    Check(!shipped.empty() && c.warnings.empty() && c.fastStepInsert && c.fastFindUpdateChange && c.mergeYieldEvents && !c.logMerge && !c.verifyStepInsert && !c.verifyFindUpdateChange && !c.logCounts, "shipped ini parses to the defaults");
}

// One city's list as seen in a turn-300 save (building/yield, in list order).
static const short kRealList[][2] = { {282,3}, {282,1}, {303,3}, {4,3}, {1,3}, {268,2}, {310,2}, {1,2}, {14,4}, {321,4}, {1,4}, {0,4}, {344,5}, {1,5}, {5,5}, {298,1}, {299,1}, {1,1}, {316,2}, {9,2}, {93,3}, {93,1}, {2,1}, {339,1}, {11,1}, {20,2}, {318,2}, {317,2}, {236,1}, {12,5}, {345,5}, {348,5}, {349,5}, {236,5}, {348,2}, {349,2}, {236,2}, {100,4}, {141,4}, {76,4}, {246,4}, {88,4}, {328,4}, {324,4}, {331,4}, {346,4}, {337,4}, {264,4}, {39,4}, {73,4}, {34,4}, {68,4}, {7,4}, {6,4}, {22,4}, {262,4}, {263,4}, {349,1}, {270,4}, {348,1}, {1,0}, {3,4}, {125,4}, {226,3}, {226,2}, {49,4}, {236,4}, {322,4}, {349,4}, {348,4}, {323,4}, {226,1}, {300,1}, {18,1}, {236,3}, {349,3}, {348,3}, {304,3}, {16,3}, {226,5}, {226,4}, {262,3}, {274,5}, {346,5}, {311,2}, {10,2}, {15,4}, {359,4}, {19,1}, {340,1}, {341,1}, {292,0}, {293,0}, {348,0}, {349,0}, {294,0}, {269,0}, {271,0}, {295,0}, {236,0}, {301,1}, {350,1}, {351,1}, {276,1}, {25,1}, {237,1}, {15,2}, {22,2}, {261,4}, {261,2}, {6,2}, {237,4}, {326,4}, {351,4}, {350,4}, {325,4}, {24,4}, {23,4}, {237,2}, {351,2}, {350,2}, {320,2}, {319,2}, {32,2}, {21,2}, {312,2}, {313,2}, {306,3}, {307,3}, {308,3}, {305,3}, {237,3}, {351,3}, {350,3}, {273,3}, {281,3}, {279,3}, {309,3}, {36,3}, {39,5}, {237,5}, {47,5}, {40,5}, {283,5}, {351,5}, {350,5}, {284,5}, {285,5}, {286,5}, {287,5}, {288,5}, {289,5}, {290,5}, {291,5}, {41,5}, {42,5}, {43,5}, {46,5}, {44,5}, {45,5}, {342,1}, {343,1}, {28,1}, {19,3}, {2,3}, {342,3}, {340,3}, {341,3}, {343,3}, {339,3}, {28,3}, {11,3}, {281,2}, {282,2}, {279,2}, {314,2}, {315,2}, {27,2}, {281,5}, {282,5}, {279,5}, {347,5}, {123,2}, {353,4}, {353,3} };
static void Bench(std::mt19937& r, const std::vector<Str*>& pool) {
    printf("\nspeed (one core, real code; ns per call)\n");
    for (int n : { 5, 10, 20, 40 }) {
        Tracked t = {};
        t.track = true;
        for (int i = 0; i < n; ++i) { Tracked v = {}; v.track = true; v.value = 1; AddStepV(&t, &v, 0, i, pool[r() % pool.size()]); }
        double d[2];
        for (int k = 0; k < 2; ++k) {
            const FnRotate f = k ? &Detour_Rotate : RealRotate;
            const int reps = k ? 2000000 : 20000;
            const double t0 = Now();
            for (int i = 0; i < reps; ++i) f(t.steps.begin, t.steps.end - 1, t.steps.end, 0);
            d[k] = (Now() - t0) / reps * 1e9;
        }
        printf("  rotate, %2d steps moved: original %9.1f  new %6.1f  x%.0f\n", n, d[0], d[1], d[0] / d[1]);
        RealTidy(&t.steps);
    }
    for (int n : { 10, 20, 40 }) {   // the whole insertion, as the game does it
        double d[2];
        for (int k = 0; k < 2; ++k) {
            if (k) Load("");
            const int reps = 3000;
            std::mt19937 q(3);
            const double t0 = Now();
            for (int i = 0; i < reps; ++i) {
                Tracked t = {};
                t.track = true;
                for (int j = 0; j < n; ++j) AddStepS(&t, 0, static_cast<int>(q() % 20), pool[q() % pool.size()]);
                RealTidy(&t.steps);
            }
            d[k] = (Now() - t0) / reps / n * 1e9;
            if (k) Unload();
        }
        printf("  AddStep, list of %2d built in random order: original %7.0f  new %6.0f  x%.1f\n", n, d[0], d[1], d[0] / d[1]);
    }
    FakeWorld w;
    w.Link();
    g_editPlayer = Fn<FnEditPlayer>(0x44f00);
    for (int k = 0; k < 512; ++k) w.table[k] = k;
    for (int n : { 10, 50, 200, 900, 0 }) {
        std::vector<YieldMod> v(n);
        for (YieldMod& e : v) e = { static_cast<int>(r() % 300), static_cast<int>(r() % 6), 1 };
        if (!n) for (auto& e : kRealList) v.push_back({ e[0], e[1], 1 });
        const bool real = !n;
        n = static_cast<int>(v.size());
        w.List(v.data(), v.size());
        g_ppCurrentGame = reinterpret_cast<void* const volatile*>(B + 0xb8aa68);
        const FnFindUpdateChange f[3] = { RealFind, &Detour_FindUpdateChange, &Detour_FindUpdateChangeCounted };
        double d[3];
        volatile uintptr_t sink = 0;
        for (int k = 0; k < 3; ++k) {
            const int reps = 40000000 / (n + 20);
            const double t0 = Now();
            for (int i = 0; i < reps; ++i) sink = sink + reinterpret_cast<uintptr_t>(f[k](w.bld, i % 350, i % 6));
            d[k] = (Now() - t0) / reps * 1e9;
        }
        printf("  find, %3d entries%s: original %7.1f  new %6.1f  x%.1f   (with LogCounts %6.1f)\n", n, real ? " (real list)" : "", d[0], d[1], d[0] / d[1], d[2]);
    }
    *reinterpret_cast<void**>(B + 0xb8aa68) = nullptr;
}

static LONG WINAPI OnCrash(EXCEPTION_POINTERS* e) {
    printf("CRASH %08lx, call stack:\n", e->ExceptionRecord->ExceptionCode);
    CONTEXT c = *e->ContextRecord;
    for (int i = 0; i < 12 && c.Rip; ++i) {
        const uintptr_t ip = c.Rip;
        const bool gc = ip - reinterpret_cast<uintptr_t>(B) < 0x2000000, lo = ip - reinterpret_cast<uintptr_t>(L) < 0x400000;
        printf("  %s+0x%llx\n", gc ? "GameCore" : lo ? "Localization" : "other", static_cast<unsigned long long>(ip - (gc ? reinterpret_cast<uintptr_t>(B) : lo ? reinterpret_cast<uintptr_t>(L) : reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)))));
        DWORD64 base = 0, frame = 0;
        void* data = nullptr;
        PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(ip, &base, nullptr);
        if (f) RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, ip, f, &c, &data, &frame, nullptr);
        else { c.Rip = *reinterpret_cast<uintptr_t*>(c.Rsp); c.Rsp += 8; }
    }
    TerminateProcess(GetCurrentProcess(), 3);
    return EXCEPTION_EXECUTE_HANDLER;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) { printf("usage: test_yields GAME_ROOT DebugLocalization.sqlite(scratch copy)\n"); return 2; }
    const std::wstring root = argv[1];
    SetConsoleOutputCP(CP_UTF8);
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetUnhandledExceptionFilter(&OnCrash);
    L = LoadLibraryExW((root + L"\\Base\\Binaries\\Win64Steam\\Localization_FinalRelease.dll").c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    LoadLibraryExW((root + L"\\Base\\Binaries\\Win64Steam\\DatabaseDLL_FinalRelease.dll").c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    AddDllDirectory((root + L"\\Base\\Binaries\\Win64Steam").c_str());
    B = reinterpret_cast<unsigned char*>(LoadLibraryExW((root + L"\\DLC\\Expansion2\\Binaries\\Win64\\GameCore_XP2_FinalRelease.dll").c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32 | LOAD_LIBRARY_SEARCH_USER_DIRS));
    if (!L || !B) { printf("cannot load the game DLLs (Localization %p, GameCore %p, error %lu)\n", static_cast<void*>(L), static_cast<void*>(B), GetLastError()); return 2; }
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    g_iniPathOverride = std::wstring(tmp) + L"civ6perf_yields_test.ini";
    g_logPathOverride = std::wstring(tmp) + L"civ6perf_yields_test.log";
    DeleteFileW(g_logPathOverride.c_str());
#define S "String@Localization@@"
    s_ctor = Loc<decltype(s_ctor)>("??0" S "QEAA@PEBD@Z");
    s_copy = Loc<decltype(s_copy)>("??0" S "QEAA@AEBV01@@Z");
    s_dtor = Loc<decltype(s_dtor)>("??1" S "UEAA@XZ");
    s_argI = Loc<decltype(s_argI)>("?PushArgument@" S "QEAA_NH@Z");
    s_argD = Loc<decltype(s_argD)>("?PushArgument@" S "QEAA_NN@Z");
    s_argS = Loc<decltype(s_argS)>("?PushArgument@" S "QEAA_NPEBD@Z");
    s_argStr = Loc<decltype(s_argStr)>("?PushArgument@" S "QEAA_NV12@@Z");
    s_name = Loc<decltype(s_name)>("?NameArgument@" S "QEAAXIPEBD@Z");
    s_plural = Loc<decltype(s_plural)>("?SetPlurality@" S "QEAA_NII@Z");
    s_utf8 = Loc<decltype(s_utf8)>("?toUTF8@" S "QEAAPEBDXZ");
    s_base = Loc<decltype(s_base)>("?GetBaseString@" S "QEBAPEBDAEAI@Z");
    s_nargs = Loc<decltype(s_nargs)>("?GetArgumentCount@" S "QEBAIXZ");
    s_forms = Loc<decltype(s_forms)>("?GetNumForms@" S "QEBAIXZ");
    AddStepV = Fn<decltype(AddStepV)>(0x12fa20);
    AddStepS = Fn<decltype(AddStepS)>(0x27a430);
    RealRotate = Fn<FnRotate>(0x126780);
    RealCopy = Fn<FnVecCopy>(0x748b0);
    RealTidy = Fn<FnVecTidy>(0x73980);
    RealFind = Fn<FnFindUpdateChange>(0x10aa90);
    // Start the real localization on a scratch copy of a text database, as the game does at start-up.
    HMODULE dbm = GetModuleHandleW(L"DatabaseDLL_FinalRelease.dll");
    auto dbInit = reinterpret_cast<bool (*)()>(GetProcAddress(dbm, "?Initialize@Database@@YA_NXZ"));
    auto dbOpen = reinterpret_cast<void* (*)(const char*, int, void*)>(GetProcAddress(dbm, "?CreateConnection@Database@@YAPEAVIDatabaseConnection1@1@PEBDHPEAVIDatabaseLogger@1@@Z"));
    char dbPath[MAX_PATH];
    WideCharToMultiByte(CP_UTF8, 0, argv[2], -1, dbPath, MAX_PATH, nullptr, nullptr);
    void* con = dbInit() ? dbOpen(dbPath, 0x41, nullptr) : nullptr;
    auto init = Loc<bool (*)(const wchar_t*, void*, const char*, bool, void*)>("?Initialize@Localization@@YA_NPEB_SPEAVIDatabaseConnection1@Database@@PEBD_NPEAVILocalizationLogger@1@@Z");
    if (!con || !init((root + L"\\Base\\Assets\\Text\\icudt56l.dat").c_str(), con, "zh_Hans_CN", false, nullptr)) { printf("Localization did not start\n"); return 2; }
    MH_Initialize();
    std::mt19937 r(20261225);
    std::vector<Str*> pool = MakePool(r);
    int composed = 0, withForms = 0, withArgs = 0;
    for (Str* s : pool) {
        Str c;
        s_copy(&c, s);
        const char* u = SafeUtf8(&c);
        if (u && *u) ++composed;
        withForms += s_forms(s) > 0;
        withArgs += s_nargs(s) > 0;
        s_dtor(&c);
    }
    printf("pool: %zu real Localization::String objects, %d with arguments, %d with plural forms, %d compose to text\n", pool.size(), withArgs, withForms, composed);
    for (int i = 11; i < 19; ++i) {
        Str c;
        s_copy(&c, pool[i]);
        const char* u = SafeUtf8(&c);
        printf("      \"%s\"\n", u ? u : "(fault)");
        s_dtor(&c);
    }

    TestRotate(r, pool);
    TestAddStep(pool);
    TestFind(r);
    TestGuards();
    void *ta = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlAllocateHeap")), *tf = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlFreeHeap"));
    MH_CreateHook(ta, reinterpret_cast<void*>(&H_Alloc), reinterpret_cast<void**>(&o_Alloc));
    MH_CreateHook(tf, reinterpret_cast<void*>(&H_Free), reinterpret_cast<void**>(&o_Free));
    MH_EnableHook(ta);
    MH_EnableHook(tf);
    TestLeaks(pool);
    MH_DisableHook(ta);
    MH_DisableHook(tf);
    for (Str* s : pool) if (!SafeUtf8(s)) { printf("pool string damaged\n"); ++g_fail; }
    Bench(r, pool);
    printf("\n%d passed, %d failed\n", g_pass, g_fail);
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), g_fail ? 1 : 0);   // no static destructors of a GameCore that was never started
}
