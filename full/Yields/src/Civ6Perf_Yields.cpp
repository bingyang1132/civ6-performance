// Civ6Perf_Yields - 文明6性能优化-产出计算 / Civ6 Performance - Yield Calculation.
// Civ6DllLoader 1.5.5 GameCore plugin. Independent implementation written against the game's own machine code; no code
// from any other mod. The features change no result; only the time differs.
//
// 1. FastStepInsert (default on). Hook std::_Rotate_unchecked1<tuple<TrackedValue, Localization::String, unsigned, int>*>
//    (0x126780). TrackedValue::AddStep (0x12fa20, 0x27a430; the only callers) appends a yield-tooltip step and rotates it
//    into its sorted place. The original swaps the 0xb8-byte elements pairwise, and every String swap is three deep copies
//    (String has no move assignment). Here the same permutation is done by moving the bytes.
//    Why that is allowed: every member of the element is position independent. String = {vptr, SharedString (shared_ptr +
//    3 ints) x2, vector, vector, qword}; its own move constructor, which std::vector uses on this very type when it grows,
//    copies those members bit for bit and registers nothing. TrackedValue = {optional<int> x2, int, bool, vector}.
//    Both functions are compared byte for byte at load (YLD_LOCS, SwapTvBody, SwapTupleBody).
// 2. FastFindUpdateChange (default on). Hook City::Buildings::FindUpdateChange (0x10aa90) with the same first-match
//    search, but the player's building map is fetched once instead of once per element.
//
// 3. MergeYieldEvents (default on). Attaching or detaching a policy card applies each of its modifiers to each city, and
//    every single application sends the event "a yield of this city changed" (0xef1e2348). Its handlers copy the whole city
//    and four parts of the player into the UI's cache, which recomputes all yields: about 1500 copies for one government
//    switch, 97% of its time, although 21 cities changed. The simulation itself never reads that cache.
//    While CivicsCommand::Execute (0x34840) or SetCurrentGovernment (0x2850c0) runs, equal events (same city, same yield)
//    are held back and sent once - before any other event leaves the game core, and at the end of the function. So whoever
//    reacts to a policy or government event still sees an up-to-date cache. Inside one such batch nothing changes any more,
//    therefore a city or player already copied is not copied again. Firaxis does the same for the player parts with
//    BeginBlock/EndBlock (0xd559f80d) around a policy confirmation, but not for cities and not for the government switch.
//
// 4. FastResourceYields and 5. FastEntertainmentAmenities (default on), see the functions below: two sums that the AI's city
//    analysis asks for hundreds of thousands of times per turn. Same integers as the original, no memory written, nothing kept.
//
// Every address is checked before anything is hooked. Anything unexpected -> that feature is not installed and the reason
// is logged (fail closed). If another plugin already holds an address, the feature yields to it.
#ifndef CIV6_PLUGIN_GAMECORE
#define CIV6_PLUGIN_GAMECORE
#endif
#include "HookAPI.h"
#include "YieldsTargets.h"
#include "YieldsCore.h"
#include <algorithm>
#include <initializer_list>
#include <type_traits>

static const char* const kPlugin = "Civ6Perf_Yields";
static const char* const kVersion = "0.2.0";

// ---- game types ----
struct Step { uint64_t q[yld::kStepSize / 8]; };                       // the element as bytes
static_assert(sizeof(Step) == 0xb8 && std::is_trivially_copyable_v<Step>, "layout");
struct StepVec { Step* begin; Step* end; Step* cap; };                 // std::vector (release, no proxy)
struct YieldMod { int32_t building; int32_t yield; int32_t value; };   // 12-byte BuildingYieldModifier
static_assert(sizeof(YieldMod) == 12, "layout");
typedef Step*(__fastcall* FnRotate)(Step* first, Step* mid, Step* last, int tag);
typedef void*(__fastcall* FnVecCopy)(StepVec* self, const StepVec* other);
typedef void(__fastcall* FnVecTidy)(StepVec* self);
typedef void*(__fastcall* FnFindUpdateChange)(void* buildings, int building, int yield);
typedef void*(__fastcall* FnEditPlayer)(int player);

// ---- state (reset in OnLoad; a GameCore plugin is reloaded with every GameCore load) ----
static HookAPI* g_api = nullptr;
static yld::Config g_cfg;
static yld::LogFile g_log;
static yld::TurnStats g_stats;
static FnRotate g_origRotate = nullptr;
static FnVecCopy g_vecCopy = nullptr;          // 0x748b0, verify mode only
static FnVecTidy g_vecTidy = nullptr;          // 0x73980, verify mode only
static FnFindUpdateChange g_origFuc = nullptr;
static FnEditPlayer g_editPlayer = nullptr;    // 0x44f00
static void* const volatile* g_ppCurrentGame = nullptr;
static bool g_stepHooked = false, g_fucHooked = false;
static volatile LONG64 g_stepVerifyLeft = 0, g_fucVerifyLeft = 0;
static volatile LONG g_mismatchLogged = 0;
static const LONG kMaxMismatchLines = 20;
// Offline tests only: redirect the ini and the plugin log (empty in the game).
static std::wstring g_iniPathOverride;
static std::wstring g_logPathOverride;

static void Say(const char* fmt, ...) {
    char msg[1800];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    if (g_api && g_api->Log) g_api->Log("%s", msg);
    g_log.Line("%s", msg);
}
static void WriteTurnRow(int turn, const long long (&v)[yld::kCtrCount]) {
    using namespace yld;
    g_log.Line("turn=%d step_calls=%lld step_moved=%lld step_verified=%lld step_mismatch=%lld fuc_calls=%lld fuc_verified=%lld"
               " fuc_mismatch=%lld res_calls=%lld res_verified=%lld res_mismatch=%lld ame_calls=%lld ame_verified=%lld ame_mismatch=%lld", turn, v[kStepCalls], v[kStepMoved], v[kStepVerified], v[kStepMismatch], v[kFucCalls],
               v[kFucVerified], v[kFucMismatch], v[kResCalls], v[kResVerified], v[kResMismatch], v[kAmeCalls], v[kAmeVerified], v[kAmeMismatch]);
}
static int CurrentTurn() {
    if (!g_ppCurrentGame) return -1;
    const char* game = static_cast<const char*>(*g_ppCurrentGame);
    return game ? *reinterpret_cast<const volatile int*>(game + yld::kOffGameTurn) : -1;
}

