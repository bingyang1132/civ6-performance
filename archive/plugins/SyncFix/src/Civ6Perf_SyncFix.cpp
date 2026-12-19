// Civ6Perf_SyncFix - the sync-table part of 文明6性能优化-可选插件 / Civ6 Performance - Optional Plugins.
// (Civ6DllLoader: https://github.com/sociometry/Civ6DllLoader)
// Civ6DllLoader 1.5.5 Global plugin (hooks the game executable, both CivilizationVI_DX12.exe and
// CivilizationVI.exe). Independent implementation written against the game's machine code
// (the author's analysis notes); no code from any other mod.
//
// Problem: every FAutoArchive the game creates (units, cities, players, ... and one per GameEffects
// modifier) registers its 64-bit id with the executable's FireWire FGameSyncManager, which keeps
// them in an eastl::hash_map<uint64_t, FAutoArchive*> at FGameSyncManager+0x10. The bucket index is
// the low 32 bits of the id modulo the bucket count, and GameCore builds modifier ids as
// {player = -1, type = 0x45, instance} with the instance in the HIGH 32 bits, so every modifier lands
// in one bucket. Register walks that chain three times per new id (two inlined finds and the
// duplicate check in DoInsertKey) and Unregister walks it twice (find, then the predecessor search
// in erase): O(N^2) over a load or a turn - 35-60 s per save load and seconds per turn late in a
// heavily modded game (the author's analysis notes section 2).
//
// Fix (result-identical by construction): hook Register (vtable slot 0) and Unregister (slot 1).
// The table itself is NOT changed in any way - same bucket function, same nodes, same order, same
// allocator calls in the same order with the same arguments, same rehash decisions - so everything
// that reads it (multiplayer sync checks and snapshots iterate it) sees exactly what vanilla would
// have built. We only keep a side index key -> {node, predecessor} so that the duplicate check and
// the predecessor search need no chain walk. Cases that vanilla answers with a log line (no id,
// id collision, unregister of an unknown archive) and anything unexpected go to the original
// function. See SyncFixCore.h for the exact correspondence with the disassembly.
//
// Safety: every byte range of every function whose behaviour we reproduce or call (Register,
// Unregister, Erase, DoInsertKey, operator[], DoRehash, GetRehashRequired + its prime table, the
// allocator entry points, the constructor that fixes the layout) is hashed and compared with the
// executable analysed offline (tools/gen_targets.py); any difference -> nothing is hooked. At run
// time the manager's vtable must be the verified one, and before every fast operation the index is
// checked against the table's bucket array / bucket count / element count; a mismatch rebuilds the
// index from the table (or, if the table itself is inconsistent, switches the fast path off for the
// session and lets every call go to the original). Audit=1 compares the whole table with the index
// at the start of every burst; Verify=N cross-checks the first N operations with a vanilla walk.
#ifndef CIV6_PLUGIN_GLOBAL
#define CIV6_PLUGIN_GLOBAL
#endif
#include "HookAPI.h"
#include "SyncFixTargets.h"
#include "SyncFixCore.h"
#include <process.h>

static const char* const kPlugin = "Civ6Perf_SyncFix";
static const char* const kVersion = "0.1.0";

typedef bool(__fastcall* FnRegister)(void* manager, void* archive);
typedef void(__fastcall* FnUnregister)(void* manager, void* archive);

