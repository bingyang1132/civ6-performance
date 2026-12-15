// Detours and hook installation for AutoCivPerf_Profiler. Independent of HookAPI.h: the plugin
// binds HookEnv to the loader, the offline tests bind it to fakes.
//
// Every detour forwards its arguments unchanged and returns the original's return value. The
// generic detour forwards four integer registers (rcx, rdx, r8, r9) and rax; gen_targets.py only
// admits functions whose prototype has <= 4 integer/pointer parameters (incl. this) and no
// floating-point parameter or return value. GeneratePath has its own exactly-typed detour.
#pragma once
#include "ProfCore.h"
#include "ProfTargets.h"

#include <array>
#include <cstdarg>
#include <utility>

namespace acp {

constexpr int kMaxStatic = 128;

struct HookEnv {
    void* (*resolveRaw)(uintptr_t rva, size_t len);      // raw RVA in the loaded image (no remap)
    void* (*resolveMapped)(uintptr_t rva, size_t len);   // loader remapping (may be null)
    bool (*install)(void* target, void* detour, void** original);
    void (*log)(const char* fmt, ...);
};

struct HookEnv;
struct HookState;
inline void InstallDeferred();

struct HookState {
    Profiler* prof = nullptr;
    const TargetDef* defs = nullptr;
    int defCount = 0;
    void* orig[kMaxStatic] = {};
    bool installed[kMaxStatic] = {};
    bool enabled[kMaxStatic] = {};          // selected by configuration
    int (*readTurn)() = nullptr;            // current game turn, -1 if unknown
    int (*readPlayerId)(void* player) = nullptr;   // GameCore::Player::Instance* -> id, -1 if unknown
    int (*copyName)(const void* src, char* dst, int cap) = nullptr;   // SEH-safe C-string copy
    std::atomic<bool> flushPending{false};
    std::atomic<int> pendingTurn{-1};
    std::atomic<int> lastTurn{-1};
    bool flushAtTurnEndExit = false;        // fallback when the Game::Processor::Update hook is missing
    std::atomic<bool> active{true};         // false after unload: detours only forward
    // deferred targets (kFlagDeferred): installed once, on the first flush-point call
    HookEnv env{};
    std::atomic<bool> deferredPending{false};
    int deferredInstalled = 0, deferredSkipped = 0;
};

inline HookState g_hs;

typedef uintptr_t(__fastcall* GenericFn)(uintptr_t, uintptr_t, uintptr_t, uintptr_t);
typedef bool(__fastcall* PathFn)(void*, int, int, int, int, int, bool);

inline int SafeName(const void* src, char* dst, int cap) {
    if (!src) { strcpy_s(dst, cap, "<null>"); return 0; }
    if (g_hs.copyName) return g_hs.copyName(src, dst, cap);
    strncpy_s(dst, cap, static_cast<const char*>(src), _TRUNCATE);
    return 1;
}

// Slow path for targets with flags (player context, Lua names, turn end, flush point).
inline uintptr_t DetourSpecial(int id, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d) {
    const TargetDef& t = g_hs.defs[id];
    const GenericFn orig = reinterpret_cast<GenericFn>(g_hs.orig[id]);
    Profiler* p = g_hs.prof;
    ThreadState* ts = p->TS();
    if (t.flags & kFlagFlushPoint) {
        p->NoteGameThread();
        if (g_hs.deferredPending.load(std::memory_order_relaxed) && g_hs.deferredPending.exchange(false))
            InstallDeferred();
        uintptr_t r;
        bool outer;
        {
            ScopedFrame f(p, ts, id);
            r = orig(a, b, c, d);
            outer = f.Close();
        }
        if (outer && ts->depth == 0 && g_hs.flushPending.exchange(false))
            p->Flush(g_hs.pendingTurn.load(), "turn_end");
        return r;
    }
    if (t.flags & kFlagTurnEnd) {
        const int turn = g_hs.readTurn ? g_hs.readTurn() : -1;
        g_hs.pendingTurn.store(turn);
        g_hs.lastTurn.store(turn);
        g_hs.flushPending.store(true);
        uintptr_t r;
        {
            ScopedFrame f(p, ts, id);
            r = orig(a, b, c, d);
        }
        if (g_hs.flushAtTurnEndExit && g_hs.flushPending.exchange(false))
            p->Flush(turn, "turn_end");
        return r;
    }
    if (t.flags & kFlagPlayerArg0) {
        const int pid = g_hs.readPlayerId ? g_hs.readPlayerId(reinterpret_cast<void*>(a)) : -1;
        ScopedPlayer sp(p, ts, pid);
        ScopedFrame f(p, ts, id);
        return orig(a, b, c, d);
    }
    if (t.flags & (kFlagLuaNameA1 | kFlagLuaNameA2)) {
        char name[kNameLen];
        const bool a1 = (t.flags & kFlagLuaNameA1) != 0;
        SafeName(reinterpret_cast<const void*>(a1 ? b : c), name, kNameLen);
        const int dyn = p->InternLua(a1 ? 0 : 1, name);
        ScopedFrame f(p, ts, id);
        ScopedFrame g(p, ts, dyn);
        return orig(a, b, c, d);
    }
    ScopedFrame f(p, ts, id);
    return orig(a, b, c, d);
}

template <int ID>
uintptr_t __fastcall DetourGeneric(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d) {
    const GenericFn orig = reinterpret_cast<GenericFn>(g_hs.orig[ID]);
    if (!g_hs.active.load(std::memory_order_relaxed)) return orig(a, b, c, d);
    const TargetDef& t = g_hs.defs[ID];
    if (t.mode == kModeCount) {
        g_hs.prof->Count(ID);
        return orig(a, b, c, d);
    }
    if (t.flags & ~kFlagDeferred) return DetourSpecial(ID, a, b, c, d);
    Profiler* p = g_hs.prof;
    ScopedFrame f(p, p->TS(), ID);
    return orig(a, b, c, d);
}

template <int ID>
bool __fastcall DetourPath(void* self, int x0, int y0, int x1, int y1, int flags, bool b) {
    const PathFn orig = reinterpret_cast<PathFn>(g_hs.orig[ID]);
    if (!g_hs.active.load(std::memory_order_relaxed)) return orig(self, x0, y0, x1, y1, flags, b);
    Profiler* p = g_hs.prof;
    if (g_hs.defs[ID].mode == kModeCount) {
        p->Count(ID);
        return orig(self, x0, y0, x1, y1, flags, b);
    }
    ScopedFrame f(p, p->TS(), ID);
    return orig(self, x0, y0, x1, y1, flags, b);
}

template <size_t... I>
std::array<void*, sizeof...(I)> MakeGenericDetours(std::index_sequence<I...>) {
    return { { reinterpret_cast<void*>(&DetourGeneric<static_cast<int>(I)>)... } };
}
template <size_t... I>
std::array<void*, sizeof...(I)> MakePathDetours(std::index_sequence<I...>) {
    return { { reinterpret_cast<void*>(&DetourPath<static_cast<int>(I)>)... } };
}
inline void* DetourFor(int id, int sig) {
    static const std::array<void*, kMaxStatic> g = MakeGenericDetours(std::make_index_sequence<kMaxStatic>{});
    static const std::array<void*, kMaxStatic> pth = MakePathDetours(std::make_index_sequence<kMaxStatic>{});
    if (id < 0 || id >= kMaxStatic) return nullptr;
    return sig == kSigPath ? pth[id] : g[id];
}

// Resolve a target and verify its prologue (raw RVA first, loader remap second).
inline void* ResolveVerified(const HookEnv& env, const TargetDef& t, bool* raw) {
    if (raw) *raw = false;
    void* r = env.resolveRaw ? env.resolveRaw(t.rva, t.prologueLen) : nullptr;
    if (r && memcmp(r, t.prologue, t.prologueLen) == 0) {
        if (raw) *raw = true;
        return r;
    }
    void* m = env.resolveMapped ? env.resolveMapped(t.rva, t.prologueLen) : nullptr;
    if (m && m != r && memcmp(m, t.prologue, t.prologueLen) == 0) {
        env.log("[AutoCivPerf] %s: matched via loader remapping at %p (rva 0x%llx)", t.label, m,
                static_cast<unsigned long long>(t.rva));
        return m;
    }
    env.log("[AutoCivPerf] %s: prologue mismatch (raw %p, remapped %p, rva 0x%llx) - not hooked", t.label, r, m,
            static_cast<unsigned long long>(t.rva));
    return nullptr;
}

struct InstallResult {
    int installed = 0;
    int mismatched = 0;
    int failed = 0;
    int disabled = 0;
    int deferred = 0;      // kFlagDeferred targets left for InstallDeferred()
    bool flushPoint = false;
    bool turnEnd = false;
};

// Registers every target with the profiler (func id == table index) and installs the enabled ones.
// g_hs.prof, defs, defCount and enabled[] must be set; Lua buckets are registered after the table.
inline InstallResult InstallAll(const HookEnv& env) {
    InstallResult res;
    Profiler* p = g_hs.prof;
    for (int i = 0; i < g_hs.defCount; ++i) {
        const TargetDef& t = g_hs.defs[i];
        p->SetFunc(i, t.label, t.group, t.mode);
    }
    p->SetStaticCount(g_hs.defCount);
    p->InitLuaBuckets();
    // Flush point first: whether it is live decides the turn-end fallback.
    int order[kMaxStatic];
    int n = 0;
    for (int i = 0; i < g_hs.defCount; ++i) if (g_hs.defs[i].flags & kFlagFlushPoint) order[n++] = i;
    for (int i = 0; i < g_hs.defCount; ++i) if (!(g_hs.defs[i].flags & kFlagFlushPoint)) order[n++] = i;
    for (int k = 0; k < n; ++k) {
        const int i = order[k];
        const TargetDef& t = g_hs.defs[i];
        if (!g_hs.enabled[i]) {
            ++res.disabled;
            env.log("[AutoCivPerf] %s (rva 0x%llx): disabled by configuration", t.label,
                    static_cast<unsigned long long>(t.rva));
            continue;
        }
        if (t.flags & kFlagTurnEnd) g_hs.flushAtTurnEndExit = !res.flushPoint;
        if (t.flags & kFlagDeferred) {
            ++res.deferred;
            continue;
        }
        bool raw = false;
        void* target = ResolveVerified(env, t, &raw);
        if (!target) { ++res.mismatched; continue; }
        void* detour = DetourFor(i, t.sig);
        if (!detour || !env.install(target, detour, &g_hs.orig[i]) || !g_hs.orig[i]) {
            ++res.failed;
            g_hs.orig[i] = nullptr;
            env.log("[AutoCivPerf] %s: InstallHook failed at %p (address taken by another hook?) - skipped",
                    t.label, target);
            continue;
        }
        g_hs.installed[i] = true;
        ++res.installed;
        if (t.flags & kFlagFlushPoint) res.flushPoint = true;
        if (t.flags & kFlagTurnEnd) res.turnEnd = true;
    }
    g_hs.env = env;
    g_hs.deferredInstalled = g_hs.deferredSkipped = 0;
    // Without the flush point there is no safe "all plugins loaded" moment: deferred targets stay off.
    g_hs.deferredPending.store(res.deferred > 0 && res.flushPoint);
    if (res.deferred > 0 && !res.flushPoint)
        env.log("[AutoCivPerf] %d deferred target(s) not installed: Game::Processor::Update is not hooked", res.deferred);
    return res;
}

// Installs the kFlagDeferred targets. Runs once on the game thread at the first
// Game::Processor::Update, i.e. after every GameCore plugin's OnLoad: a plugin that hooks the same
// address (Civ6BasePlugin_GameCore of Civ6DllMods hooks CultureAi_GreatWorks::Execute) has already patched the
// entry, so the prologue check fails and we skip it; if the loader still refuses, we skip too.
// We therefore never take an address away from another plugin.
inline void InstallDeferred() {
    const HookEnv& env = g_hs.env;
    if (!env.log || !env.install) return;
    for (int i = 0; i < g_hs.defCount; ++i) {
        const TargetDef& t = g_hs.defs[i];
        if (!(t.flags & kFlagDeferred) || !g_hs.enabled[i] || g_hs.installed[i]) continue;
        void* r = env.resolveRaw ? env.resolveRaw(t.rva, t.prologueLen) : nullptr;
        if (!r || memcmp(r, t.prologue, t.prologueLen) != 0) {
            ++g_hs.deferredSkipped;
            const unsigned char* b = static_cast<const unsigned char*>(r);
            env.log("[AutoCivPerf] %s (rva 0x%llx): entry bytes already changed (%02X %02X %02X %02X %02X) - another "
                    "plugin hooks this address (e.g. the GreatWorkOptimizer module of Civ6BasePlugin_GameCore, Civ6DllMods); not hooked, "
                    "the other plugin keeps it", t.label, static_cast<unsigned long long>(t.rva),
                    b ? b[0] : 0, b ? b[1] : 0, b ? b[2] : 0, b ? b[3] : 0, b ? b[4] : 0);
            continue;
        }
        void* detour = DetourFor(i, t.sig);
        if (!detour || !env.install(r, detour, &g_hs.orig[i]) || !g_hs.orig[i]) {
            g_hs.orig[i] = nullptr;
            ++g_hs.deferredSkipped;
            env.log("[AutoCivPerf] %s (rva 0x%llx): loader refused the hook (address already hooked by another "
                    "plugin?) - not hooked, the other plugin keeps it", t.label, static_cast<unsigned long long>(t.rva));
            continue;
        }
        g_hs.installed[i] = true;
        ++g_hs.deferredInstalled;
        env.log("[AutoCivPerf] hooked %s (rva 0x%llx, deferred: entry bytes unchanged after all plugins loaded)",
                t.label, static_cast<unsigned long long>(t.rva));
    }
}

// ---- self-calibration: cost of the wrappers themselves (no loader stub / trampoline) ----
__declspec(noinline) inline uintptr_t __fastcall CalibDummy(uintptr_t a, uintptr_t b, uintptr_t, uintptr_t) {
    return a + b + 1;
}

// Measures the extra cost of a timed and a count-only generic detour against a direct call, and
// the cost of one QPC read. Must run before any hook is live (it borrows table slots 0 and 1).
// `scratch` must be a Profiler that lives for the whole process (thread-state cache).
inline Calibration Calibrate(Profiler* scratch, int iters) {
    static const unsigned char kNone[1] = { 0 };
    static const TargetDef kDefs[2] = {
        { 0, "__calib_timed", "meta", 0, kModeTimed, 0, kSigGeneric, kNone, 0 },
        { 1, "__calib_count", "meta", 0, kModeCount, 0, kSigGeneric, kNone, 0 },
    };
    Profiler* savedProf = g_hs.prof;
    const TargetDef* savedDefs = g_hs.defs;
    const int savedCount = g_hs.defCount;
    void* savedOrig0 = g_hs.orig[0];
    void* savedOrig1 = g_hs.orig[1];
    scratch->SetFunc(0, kDefs[0].label, "meta", kModeTimed);
    scratch->SetFunc(1, kDefs[1].label, "meta", kModeCount);
    scratch->SetStaticCount(2);
    g_hs.prof = scratch;
    g_hs.defs = kDefs;
    g_hs.defCount = 2;
    g_hs.orig[0] = reinterpret_cast<void*>(&CalibDummy);
    g_hs.orig[1] = reinterpret_cast<void*>(&CalibDummy);
    GenericFn volatile direct = &CalibDummy;
    GenericFn volatile timed = reinterpret_cast<GenericFn>(DetourFor(0, kSigGeneric));
    GenericFn volatile count = reinterpret_cast<GenericFn>(DetourFor(1, kSigGeneric));
    volatile uintptr_t sink = 0;
    auto run = [&](GenericFn fn) {
        double best = 1e30;
        for (int rep = 0; rep < 5; ++rep) {
            const uint64_t t0 = Now();
            uintptr_t acc = 0;
            for (int i = 0; i < iters; ++i) acc += fn(static_cast<uintptr_t>(i), acc, 0, 0);
            const uint64_t t1 = Now();
            sink = sink + acc;
            const double ns = (t1 - t0) * 1e9 / scratch->Freq() / iters;
            if (ns < best) best = ns;
        }
        return best;
    };
    const double base = run(direct);
    const double tns = run(timed);
    const double cns = run(count);
    double qbest = 1e30;
    for (int rep = 0; rep < 5; ++rep) {
        const uint64_t t0 = Now();
        uint64_t acc = 0;
        for (int i = 0; i < iters; ++i) acc += Now();
        const uint64_t t1 = Now();
        sink = sink + static_cast<uintptr_t>(acc);
        const double ns = (t1 - t0) * 1e9 / scratch->Freq() / iters;
        if (ns < qbest) qbest = ns;
    }
    g_hs.prof = savedProf;
    g_hs.defs = savedDefs;
    g_hs.defCount = savedCount;
    g_hs.orig[0] = savedOrig0;
    g_hs.orig[1] = savedOrig1;
    Calibration c;
    c.timedNs = tns - base > 0 ? tns - base : 0;
    c.countNs = cns - base > 0 ? cns - base : 0;
    c.qpcNs = qbest;
    return c;
}

}  // namespace acp