// ---- FastStepInsert ----
// [first, mid) and [mid, last) change places, order inside each kept - the definition of rotate. AddStep always passes
// mid = last - 1. The original leaves the ranges alone when either is empty, and so does this.
static inline Step* RotateFast(Step* first, Step* mid, Step* last) {
    if (first != mid && mid != last) {
        if (last - mid == 1) {
            const Step t = *mid;
            memmove(first + 1, first, reinterpret_cast<char*>(mid) - reinterpret_cast<char*>(first));
            *first = t;
        } else {
            std::rotate(first, mid, last);   // trivially copyable elements: byte moves only
        }
    }
    return first + (last - mid);
}
static Step* __fastcall Detour_Rotate(Step* first, Step* mid, Step* last, int) { return RotateFast(first, mid, last); }

// Verify mode: structural equality of two steps. The deep copy shares every reference-counted text block with its source,
// so equal pointers there mean equal text. An empty optional's payload is meaningless and not compared.
template <class T> static T At(const void* p, size_t off) {
    T v;
    memcpy(&v, static_cast<const char*>(p) + off, sizeof v);
    return v;
}
static bool SameArg(const char* a, const char* b) {   // 0x40-byte ParameterArgument: value, shared_ptr, std::string, 2 ints
    if (memcmp(a, b, 0x18) != 0 || memcmp(a + 0x38, b + 0x38, 8) != 0) return false;
    const size_t n = At<size_t>(a, 0x28);
    if (n != At<size_t>(b, 0x28)) return false;
    const char* pa = At<size_t>(a, 0x30) >= 16 ? At<const char*>(a, 0x18) : a + 0x18;
    const char* pb = At<size_t>(b, 0x30) >= 16 ? At<const char*>(b, 0x18) : b + 0x18;
    return memcmp(pa, pb, n) == 0;
}
static bool SameStep(const Step& x, const Step& y) {
    const char *a = reinterpret_cast<const char*>(&x), *b = reinterpret_cast<const char*>(&y);
    if (memcmp(a, b, 8 + 8 + 0x1c) != 0 || memcmp(a + 0x30, b + 0x30, 0x1c) != 0 || At<uint64_t>(a, 0x80) != At<uint64_t>(b, 0x80)) return false;
    const char *p = At<const char*>(a, 0x50), *pe = At<const char*>(a, 0x58), *q = At<const char*>(b, 0x50);
    if (pe - p != At<const char*>(b, 0x58) - q) return false;
    for (; p != pe; p += 0x40, q += 0x40) if (!SameArg(p, q)) return false;
    if (At<const char*>(a, 0x70) - At<const char*>(a, 0x68) != At<const char*>(b, 0x70) - At<const char*>(b, 0x68)) return false;
    for (size_t o : { size_t(0x88), size_t(0x90) })
        if (At<bool>(a, o) != At<bool>(b, o) || (At<bool>(a, o) && At<int>(a, o + 4) != At<int>(b, o + 4))) return false;
    if (At<int>(a, 0x98) != At<int>(b, 0x98) || At<bool>(a, 0x9c) != At<bool>(b, 0x9c)) return false;
    const StepVec u = At<StepVec>(a, 0xa0), v = At<StepVec>(b, 0xa0);
    if (u.end - u.begin != v.end - v.begin) return false;
    for (ptrdiff_t i = 0; i < u.end - u.begin; ++i) if (!SameStep(u.begin[i], v.begin[i])) return false;
    return true;
}
static Step* __fastcall Detour_RotateCounted(Step* first, Step* mid, Step* last, int tag) {
    using namespace yld;
    g_stats.Touch(CurrentTurn());
    g_stats.Count(kStepCalls, 1);
    g_stats.Count(kStepMoved, last - first);
    if (g_stepVerifyLeft <= 0 || InterlockedDecrement64(&g_stepVerifyLeft) < 0) return RotateFast(first, mid, last);
    // The original runs on a deep copy made (and destroyed) by the game's own vector functions.
    const StepVec src = { first, last, last };
    StepVec copy = {};
    g_vecCopy(&copy, &src);
    Step* const o = g_origRotate(copy.begin, copy.begin + (mid - first), copy.end, tag);
    Step* const r = RotateFast(first, mid, last);
    bool same = o - copy.begin == r - first;
    for (ptrdiff_t i = 0; same && i < last - first; ++i) same = SameStep(first[i], copy.begin[i]);
    if (copy.begin) g_vecTidy(&copy);
    g_stats.Count(kStepVerified, 1);
    if (!same) {
        g_stats.Count(kStepMismatch, 1);
        if (InterlockedIncrement(&g_mismatchLogged) <= kMaxMismatchLines)
            g_log.Line("VerifyStepInsert MISMATCH: %lld elements, mid=%lld", static_cast<long long>(last - first), static_cast<long long>(mid - first));
    }
    return r;
}