// ---- state (a Global plugin is never unloaded; OnLoad must be idempotent) ----
static HookAPI* g_api = nullptr;
static sf::Config g_cfg;
static sf::LogFile g_log;
static FnRegister g_origRegister = nullptr;
static FnUnregister g_origUnregister = nullptr;
static sf::Helpers g_h;
static const void* g_vtable = nullptr;          // base + verified vtable rva
static const sf::ExeTargets* g_targets = nullptr;
static uintptr_t g_base = 0;
static CRITICAL_SECTION g_cs;
static bool g_csReady = false;
static sf::Index g_index;
static volatile LONG g_fast = 0;                // 1 = fast paths active
static bool g_installed = false;
static bool g_regHooked = false, g_unregHooked = false;
static long long g_verifyLeft = 0;
static long long g_mismatchLines = 0;
static sf::Burst g_burst, g_total;
static long long g_burstNo = 0;
static long long g_qpcFreq = 1;
static bool g_auditPending = false;
static double g_nsPerStep = 0.0;                // measured in game: one vanilla chain step (audit)
static HANDLE g_flushThread = nullptr;
static bool g_testNoThread = false;             // offline tests: no background flush thread
// Offline tests only.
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

static long long Qpc() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return q.QuadPart;
}
static double Ms(long long ticks) { return 1000.0 * static_cast<double>(ticks) / static_cast<double>(g_qpcFreq); }

static void Disable(const char* why) {
    if (InterlockedExchange(&g_fast, 0) == 1)
        Say("fast path OFF for the rest of the session: %s - every call now runs the original / 快速路径已关闭：%s", why, why);
    g_index.Invalidate();
}

// ---- burst accounting (caller holds g_cs) ----
static void AddBurst(const sf::Burst& d) {
    sf::Burst* rows[2] = { &g_burst, &g_total };
    for (sf::Burst* r : rows) {
        r->regCalls += d.regCalls; r->regInserted += d.regInserted; r->regAlready += d.regAlready; r->regOriginal += d.regOriginal;
        r->unregCalls += d.unregCalls; r->unregErased += d.unregErased; r->unregOriginal += d.unregOriginal;
        r->rehashes += d.rehashes; r->rebuilds += d.rebuilds; r->verified += d.verified; r->mismatches += d.mismatches;
        r->insChainSum += d.insChainSum; r->delChainSum += d.delChainSum; r->delPosSum += d.delPosSum;
        r->delPosCount += d.delPosCount; r->ticks += d.ticks;
        if (!r->firstQpc) r->firstQpc = d.firstQpc;
        r->lastQpc = d.lastQpc;
        if (d.maxChainSeen > r->maxChainSeen) r->maxChainSeen = d.maxChainSeen;
    }
}

static void WriteBurstLine(const char* label, long long no, const sf::Burst& b) {
    uint32_t longest = 0, longestBucket = 0;
    size_t nonEmpty = 0;
    if (g_index.Valid()) g_index.ChainStats(&longest, &longestBucket, &nonEmpty);
    // vanilla walk estimate: insert = 3 chain walks (2 finds + DoInsertKey), erase = find + predecessor
    // search, each about the node's position (half the chain on average; exact in verify mode)
    const double delSteps = b.delPosCount ? 2.0 * static_cast<double>(b.delPosSum) * static_cast<double>(b.unregErased) /
                                                static_cast<double>(b.delPosCount)
                                          : static_cast<double>(b.delChainSum);
    const double steps = 3.0 * static_cast<double>(b.insChainSum) + delSteps;
    char est[96] = "n/a (no audit yet)";
    if (g_nsPerStep > 0.0) snprintf(est, sizeof est, "%.1f s at %.2f ns/step", steps * g_nsPerStep * 1e-9, g_nsPerStep);
    g_log.Line("%s %lld: %.1f s wall; register=%lld (inserted %lld, already registered %lld, original %lld) unregister=%lld "
               "(erased %lld, original %lld); table %u entries; longest chain now %u (bucket %u), %zu non-empty buckets, longest "
               "seen %u; rehash %lld, index rebuild %lld, verified %lld, mismatch %lld; time in hooks %.1f ms; vanilla chain steps "
               "avoided ~%.3g -> ~%s",
               label, no, Ms(b.lastQpc - b.firstQpc) / 1000.0, b.regCalls, b.regInserted, b.regAlready, b.regOriginal, b.unregCalls,
               b.unregErased, b.unregOriginal, g_index.Valid() ? static_cast<unsigned>(g_index.Size()) : 0u, longest, longestBucket,
               nonEmpty, b.maxChainSeen, b.rehashes, b.rebuilds, b.verified, b.mismatches, Ms(b.ticks), steps, est);
}

static void FlushBurstLocked() {
    if (!g_burst.Any()) return;
    WriteBurstLine("burst", ++g_burstNo, g_burst);
    g_burst = sf::Burst{};
    g_auditPending = g_cfg.audit;
}

static unsigned __stdcall FlushThread(void*) {
    for (;;) {
        Sleep(500);
        if (!g_csReady) continue;
        EnterCriticalSection(&g_cs);
        if (g_burst.Any() && Ms(Qpc() - g_burst.lastQpc) >= static_cast<double>(g_cfg.burstGapMs)) FlushBurstLocked();
        LeaveCriticalSection(&g_cs);
    }
}

// ---- index maintenance (caller holds g_cs) ----
static bool EnsureIndex(sf::Table* t, sf::Burst* d) {
    if (g_index.Matches(t)) return true;
    const bool hadIndex = g_index.Valid();
    std::string why;
    if (!g_index.Rebuild(t, &why)) {
        Disable(("the game's table is not consistent: " + why).c_str());
        return false;
    }
    ++d->rebuilds;
    if (hadIndex || g_total.regCalls + g_total.unregCalls > 0)
        g_log.Line("index rebuilt from the table (%u entries, %u buckets)%s", t->nElements, t->nBuckets,
                   hadIndex ? " - the table changed outside our two hooks (see report section 5)" : "");
    return true;
}

// Full comparison at the start of a burst, plus an in-game measurement of one vanilla chain step
// (walk of the longest chain, pure reads).
static void RunAudit(sf::Table* t) {
    g_auditPending = false;
    if (!g_fast || !g_index.Valid()) return;
    const long long a0 = Qpc();
    std::string why;
    if (!g_index.Audit(t, &why)) {
        Say("AUDIT MISMATCH: %s", why.c_str());
        Disable("audit mismatch");
        return;
    }
    const long long a1 = Qpc();
    uint32_t longest = 0, lb = 0;
    size_t nonEmpty = 0;
    g_index.ChainStats(&longest, &lb, &nonEmpty);
    double ns = 0.0;
    if (longest >= 2000 && lb < t->nBuckets) {
        const long long w0 = Qpc();
        volatile uint64_t sink = 0;
        uint32_t n = 0;
        for (sf::Node* x = t->buckets[lb]; x; x = x->next, ++n) sink = sink + x->key;
        const long long w1 = Qpc();
        if (n) ns = 1e9 * static_cast<double>(w1 - w0) / static_cast<double>(g_qpcFreq) / n;
        if (ns > 0.0) g_nsPerStep = ns;
    }
    g_log.Line("audit ok: %u entries, %u buckets, longest chain %u (%.2f ns per vanilla chain step), audit %.1f ms", t->nElements,
               t->nBuckets, longest, ns, Ms(a1 - a0));
}

static void BurstStart(long long now, sf::Table* t) {
    if (g_burst.Any() && Ms(now - g_burst.lastQpc) >= static_cast<double>(g_cfg.burstGapMs)) FlushBurstLocked();
    if (g_auditPending) RunAudit(t);
}

static void Mismatch(const char* what, uint64_t key, sf::Burst* d) {
    ++d->mismatches;
    if (++g_mismatchLines <= 20)
        Say("VERIFY MISMATCH (%s) id=0x%016llx", what, static_cast<unsigned long long>(key));
    Disable("verify mismatch");
}