// ---- FastFindUpdateChange ----
// The original (0x10aa90..0x10ab3e) returns the first element e of [this+0x80][0..[this+0x90]) with
//     (e.building == building || g(e.building) == building) && e.yield == yield,
// g(b) = b >= 0 ? [[EditPlayer([[this]+0xd8])+0x6d0]+0x150][b] : -1, and the end pointer if there is none. It evaluates g
// (one EditPlayer call) for every element that is not an exact match. Here: same elements, same order, same predicate, the
// player's table fetched once. In a late game nearly every call finds nothing in a list of 32 to 255 elements, so building
// and yield are tested together: every branch in the loop then almost always goes the same way. EditPlayer -> GetPlayer are pure loads. Stateless: worker threads may run it.
static inline void* FindFast(void* self, int building, int yield) {
    using namespace yld;
    char* s = static_cast<char*>(self);
    YieldMod* e = *reinterpret_cast<YieldMod* const*>(s + kOffBuildingsMods);
    YieldMod* const end = e + *reinterpret_cast<const uint32_t*>(s + kOffBuildingsModCount);
    if (e == end || (e->building == building && e->yield == yield)) return e;   // the original does not look at the player here
    const char* city = *reinterpret_cast<char* const*>(s + kOffBuildingsCity);
    const char* player = static_cast<const char*>(g_editPlayer(*reinterpret_cast<const int32_t*>(city + kOffCityOwner)));
    while (e->building < 0) {                    // the original does not read the table for these: g(b) = -1
        if ((e->building == building || building == -1) && e->yield == yield) return e;
        if (++e == end) return e;
    }
    const char* holder = *reinterpret_cast<char* const*>(player + kOffPlayerBuildingMap);
    const int32_t* table = *reinterpret_cast<const int32_t* const*>(holder + kOffBuildingMapTable);
    const uint64_t want = static_cast<uint64_t>(static_cast<uint32_t>(yield)) << 32 | static_cast<uint32_t>(building);
    for (; e != end; ++e) {
        uint64_t have;                           // building and yield in one compare
        memcpy(&have, e, sizeof have);
        if (have == want) return e;
        const int32_t b = static_cast<int32_t>(have);
        const uint32_t g = b >= 0 ? static_cast<uint32_t>(table[b]) : ~0u;
        if ((have >> 32 << 32 | g) == want) return e;
    }
    return end;
}
static void* __fastcall Detour_FindUpdateChange(void* self, int building, int yield) { return FindFast(self, building, yield); }
static void* __fastcall Detour_FindUpdateChangeCounted(void* self, int building, int yield) {
    using namespace yld;
    g_stats.Touch(CurrentTurn());
    g_stats.Count(kFucCalls, 1);
    void* const r = FindFast(self, building, yield);
    if (g_fucVerifyLeft > 0 && InterlockedDecrement64(&g_fucVerifyLeft) >= 0) {
        void* const o = g_origFuc(self, building, yield);
        g_stats.Count(kFucVerified, 1);
        if (o != r) {
            g_stats.Count(kFucMismatch, 1);
            if (InterlockedIncrement(&g_mismatchLogged) <= kMaxMismatchLines)
                g_log.Line("VerifyFindUpdateChange MISMATCH: buildings=%p building=%d yield=%d fast=%p original=%p", self, building, yield, r, o);
        }
    }
    return r;
}

// ---- calls into the game (FastResourceYields, FastEntertainmentAmenities) ----
// The entry addresses are written in OnLoad before anything is hooked and never change afterwards. Nothing else is kept between
// calls: no list, no pointer to a definition, city or player. So worker threads can run both functions at the same time, and a
// new game, another save or another set of mods cannot leave anything stale behind.
static void* g_fn[yld::kPrologueCount];
template <class R, class... A> static inline R Game(yld::PrologueId id, A... a) { return reinterpret_cast<R(__fastcall*)(A...)>(g_fn[id])(a...); }
template <class T> static inline T Mem(const void* p, size_t off) { return *reinterpret_cast<const T*>(static_cast<const char*>(p) + off); }
template <class R, class... A> static inline R Virtual(void* object, size_t slot, A... a) {
    return reinterpret_cast<R(__fastcall*)(void*, A...)>(Mem<void*>(Mem<void*>(object, 0), slot))(object, a...);
}
struct Defs { char** begin; char** end; };             // DefinitionCollection: vector of definition pointers

// ---- FastResourceYields ----
// City::Resources::GetCalculatedYieldByNumberOfResources (0x14c5f0): amount[yield] * number of resource types the city has
// improved. The original asks CountLocalResourceTypes(type, true) for every resource definition, and each of those calls walks all
// plots around the city. Here the plots are walked once and the types noted; then the definitions are counted. A plot counts under
// the same four conditions (0x14c340..0x14c3be): worked by this city, resource visible to the owner, improved, not pillaged. The
// game functions called only read. Resource numbers outside the bit set (never seen) go to the original.
typedef int(__fastcall* FnResourceYield)(void* resources, int yield);
static FnResourceYield g_origResYield = nullptr;
static bool g_resHooked = false;
static volatile LONG64 g_resVerifyLeft = 0;
static int ResourceYieldFast(void* self, int yield) {
    using namespace yld;
    if (yield == -1) return 0;
    const int each = yield >= 0 && yield < Mem<int>(self, kOffResYieldCount) ? Mem<const int*>(self, kOffResYields)[yield] : Mem<int>(self, kOffResYieldDefault);
    if (each <= 0) return 0;
    char* const city = Mem<char*>(self, 0);
    const char* const player = Game<const char*>(kP_EditPlayer, Mem<int>(city, kOffCityOwner));
    const int plots = Game<int>(kP_PlotsFromRadius, 2) + 0x12;
    void* cityPlots = nullptr;
    const int types = 1024;
    uint64_t seen[types / 64] = {};
    for (int i = 0; i < plots; ++i) {
        const char* const plot = Game<const char*>(kP_PlotFromIndex, city, i);
        if (!plot) continue;
        const int r = Mem<int16_t>(plot, kOffPlotResource);
        if (r == -1 || Mem<int16_t>(plot, kOffPlotImprovement) == -1 || (Mem<uint8_t>(plot, kOffPlotFlags) & 1)) continue;
        if (static_cast<unsigned>(r) >= types) return g_origResYield(self, yield);
        if (seen[r >> 6] >> (r & 63) & 1) continue;
        if (!cityPlots) cityPlots = Game<void*>(kP_CityPlots, Game<void*>(kP_EditMap));
        const int xy[2] = { Mem<int16_t>(plot, kOffPlotX), Mem<int16_t>(plot, kOffPlotY) };
        const char* const worker = Game<const char*>(kP_WorkingCity, cityPlots, &xy[0]);
        if (!worker || Mem<int>(worker, kOffCityId) != Mem<int>(city, kOffCityId)) continue;
        if (Game<int>(kP_VisibleResource, Mem<void*>(player, kOffPlayerResources), r) == r) seen[r >> 6] |= 1ull << (r & 63);
    }
    const Defs* const defs = Game<const Defs*>(kP_ResourceDefs);
    unsigned count = 0;
    for (char** d = defs->begin; d != defs->end; ++d) {
        const unsigned t = Mem<unsigned>(*d, kOffDefIndex);
        if (t < types && (seen[t >> 6] >> (t & 63) & 1)) ++count;
    }
    return static_cast<int>(count * static_cast<unsigned>(each));
}