// Verify: the index's answer must equal a vanilla walk of the bucket (pure reads), before we act.
static bool VerifyBefore(sf::Table* t, uint64_t key, void* archive, bool isRegister, sf::Burst* d) {
    if (g_verifyLeft <= 0) return true;
    if (--g_verifyLeft == 0) Say("Verify: the configured number of operations has been checked (mismatches so far: %lld)",
                                 g_total.mismatches + d->mismatches);
    ++d->verified;
    sf::Node* pred = nullptr;
    uint32_t pos = 0;
    sf::Node* v = sf::VanillaFind(t, key, &pred, &pos);
    const sf::Index::Entry* e = g_index.Find(key);
    if ((v != nullptr) != (e != nullptr) || (v && (e->node != v || e->prev != pred))) {
        Mismatch(isRegister ? "register lookup" : "unregister lookup", key, d);
        return false;
    }
    if (!isRegister && v && v->value == archive) {
        d->delPosSum += pos;
        ++d->delPosCount;
    }
    return true;
}

static bool VerifyAfterInsert(sf::Table* t, uint64_t key, uint32_t countBefore, sf::Burst* d) {
    const uint32_t b = static_cast<uint32_t>(key) % t->nBuckets;
    sf::Node* head = t->buckets[b];
    if (!head || head->key != key || t->nElements != countBefore + 1 || !g_index.Matches(t)) {
        Mismatch("after insert", key, d);
        return false;
    }
    return true;
}

// ---- detours ----
// bool FGameSyncManager::Register(FAutoArchive*) - vtable slot 0. Called by GameCore
// FAutoArchive::SetID / load (they store the result in the archive's byte +0x48).
static bool __fastcall Detour_Register(void* manager, void* archive) {
    if (!g_fast || !archive || *static_cast<void* const*>(manager) != g_vtable) return g_origRegister(manager, archive);
    const uint64_t key = *reinterpret_cast<const uint64_t*>(static_cast<char*>(archive) + sf::kOffArchiveId);
    if (key == 0) return g_origRegister(manager, archive);   // vanilla logs "without an ID" and returns 0
    sf::Table* t = reinterpret_cast<sf::Table*>(static_cast<char*>(manager) + sf::kOffTableInManager);
    EnterCriticalSection(&g_cs);
    const long long t0 = Qpc();
    BurstStart(t0, t);
    sf::Burst d;
    d.regCalls = 1;
    bool ret = false, done = false;
    try {
        if (g_fast && EnsureIndex(t, &d) && VerifyBefore(t, key, archive, true, &d)) {
            const uint32_t countBefore = t->nElements;
            sf::OpInfo info;
            sf::Op op = g_index.Register(t, key, archive, g_h, &ret, &info);
            if (op == sf::Op::Inconsistent) {   // rebuild once and retry
                std::string why;
                if (g_index.Rebuild(t, &why)) {
                    ++d.rebuilds;
                    g_log.Line("index inconsistent at register id=0x%016llx - rebuilt", static_cast<unsigned long long>(key));
                    info = sf::OpInfo{};
                    op = g_index.Register(t, key, archive, g_h, &ret, &info);
                } else {
                    Disable(("the game's table is not consistent: " + why).c_str());
                }
                if (op == sf::Op::Inconsistent) {
                    Disable("index inconsistent after a rebuild");
                    op = sf::Op::Slow;
                }
            }
            if (op == sf::Op::Done) {
                done = true;
                if (info.inserted) {
                    ++d.regInserted;
                    d.insChainSum += info.chainBefore;
                    if (info.chainBefore > d.maxChainSeen) d.maxChainSeen = info.chainBefore;
                    if (info.rehashed) ++d.rehashes;
                    if (!g_index.Valid()) Disable(("index lost after an insert: " + g_index.LastError()).c_str());
                    else if (d.verified) VerifyAfterInsert(t, key, countBefore, &d);
                } else {
                    ++d.regAlready;
                }
            }
        }
    } catch (...) {
        // Only the index's own allocations can throw. The table is consistent: our stores are either not
        // started, or the insert is complete - then the original below finds the id with this archive and
        // returns 1 without touching the table, exactly as vanilla's second Register of the same archive.
        Disable("out of memory in the side index");
    }
    if (!done) {
        ret = g_origRegister(manager, archive);
        ++d.regOriginal;
        if (g_fast && !g_index.Matches(t)) {   // the original inserted (it never does on the paths we leave to it)
            try { EnsureIndex(t, &d); } catch (...) { Disable("out of memory in the side index"); }
        }
    }
    const long long t1 = Qpc();
    d.ticks = t1 - t0;
    d.firstQpc = t0;
    d.lastQpc = t1;
    AddBurst(d);
    LeaveCriticalSection(&g_cs);
    return ret;
}

// void FGameSyncManager::Unregister(FAutoArchive*) - vtable slot 1. Callers ignore rax.
static void __fastcall Detour_Unregister(void* manager, void* archive) {
    if (!g_fast || !archive || *static_cast<void* const*>(manager) != g_vtable ||
        *(static_cast<const unsigned char*>(archive) + sf::kOffArchiveFlag) == 0) {
        g_origUnregister(manager, archive);   // vanilla: null / not registered -> returns at once
        return;
    }
    const uint64_t key = *reinterpret_cast<const uint64_t*>(static_cast<char*>(archive) + sf::kOffArchiveId);
    if (key == 0) {
        g_origUnregister(manager, archive);   // vanilla logs "without an ID"
        return;
    }
    sf::Table* t = reinterpret_cast<sf::Table*>(static_cast<char*>(manager) + sf::kOffTableInManager);
    EnterCriticalSection(&g_cs);
    const long long t0 = Qpc();
    BurstStart(t0, t);
    sf::Burst d;
    d.unregCalls = 1;
    bool done = false;
    try {
        if (g_fast && EnsureIndex(t, &d) && VerifyBefore(t, key, archive, false, &d)) {
            sf::OpInfo info;
            sf::Op op = g_index.Unregister(t, key, archive, g_h, &info);
            if (op == sf::Op::Inconsistent) {
                std::string why;
                if (g_index.Rebuild(t, &why)) {
                    ++d.rebuilds;
                    g_log.Line("index inconsistent at unregister id=0x%016llx - rebuilt", static_cast<unsigned long long>(key));
                    info = sf::OpInfo{};
                    op = g_index.Unregister(t, key, archive, g_h, &info);
                } else {
                    Disable(("the game's table is not consistent: " + why).c_str());
                }
                if (op == sf::Op::Inconsistent) {
                    Disable("index inconsistent after a rebuild");
                    op = sf::Op::Slow;
                }
            }
            if (op == sf::Op::Done) {
                done = true;
                ++d.unregErased;
                d.delChainSum += info.chainBefore;
                if (info.chainBefore > d.maxChainSeen) d.maxChainSeen = info.chainBefore;
            }
        }
    } catch (...) {
        Disable("out of memory in the side index");
    }
    if (!done) {
        g_origUnregister(manager, archive);
        ++d.unregOriginal;
        if (g_fast && !g_index.Matches(t)) {
            try { EnsureIndex(t, &d); } catch (...) { Disable("out of memory in the side index"); }
        }
    }
    const long long t1 = Qpc();
    d.ticks = t1 - t0;
    d.firstQpc = t0;
    d.lastQpc = t1;
    AddBurst(d);
    LeaveCriticalSection(&g_cs);
}

// ---- load ----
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
    return std::wstring(base) + L"\\Firaxis Games\\Sid Meier's Civilization VI\\Logs\\Civ6Perf_SyncFix.log";
}