// ---- FastEntertainmentAmenities ----
// City::Growth::GetAmenitiesFromEntertainment (0x1239a0): amenities from the city's buildings, from buildings of the owner's cities
// in range, from districts and from the current project. The original looks up the Building_XP2 row of every building of the game by
// hash, before it asks whether the city has the building. Here a building without range is looked up only if the city has it; the
// others give nothing. Same loop, same order, same integer sums; every game function called only reads.
typedef int(__fastcall* FnAmenities)(void* growth);
static FnAmenities g_origAmenities = nullptr;
static bool g_ameHooked = false;
static volatile LONG64 g_ameVerifyLeft = 0;
static inline bool WorkingBuilding(char* city, int building) {
    using namespace yld;
    return Game<bool>(kP_HasBuilding, city + kOffCityBuildings, building) && !Game<bool>(kP_BuildingPillaged, city + kOffCityBuildings, building);
}
static int AmenitiesFast(void* self) {
    using namespace yld;
    char* const city = Mem<char*>(self, 0);
    const char* const player = Game<const char*>(kP_EditPlayer, Mem<int>(city, kOffCityOwner));
    const Defs* const defs = Game<const Defs*>(kP_BuildingDefs);
    void* const xp2Defs = Game<void*>(kP_BuildingXP2Defs);
    int sum = 0;
    const int n = static_cast<int>(defs->end - defs->begin);
    for (int b = 0; b < n; ++b) {
        const char* const def = defs->begin[b];
        const int range = Mem<int>(def, kOffBuildingRange);
        if (range <= 0 && !WorkingBuilding(city, b)) continue;
        const int base = Mem<int>(def, kOffBuildingEnt);
        const char* const xp2 = Game<const char*>(kP_DefFind, xp2Defs, Mem<unsigned>(def, kOffDefHash));
        const int powered = xp2 ? Mem<int>(xp2, kOffBuildingXp2Ent) : 0;
        if (base <= 0 && powered <= 0) continue;
        if (range <= 0) {
            sum += base;
            if (Game<bool>(kP_FullyPowered, city + kOffCityPower)) sum += powered;
            continue;
        }
        int best = 0;                                  // of all buildings of this type in range only the best counts
        for (void* const* node = Mem<void* const*>(Mem<void*>(player, kOffPlayerBuildingMap), kOffPlayerCityList); node; node = static_cast<void* const*>(node[2])) {
            char* const other = static_cast<char*>(node[0]);
            if (!WorkingBuilding(other, b)) continue;
            const int index = Game<int>(kP_BuildingLocation, other + kOffCityBuildings, b);
            char* const plot = Virtual<char*>(Game<void*>(kP_EditMap), kVtMapPlotByIndex, index);
            const char* const owner = Virtual<const char*>(plot, kVtPlotOwner);
            const struct { int16_t player, type; int32_t id; } key = { static_cast<int16_t>(Mem<int8_t>(owner, 0x1c)), 3, Mem<int32_t>(owner, 0x10) };
            const char* const district = Game<const char*>(kP_DistrictById, &key);
            const int distance = Game<int>(kP_PlotDistance, Game<void*>(kP_EditMap), static_cast<int>(Mem<int16_t>(plot, kOffPlotX)),
                                           static_cast<int>(Mem<int16_t>(plot, kOffPlotY)), Mem<int>(city, kOffCityX), Mem<int>(city, kOffCityY));
            if (distance > range + (district ? Mem<int>(district, kOffDistrictRangeBonus) : 0)) continue;
            int value = base;
            if (Game<bool>(kP_FullyPowered, other + kOffCityPower)) value += powered;
            if (district) value += Mem<int>(district, kOffDistrictRegionalEnt);
            if (value > best) best = value;
        }
        sum += best;
    }
    const Defs* const districts = Game<const Defs*>(kP_DistrictDefs);
    char* const own = city + kOffCityDistricts;
    for (char** d = districts->begin; d != districts->end; ++d) {
        const int type = Mem<int>(*d, kOffDefIndex);
        if (!Game<bool>(kP_HasDistrict, own, type, true, false) || Game<bool>(kP_DistrictsPillaged, own, type)) continue;
        sum += Mem<int>(Game<const char*>(kP_CityDistrict, own, type, false), kOffDistrictEnt);
        const int fromDef = Mem<int>(*d, kOffDistrictEntDef);
        if (fromDef > 0) sum += fromDef;
    }
    const int project = Game<int>(kP_CurrentProject, city + kOffCityQueue);
    if (project != -1) {
        const Defs* const projects = Game<const Defs*>(kP_ProjectDefs);
        if (static_cast<unsigned>(project) < static_cast<size_t>(projects->end - projects->begin)) {
            const char* const def = projects->begin[static_cast<unsigned>(project)];
            if (def && Mem<uint8_t>(def, kOffProjectEntActive)) sum += Mem<int>(def, kOffProjectEnt);
        }
    }
    return sum;
}