// Every range must hash to the value computed offline from the analysed executable.
static bool VerifyRanges(const sf::ExeTargets& tg, uintptr_t base, size_t imageSize, std::string* failed) {
    bool ok = true;
    for (int i = 0; i < sf::kRangeCount; ++i) {
        const sf::RangeRef& r = tg.r[i];
        if (static_cast<size_t>(r.rva) + r.len > imageSize) {
            *failed += std::string(failed->empty() ? "" : ", ") + r.name + " (outside the image)";
            ok = false;
            continue;
        }
        const unsigned char* p = reinterpret_cast<const unsigned char*>(base + r.rva);
        const uint64_t h = sf::Fnv1a64(p, r.len);
        if (h != r.fnv) {
            char b[200];
            snprintf(b, sizeof b, "%s 0x%x (hash %016llx, expected %016llx%s)", r.name, r.rva, static_cast<unsigned long long>(h),
                     static_cast<unsigned long long>(r.fnv), p[0] == 0xE9 ? "; entry is a jump - another plugin hooks it" : "");
            *failed += std::string(failed->empty() ? "" : ", ") + b;
            ok = false;
        }
    }
    const uintptr_t* vt = reinterpret_cast<const uintptr_t*>(base + tg.vtable);
    if (static_cast<size_t>(tg.vtable) + 16 > imageSize || vt[0] != base + tg.r[sf::kR_Register].rva ||
        vt[1] != base + tg.r[sf::kR_Unregister].rva) {
        *failed += std::string(failed->empty() ? "" : ", ") + "FGameSyncManager vtable slots 0/1";
        ok = false;
    }
    return ok;
}