static int __fastcall Detour_ResourceYield(void* self, int yield) { return ResourceYieldFast(self, yield); }
static int __fastcall Detour_Amenities(void* self) { return AmenitiesFast(self); }
static int __fastcall Detour_ResourceYieldCounted(void* self, int yield) {
    using namespace yld;
    g_stats.Touch(CurrentTurn());
    g_stats.Count(kResCalls, 1);
    const int r = ResourceYieldFast(self, yield);
    if (g_resVerifyLeft > 0 && InterlockedDecrement64(&g_resVerifyLeft) >= 0) {
        const int o = g_origResYield(self, yield);
        g_stats.Count(kResVerified, 1);
        if (o != r) {
            g_stats.Count(kResMismatch, 1);
            if (InterlockedIncrement(&g_mismatchLogged) <= kMaxMismatchLines)
                g_log.Line("VerifyResourceYields MISMATCH: resources=%p yield=%d fast=%d original=%d", self, yield, r, o);
        }
    }
    return r;
}
static int __fastcall Detour_AmenitiesCounted(void* self) {
    using namespace yld;
    g_stats.Touch(CurrentTurn());
    g_stats.Count(kAmeCalls, 1);
    const int r = AmenitiesFast(self);
    if (g_ameVerifyLeft > 0 && InterlockedDecrement64(&g_ameVerifyLeft) >= 0) {
        const int o = g_origAmenities(self);
        g_stats.Count(kAmeVerified, 1);
        if (o != r) {
            g_stats.Count(kAmeMismatch, 1);
            if (InterlockedIncrement(&g_mismatchLogged) <= kMaxMismatchLines)
                g_log.Line("VerifyEntertainmentAmenities MISMATCH: growth=%p fast=%d original=%d", self, r, o);
        }
    }
    return r;
}

// ---- MergeYieldEvents ----
struct MergeEvent { uint64_t city; int32_t yield; };                   // city: ComponentID {owner, type, id}, passed by address
typedef int(__fastcall* FnSendYield)(uint64_t event, const uint64_t* city, int yield);
typedef void(__fastcall* FnCacheDispatch)(unsigned event, const void* args);
typedef void(__fastcall* FnCacheHandler)(unsigned event, const char* data, void* r8, void* r9);
typedef void*(__fastcall* FnPolicyEntry)(void* self, void* rdx, void* r8, void* r9);
static FnSendYield g_origSendYield = nullptr;
static FnCacheDispatch g_origCacheDispatch = nullptr;
static FnCacheHandler g_origHandler[5] = {};
static FnPolicyEntry g_origExecute = nullptr, g_origSetGovernment = nullptr;
static bool g_mergeOn = false;                 // set once every hook is in place; until then all detours only pass through
static volatile DWORD g_mergeThread = 0;       // the thread inside a window; every other thread passes through
static int g_mergeDepth = 0;                   // the rest is touched by g_mergeThread only
static bool g_mergeSending = false;
static std::vector<MergeEvent> g_mergePending;
static std::vector<uint64_t> g_mergeDone[5];   // cities (handler 0) and players (1..4) copied in the current batch
static long long g_mergeIn = 0, g_mergeOut = 0;

static bool InMergeWindow() { return g_mergeThread == GetCurrentThreadId(); }
static void SendPending() {
    if (g_mergePending.empty()) return;
    g_mergeSending = true;
    for (auto& d : g_mergeDone) d.clear();
    for (const MergeEvent& e : g_mergePending) g_origSendYield(yld::kEventCityYield, &e.city, e.yield);
    g_mergeOut += static_cast<long long>(g_mergePending.size());
    g_mergePending.clear();
    g_mergeSending = false;
}
static int __fastcall Detour_SendYield(uint64_t event, const uint64_t* city, int yield) {
    if (event != yld::kEventCityYield || !InMergeWindow() || g_mergeSending) return g_origSendYield(event, city, yield);
    ++g_mergeIn;
    for (const MergeEvent& e : g_mergePending) if (e.city == *city && e.yield == yield) return -1;
    g_mergePending.push_back({ *city, yield });
    return -1;                                 // no sender of this event uses the result
}
static void __fastcall Detour_CacheDispatch(unsigned event, const void* args) {
    if (InMergeWindow() && !g_mergeSending) SendPending();   // every event of the game core passes here before it leaves
    g_origCacheDispatch(event, args);
}
template <int I> static void __fastcall Detour_CacheHandler(unsigned event, const char* data, void* r8, void* r9) {
    if (InMergeWindow() && g_mergeSending) {
        uint64_t key = 0;
        memcpy(&key, data + yld::kOffEventCity, I == 0 ? 8 : 2);   // the city, or only its owner
        for (uint64_t k : g_mergeDone[I]) if (k == key) return;
        g_mergeDone[I].push_back(key);
    }
    g_origHandler[I](event, data, r8, r9);
}
static void* MergeWindow(const char* what, FnPolicyEntry original, void* self, void* rdx, void* r8, void* r9) {
    if (!g_mergeOn || (g_mergeThread && !InMergeWindow())) return original(self, rdx, r8, r9);
    LARGE_INTEGER t0 = {}, t1 = {}, f = {};
    if (g_mergeDepth++ == 0) {
        g_mergeIn = g_mergeOut = 0;
        QueryPerformanceCounter(&t0);
        g_mergeThread = GetCurrentThreadId();
    }
    void* const r = original(self, rdx, r8, r9);
    if (--g_mergeDepth == 0) {
        SendPending();
        g_mergeThread = 0;
        if (g_cfg.logMerge) {
            QueryPerformanceCounter(&t1);
            QueryPerformanceFrequency(&f);
            g_log.Line("turn=%d %s: %.0f ms, yield events %lld -> %lld", CurrentTurn(), what,
                       1000.0 * static_cast<double>(t1.QuadPart - t0.QuadPart) / static_cast<double>(f.QuadPart), g_mergeIn, g_mergeOut);
        }
    }
    return r;
}
static void* __fastcall Detour_Execute(void* self, void* rdx, void* r8, void* r9) { return MergeWindow("policies", g_origExecute, self, rdx, r8, r9); }
static void* __fastcall Detour_SetGovernment(void* self, void* rdx, void* r8, void* r9) { return MergeWindow("government", g_origSetGovernment, self, rdx, r8, r9); }