extern "C" __declspec(dllexport) int OnLoad(HookContext* ctx) {
    if (!HookContext_IsCompatible(ctx)) return 0;
    if (g_installed) {   // Global plugins stay loaded; a second OnLoad must not hook again
        if (g_api && g_api->Log) g_api->Log("%s: OnLoad called again - already installed, nothing to do", kPlugin);
        return 1;
    }
    g_api = HookAPI_Resolve(ctx);
    if (!HookAPI_RequireAll(g_api, &HookAPI::Log, &HookAPI::InstallHook, &HookAPI::GetImageInfo)) return 0;
    g_log.Open(g_logPathOverride.empty() ? LogPath() : g_logPathOverride);
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    g_qpcFreq = freq.QuadPart > 0 ? freq.QuadPart : 1;
    const std::wstring ini = g_iniPathOverride.empty() ? PluginDir() + L"\\Civ6Perf_SyncFix.ini" : g_iniPathOverride;
    g_cfg = sf::LoadConfig(ini);
    g_log.Line("==== %s %s loaded (文明6性能优化-可选插件 / Civ6 Performance - Optional Plugins) ====", kPlugin, kVersion);
    Say("config: %s; Enable=%d Verify=%lld Audit=%d BurstGapMs=%lld", g_cfg.fileFound ? "ini read" : "no ini, defaults",
        g_cfg.enable ? 1 : 0, g_cfg.verify, g_cfg.audit ? 1 : 0, g_cfg.burstGapMs);
    for (const std::string& w : g_cfg.warnings) Say("ini: %s", w.c_str());
    if (!g_cfg.enable) {
        Say("Enable=0 - nothing hooked, the game runs unchanged / Enable=0，未挂钩");
        g_installed = true;
        return 1;
    }

    const HookImageId image = HookCurrentExeImage(g_api);
    if (image == kHookImageExeDx12) g_targets = &sf::kTargetsDX12;
    else if (image == kHookImageExeDx11) g_targets = &sf::kTargetsDX11;
    else {
        Say("unknown executable (neither CivilizationVI_DX12.exe nor CivilizationVI.exe) - nothing hooked / 未识别的游戏程序，未挂钩");
        return 0;
    }
    HookImageInfo info{};
    info.structSize = sizeof(HookImageInfo);
    if (!g_api->GetImageInfo(image, &info) || !info.base) {
        Say("GetImageInfo failed - nothing hooked");
        return 0;
    }
    g_base = info.base;
    std::string failed;
    if (!VerifyRanges(*g_targets, info.base, info.imageSize, &failed)) {
        Say("未生效：%s 与分析过的版本不同（%s）。游戏更新了，或者另一个插件改了这些函数。什么都没有挂钩，游戏按原样运行。 / NOT active: %s "
            "differs from the analysed build (%s). Game updated, or another plugin modifies these functions. Nothing hooked.",
            g_targets->exe, failed.c_str(), g_targets->exe, failed.c_str());
        return 0;
    }
    const sf::RangeRef* r = g_targets->r;
    g_h.getRehash = reinterpret_cast<sf::FnGetRehash>(info.base + r[sf::kR_GetRehashRequired].rva);
    g_h.alloc = reinterpret_cast<sf::FnAlloc>(info.base + r[sf::kR_Alloc].rva);
    g_h.rehash = reinterpret_cast<sf::FnRehash>(info.base + r[sf::kR_DoRehash].rva);
    g_h.free = reinterpret_cast<sf::FnFree>(info.base + r[sf::kR_Free].rva);
    g_vtable = reinterpret_cast<const void*>(info.base + g_targets->vtable);
    if (!g_csReady) {
        InitializeCriticalSectionAndSpinCount(&g_cs, 4000);
        g_csReady = true;
    }
    g_verifyLeft = g_cfg.verify;
    g_auditPending = false;

    void* regAddr = reinterpret_cast<void*>(info.base + r[sf::kR_Register].rva);
    void* unregAddr = reinterpret_cast<void*>(info.base + r[sf::kR_Unregister].rva);
    g_regHooked = g_api->InstallHook(regAddr, reinterpret_cast<void*>(&Detour_Register), reinterpret_cast<void**>(&g_origRegister)) &&
                  g_origRegister;
    if (g_regHooked)
        g_unregHooked = g_api->InstallHook(unregAddr, reinterpret_cast<void*>(&Detour_Unregister),
                                           reinterpret_cast<void**>(&g_origUnregister)) && g_origUnregister;
    g_installed = true;
    if (!g_regHooked || !g_unregHooked) {
        // A detour that is installed passes every call to the original while g_fast == 0.
        Say("未生效：加载器拒绝挂钩 %s（地址可能已被其他插件占用）；游戏按原样运行。 / NOT active: the loader refused to hook %s "
            "(address taken by another plugin?); the game runs unchanged.", !g_regHooked ? "Register" : "Unregister",
            !g_regHooked ? "Register" : "Unregister");
        return g_regHooked ? 1 : 0;
    }
    InterlockedExchange(&g_fast, 1);
    if (!g_testNoThread) {
        g_flushThread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, &FlushThread, nullptr, 0, nullptr));
        if (g_flushThread) SetThreadPriority(g_flushThread, THREAD_PRIORITY_BELOW_NORMAL);
    }
    Say("active on %s: FGameSyncManager::Register 0x%x / Unregister 0x%x hooked, %d ranges verified; Verify=%lld Audit=%d; "
        "one line per burst in Logs\\Civ6Perf_SyncFix.log / 已生效", g_targets->exe, r[sf::kR_Register].rva, r[sf::kR_Unregister].rva,
        static_cast<int>(sf::kRangeCount), g_cfg.verify, g_cfg.audit ? 1 : 0);
    return 1;
}

extern "C" __declspec(dllexport) void OnUnload() {
    // Global plugins are not unloaded by the loader; this only runs if a future loader does it.
    if (!g_csReady) return;
    EnterCriticalSection(&g_cs);
    FlushBurstLocked();
    if (g_total.Any()) WriteBurstLine("session total", 0, g_total);
    LeaveCriticalSection(&g_cs);
}

#ifndef CIV6SF_NO_DLLMAIN
BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(module);
    if (reason == DLL_PROCESS_DETACH && reserved == nullptr && g_csReady && g_total.Any()) {
        // FreeLibrary path only (process exit: other threads are gone and g_cs may be orphaned).
        WriteBurstLine("session total", 0, g_total);
    }
    return TRUE;
}
#endif