// ---- address checks ----
// Raw RVAs of the reference build (ResolveByRvaEx, no correction): everything below is build-specific anyway.
template <class F>
static inline void* CallRvaRaw(F f, uintptr_t rva) {
    if constexpr (std::is_invocable_v<F, HookImageId, uintptr_t, size_t, HookImageSection>)
        return f(kHookImageGameCoreXP2, rva, size_t(1), kSectionImage);   // SDK 1.1.2
    else
        return f(kHookImageGameCoreXP2, rva, kSectionImage);              // SDK 1.5.5
}
static unsigned char* Raw(uintptr_t rva) { return static_cast<unsigned char*>(CallRvaRaw(g_api->ResolveByRvaEx, rva)); }
static std::string g_failed;   // ids of failed checks of the feature being checked
static bool Fail(const char* id) {
    if (!g_failed.empty()) g_failed += ",";
    g_failed += id;
    return false;
}
// Entry bytes; an entry another plugin has already hooked still counts as the right function.
static bool ProOk(yld::PrologueId i) {
    const yld::Prologue& t = yld::kPrologues[i];
    return yld::ClassifyEntry(Raw(t.rva), t.bytes, t.len) != yld::Entry::Mismatch || Fail(t.id);
}
static bool SiteOk(const char* id) {
    for (const yld::Site& s : yld::kSites) {
        if (strcmp(s.id, id) != 0) continue;
        const unsigned char* p = Raw(s.rva);
        return (p && memcmp(p, s.bytes, s.len) == 0) || Fail(id);
    }
    return Fail(id);
}
static bool RelOk(const char* id) {
    for (const yld::Rel& r : yld::kRels) {
        if (strcmp(r.id, id) != 0) continue;
        const unsigned char *p = Raw(r.rva), *want = Raw(r.target);
        int32_t disp = 0;
        if (p) memcpy(&disp, p + r.dispOff, sizeof disp);
        return (p && want && p + r.insnLen + disp == want) || Fail(id);
    }
    return Fail(id);
}
// Checks each entry and notes its address for Game<>(). An entry hooked by another plugin is called through that hook, as the original does.
static bool ResolveCalls(std::initializer_list<yld::PrologueId> ids) {
    bool ok = true;
    for (yld::PrologueId i : ids) {
        ok = ProOk(i) && ok;
        g_fn[i] = Raw(yld::kPrologues[i].rva);
    }
    return ok;
}
// The String of the loaded Localization DLL is the one whose layout was verified.
static bool LocalizationOk() {
    const HMODULE m = GetModuleHandleW(L"Localization_FinalRelease.dll");
    if (!m) return Fail("Localization_FinalRelease.dll not loaded");
    for (const yld::LocFn& f : yld::kLocs) {
        const void* p = reinterpret_cast<const void*>(GetProcAddress(m, f.name));
        if (!p || memcmp(p, f.bytes, f.len) != 0) return Fail(f.id);
    }
    return true;
}

// Installs one feature and returns its state for the summary line. The loader decides whether an address is free (1.5.5
// refuses a second plugin detour on an address).
static std::string Install(const char* name, bool ok, yld::PrologueId id, void* detour, void** original, bool* hooked, long long verify) {
    if (!ok) {
        Say("%s 未生效：地址校验失败 (%s)，可能是游戏版本不同 / %s NOT active: address verification failed (%s) - different game build?",
            name, g_failed.c_str(), name, g_failed.c_str());
        return "NOT ACTIVE (verification failed)";
    }
    const yld::Prologue& t = yld::kPrologues[id];
    if (!g_api->InstallHook(Raw(t.rva), detour, original) || !*original) {
        *original = nullptr;
        Say("%s 让出：%s (0x%llx) 已被另一个插件挂钩，占用者见 Civ6DllLoader_Loader.log；本插件的其他功能不受影响。"
            " / %s yields: %s (0x%llx) is already hooked by another plugin (Civ6DllLoader_Loader.log names it); the other"
            " features of this plugin are unaffected.",
            name, t.label, static_cast<unsigned long long>(t.rva), name, t.label, static_cast<unsigned long long>(t.rva));
        return "yielded (address held by another plugin)";
    }
    *hooked = true;
    return verify ? "on (verify first " + std::to_string(verify) + " calls)" : "on";
}

// Nine hooks that only work together: g_mergeOn is set after the last one.
static std::string InstallMerge() {
    using namespace yld;
    const struct { PrologueId id; void* detour; void** original; } hooks[] = {
        { kP_SendYield, reinterpret_cast<void*>(&Detour_SendYield), reinterpret_cast<void**>(&g_origSendYield) },
        { kP_CacheDispatch, reinterpret_cast<void*>(&Detour_CacheDispatch), reinterpret_cast<void**>(&g_origCacheDispatch) },
        { kP_CityHandler, reinterpret_cast<void*>(&Detour_CacheHandler<0>), reinterpret_cast<void**>(&g_origHandler[0]) },
        { kP_FaithHandler, reinterpret_cast<void*>(&Detour_CacheHandler<1>), reinterpret_cast<void**>(&g_origHandler[1]) },
        { kP_TreasuryHandler, reinterpret_cast<void*>(&Detour_CacheHandler<2>), reinterpret_cast<void**>(&g_origHandler[2]) },
        { kP_CultureHandler, reinterpret_cast<void*>(&Detour_CacheHandler<3>), reinterpret_cast<void**>(&g_origHandler[3]) },
        { kP_TechsHandler, reinterpret_cast<void*>(&Detour_CacheHandler<4>), reinterpret_cast<void**>(&g_origHandler[4]) },
        { kP_CivicsExecute, reinterpret_cast<void*>(&Detour_Execute), reinterpret_cast<void**>(&g_origExecute) },
        { kP_SetGovernment, reinterpret_cast<void*>(&Detour_SetGovernment), reinterpret_cast<void**>(&g_origSetGovernment) },
    };
    bool ok = SiteOk("SendYieldKey1") && SiteOk("SendYieldKey2") && RelOk("SendYieldCall1") && RelOk("SendYieldCall2") && RelOk("SendYieldDispatch");
    for (const auto& h : hooks) ok = ProOk(h.id) && ok;
    std::string state;
    for (const auto& h : hooks) {
        bool hooked = false;
        state = Install("MergeYieldEvents", ok, h.id, h.detour, h.original, &hooked, 0);
        if (!hooked) return state;
    }
    g_mergeOn = true;
    return state;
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
    return std::wstring(base) + L"\\Firaxis Games\\Sid Meier's Civilization VI\\Logs\\Civ6Perf_Yields.log";
}

extern "C" __declspec(dllexport) int OnLoad(HookContext* ctx) {
    if (!HookContext_IsCompatible(ctx)) return 0;
    g_api = HookAPI_Resolve(ctx);
    if (!HookAPI_RequireAll(g_api, &HookAPI::Log, &HookAPI::InstallHook, &HookAPI::ResolveByRvaEx, &HookAPI::IsImageLoaded))
        return 0;
    g_origRotate = nullptr;
    g_vecCopy = nullptr;
    g_vecTidy = nullptr;
    g_origFuc = nullptr;
    g_editPlayer = nullptr;
    g_ppCurrentGame = nullptr;
    g_stepHooked = g_fucHooked = g_mergeOn = g_mergeSending = false;
    g_mergeThread = 0;
    g_mergeDepth = 0;
    g_mergePending.clear();
    g_origSendYield = nullptr;
    g_origCacheDispatch = nullptr;
    g_origExecute = g_origSetGovernment = nullptr;
    for (FnCacheHandler& h : g_origHandler) h = nullptr;
    g_origResYield = nullptr;
    g_origAmenities = nullptr;
    g_resHooked = g_ameHooked = false;
    for (void*& f : g_fn) f = nullptr;
    g_mismatchLogged = 0;
    g_log.Open(g_logPathOverride.empty() ? LogPath() : g_logPathOverride);
    g_stats.Init(&WriteTurnRow);
    g_cfg = yld::LoadConfig(g_iniPathOverride.empty() ? PluginDir() + L"\\Civ6Perf_Yields.ini" : g_iniPathOverride);
    g_stepVerifyLeft = g_cfg.verifyStepInsert;
    g_fucVerifyLeft = g_cfg.verifyFindUpdateChange;
    g_resVerifyLeft = g_cfg.verifyResourceYields;
    g_ameVerifyLeft = g_cfg.verifyEntertainmentAmenities;
    g_log.Line("==== %s %s loaded ====", kPlugin, kVersion);
    Say("config: %s; FastStepInsert=%d VerifyStepInsert=%lld FastFindUpdateChange=%d VerifyFindUpdateChange=%lld MergeYieldEvents=%d LogMerge=%d LogCounts=%d",
        g_cfg.fileFound ? "ini read" : "no ini, defaults", g_cfg.fastStepInsert ? 1 : 0, g_cfg.verifyStepInsert,
        g_cfg.fastFindUpdateChange ? 1 : 0, g_cfg.verifyFindUpdateChange,
        g_cfg.mergeYieldEvents ? 1 : 0, g_cfg.logMerge ? 1 : 0, g_cfg.logCounts ? 1 : 0);
    Say("config: FastResourceYields=%d VerifyResourceYields=%lld FastEntertainmentAmenities=%d VerifyEntertainmentAmenities=%lld",
        g_cfg.fastResourceYields ? 1 : 0, g_cfg.verifyResourceYields, g_cfg.fastEntertainmentAmenities ? 1 : 0, g_cfg.verifyEntertainmentAmenities);
    for (const std::string& w : g_cfg.warnings) Say("ini: %s", w.c_str());

    if (!g_api->IsImageLoaded(kHookImageGameCoreXP2)) {
        Say("GameCore XP2 (Gathering Storm) is not the loaded ruleset - plugin inactive / 当前规则集不是风云变幻，插件不工作");
        return 0;
    }
    if (!g_cfg.fastStepInsert && !g_cfg.fastFindUpdateChange && !g_cfg.mergeYieldEvents && !g_cfg.fastResourceYields && !g_cfg.fastEntertainmentAmenities) {
        Say("all options are off in the ini - nothing hooked / 所有选项都已关闭，未挂钩");
        return 1;
    }
    using namespace yld;
    // Turn number, only for the log.
    g_failed.clear();
    if (g_cfg.logCounts || g_cfg.logMerge || g_cfg.verifyStepInsert || g_cfg.verifyFindUpdateChange || g_cfg.verifyResourceYields ||
        g_cfg.verifyEntertainmentAmenities) {
        if (ProOk(kP_EndTurn) && SiteOk("EndTurnGame") && RelOk("EndTurnGame") && SiteOk("EndTurnTurn"))
            g_ppCurrentGame = reinterpret_cast<void* const volatile*>(Raw(kRvaCurrentGame));
        else
            Say("turn number not confirmed from code - counts are written at unload with turn=-1 / 回合号未确认");
    }

    std::string stepState = "off", fucState = "off", mergeState = "off", resState = "off", ameState = "off";
    if (g_cfg.fastStepInsert) {
        g_failed.clear();
        const bool counted = g_cfg.logCounts || g_cfg.verifyStepInsert > 0;
        bool ok = ProOk(kP_Rotate) && SiteOk("RotBody") && RelOk("RotSwapTv") && RelOk("RotSwapTuple") && ProOk(kP_SwapTracked) &&
                  SiteOk("SwapTvBody") && ProOk(kP_SwapTuple) && SiteOk("SwapTupleBody") && SiteOk("StepCtorCall") &&
                  SiteOk("StepRotArgs") && RelOk("StepRotCall") && SiteOk("StepRotArgs2") && RelOk("StepRotJmp") && LocalizationOk();
        if (ok && g_cfg.verifyStepInsert) {
            ok = ProOk(kP_VecCopy) && ProOk(kP_VecTidy);
            g_vecCopy = reinterpret_cast<FnVecCopy>(Raw(kPrologues[kP_VecCopy].rva));
            g_vecTidy = reinterpret_cast<FnVecTidy>(Raw(kPrologues[kP_VecTidy].rva));
        }
        stepState = Install("FastStepInsert", ok, kP_Rotate, reinterpret_cast<void*>(counted ? &Detour_RotateCounted : &Detour_Rotate),
                            reinterpret_cast<void**>(&g_origRotate), &g_stepHooked, g_cfg.verifyStepInsert);
    }
    if (g_cfg.fastFindUpdateChange) {
        g_failed.clear();
        const bool counted = g_cfg.logCounts || g_cfg.verifyFindUpdateChange > 0;
        const bool ok = ProOk(kP_FindUpdateChange) && SiteOk("FucBody") && RelOk("FucEditPlayer") && ProOk(kP_EditPlayer) &&
                        RelOk("EditPlayerGame") && RelOk("EditPlayerJmp") && ProOk(kP_GetPlayer);
        g_editPlayer = reinterpret_cast<FnEditPlayer>(Raw(kPrologues[kP_EditPlayer].rva));
        fucState = Install("FastFindUpdateChange", ok, kP_FindUpdateChange,
                           reinterpret_cast<void*>(counted ? &Detour_FindUpdateChangeCounted : &Detour_FindUpdateChange),
                           reinterpret_cast<void**>(&g_origFuc), &g_fucHooked, g_cfg.verifyFindUpdateChange);
    }
    if (g_cfg.fastResourceYields) {
        g_failed.clear();
        const bool counted = g_cfg.logCounts || g_cfg.verifyResourceYields > 0;
        const bool ok = SiteOk("CountBody") && SiteOk("ResourceYieldBody") && ResolveCalls({ kP_ResourceYield, kP_EditPlayer, kP_EditMap, kP_PlotsFromRadius,
                            kP_PlotFromIndex, kP_CityPlots, kP_WorkingCity, kP_VisibleResource, kP_ResourceDefs });
        resState = Install("FastResourceYields", ok, kP_ResourceYield, reinterpret_cast<void*>(counted ? &Detour_ResourceYieldCounted : &Detour_ResourceYield),
                           reinterpret_cast<void**>(&g_origResYield), &g_resHooked, g_cfg.verifyResourceYields);
    }
    if (g_cfg.fastEntertainmentAmenities) {
        g_failed.clear();
        const bool counted = g_cfg.logCounts || g_cfg.verifyEntertainmentAmenities > 0;
        const bool ok = SiteOk("AmenitiesBody") && ResolveCalls({ kP_Amenities, kP_EditPlayer, kP_EditMap, kP_BuildingDefs, kP_BuildingXP2Defs, kP_DefFind, kP_HasBuilding,
                            kP_BuildingPillaged, kP_BuildingLocation, kP_FullyPowered, kP_DistrictById, kP_PlotDistance, kP_DistrictDefs, kP_HasDistrict,
                            kP_DistrictsPillaged, kP_CityDistrict, kP_CurrentProject, kP_ProjectDefs });
        ameState = Install("FastEntertainmentAmenities", ok, kP_Amenities, reinterpret_cast<void*>(counted ? &Detour_AmenitiesCounted : &Detour_Amenities),
                           reinterpret_cast<void**>(&g_origAmenities), &g_ameHooked, g_cfg.verifyEntertainmentAmenities);
    }
    if (g_cfg.mergeYieldEvents) {
        g_failed.clear();
        mergeState = InstallMerge();
    }
    Say("loaded %s: FastStepInsert=%s, FastFindUpdateChange=%s, MergeYieldEvents=%s, FastResourceYields=%s, FastEntertainmentAmenities=%s; log: Logs\\Civ6Perf_Yields.log", kVersion,
        stepState.c_str(), fucState.c_str(), mergeState.c_str(), resState.c_str(), ameState.c_str());
    return (g_stepHooked || g_fucHooked || g_resHooked || g_ameHooked || g_origSendYield) ? 1 : 0;
}

extern "C" __declspec(dllexport) void OnUnload() {
    // Called while GameCore is still mapped; the loader removes our detours itself right after this.
    using namespace yld;
    g_stats.Flush();
    if (g_cfg.verifyStepInsert && g_stepHooked)
        Say("VerifyStepInsert: %lld call(s) compared with the original, %lld mismatch(es) / 校验 %lld 次，不一致 %lld 次",
            g_stats.Total(kStepVerified), g_stats.Total(kStepMismatch), g_stats.Total(kStepVerified), g_stats.Total(kStepMismatch));
    if (g_cfg.verifyFindUpdateChange && g_fucHooked)
        Say("VerifyFindUpdateChange: %lld call(s) compared with the original, %lld mismatch(es) / 校验 %lld 次，不一致 %lld 次",
            g_stats.Total(kFucVerified), g_stats.Total(kFucMismatch), g_stats.Total(kFucVerified), g_stats.Total(kFucMismatch));
    const struct { const char* name; bool on; Ctr done, bad; } extra[] = { { "VerifyResourceYields", g_cfg.verifyResourceYields && g_resHooked, kResVerified, kResMismatch },
                                                                             { "VerifyEntertainmentAmenities", g_cfg.verifyEntertainmentAmenities && g_ameHooked, kAmeVerified, kAmeMismatch } };
    for (const auto& e : extra)
        if (e.on) Say("%s: %lld call(s) compared with the original, %lld mismatch(es) / 校验 %lld 次，不一致 %lld 次", e.name, g_stats.Total(e.done), g_stats.Total(e.bad), g_stats.Total(e.done), g_stats.Total(e.bad));
    g_log.Line("unloaded");
}

#ifndef CIV6PA_NO_DLLMAIN
BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(module);
    return TRUE;
}
#endif
