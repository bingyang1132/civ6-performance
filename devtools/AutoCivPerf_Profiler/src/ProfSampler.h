// AutoCivPerf_Profiler statistical sampler (off by default; ini Sample=1).
//
// A plugin-owned thread wakes SampleHz times per second and, for every target thread (the game
// thread and the job worker threads), does
//
//     SuspendThread -> GetThreadContext(CONTROL|INTEGER) -> copy hook-stack snapshot -> copy a
//     window of the thread's stack (ReadProcessMemory on our own process) -> ResumeThread
//
// and only AFTER ResumeThread unwinds the copied stack with its own x64 unwinder (module .pdata /
// UNWIND_INFO read from the mapped images, every stack read translated into the copy and bounds
// checked) and records the sample in a fixed-capacity hash table.
//
// Lock-freedom while a thread is suspended (the whole reason for this design): between
// SuspendThread and ResumeThread the sampler executes only its own code on preallocated, pre-
// touched memory, plain loads from the target's ThreadState (owner-written ints, never freed) and
// these kernel32/kernelbase wrappers, each of which is a thin wrapper around one system call and
// takes no user-mode lock: SuspendThread, GetThreadContext, VirtualQuery (only when RSP is outside
// the cached stack range), ReadProcessMemory, ResumeThread, QueryPerformanceCounter. No heap, no
// CRT locale/stdio, no logging, no loader calls (no GetModuleHandle, no RtlLookupFunctionEntry, no
// RtlVirtualUnwind: ntdll's function-table lookup takes the inverted-function-table SRW lock that
// the suspended thread may hold during a LoadLibrary/FreeLibrary), and nothing that can raise an
// exception (ReadProcessMemory reports a bad range as an error instead of faulting; an exception
// would run the dispatcher, which takes the same ntdll locks). A suspended thread cannot hold a
// kernel lock (suspension is an APC delivered only outside kernel critical regions), so the system
// calls cannot block on it.
//
// Everything that may take locks (module enumeration, thread discovery, OpenThread, logging) runs
// on the sampler thread between ticks, when no thread is suspended. The hand-off of the sample
// table to the flushing thread is two tables plus a sequence counter (no lock shared with any
// target thread).
#pragma once
#include "ProfCore.h"

#include <psapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cstdarg>

namespace acp {

constexpr int kSmpMaxTargets = 64;
constexpr int kSmpMaxModules = 512;
constexpr int kSmpMaxNames = 256;            // module name ids; 0 = unknown code
constexpr int kSmpMaxFrames = 32;
constexpr uint32_t kSmpTableCap = 1u << 17;   // entries per table (two tables)
constexpr int kSmpMaxProbe = 64;
constexpr int kSmpMaxMarkers = 2048;
constexpr int kSmpMaxStackBytes = 64 * 1024;
constexpr uint16_t kSmpNone = 0xFFFF;
constexpr int kSmpMaxPhases = 16;
constexpr uint8_t kSmpModUnknown = 0, kSmpModPrimary = 1, kSmpModExe = 2, kSmpModSelf = 3;

enum SmpKind { kSmpGame = 0, kSmpWorker = 1, kSmpOther = 2 };
static const char* const kSmpKindName[3] = { "game", "worker", "other" };
enum SmpFuncFlag : uint8_t { kSmpFlagPlayer = 1, kSmpFlagJob = 2 };

struct SmpKey {
    uint8_t kind, slot, module, callerModule;
    uint16_t hooked, gameFunc, gamePlayerFunc;
    uint16_t phases;      // bit i: phase function i (SetPhase) is on the game thread's hook stack
    uint32_t funcRva, callerRva, gcRva, markerRva;
};
static_assert(sizeof(SmpKey) == 28, "key layout");
struct SmpEntry {
    SmpKey key;
    uint32_t count;
};
struct SmpStats {
    uint64_t ticks, tickTicks, stallTicks, stallMax, frames, overflow;
    uint64_t threadSamples[3], recorded[3], failed[3], noStack[3];
    uint64_t weight[3];   // sum of the stride over recorded samples: ticks represented (x 1000/hz = ms)
    uint32_t maxTargets, maxStride;
};
struct SmpTable {
    SmpEntry* e;
    uint32_t* used;
    uint32_t nUsed;
    SmpStats st;
};
struct SmpModule {
    uintptr_t base, end;
    const RUNTIME_FUNCTION* pdata;
    uint32_t pdataCount;
    uint8_t nameId;
};
struct SmpFrame {
    uintptr_t pc;
    const SmpModule* mod;
    uint32_t funcRva;     // function start (primary entry) or, without .pdata, the pc's own rva
};
struct SmpTarget {
    DWORD tid;
    HANDLE h;
    int kind;
    ThreadState* ts;
    uintptr_t stackLo, stackHi;
    uintptr_t start;
};
struct SmpConfig {
    int hz = 1000;
    bool game = true, workers = true, other = false, all = false;
    int stackBytes = 16384;
    int frames = 16;
    int maxThreads = 64;
    double budgetPct = 1.0;        // per-thread stall budget: each thread is sampled every `stride` ticks so that
                                   // stall-per-sample x per-thread rate stays below this (0 = every tick)
    bool autoDiscover = true;      // tests register targets by hand
    double fillLimit = 0.85;       // table load factor at which new keys go to the overflow counter
};
struct SmpCalib {
    int samples = 0;
    double stallUs = 0, stallMaxUs = 0, postUs = 0, frames = 0;
    double stallP75Us = 0;   // for comparison: the mean includes rare long waits for a descheduled target
};
// Snapshot of one sample taken while the thread was suspended (owner fields copied verbatim).
struct SmpSnap {
    int depth;
    int player;
    uint16_t funcs[kMaxDepth];
};

typedef LONG(NTAPI* SmpNtQit)(HANDLE, int, PVOID, ULONG, PULONG);

// ---- functions that must not contain C++ objects with destructors (SEH) ----
inline bool SmpParseModule(uintptr_t base, uintptr_t* end, const RUNTIME_FUNCTION** pd, uint32_t* cnt) {
    __try {
        const IMAGE_DOS_HEADER* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
        const IMAGE_NT_HEADERS64* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;
        const uint32_t size = nt->OptionalHeader.SizeOfImage;
        *end = base + size;
        *pd = nullptr;
        *cnt = 0;
        if (nt->OptionalHeader.NumberOfRvaAndSizes > IMAGE_DIRECTORY_ENTRY_EXCEPTION) {
            const IMAGE_DATA_DIRECTORY& dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
            if (dd.VirtualAddress && dd.Size && static_cast<uint64_t>(dd.VirtualAddress) + dd.Size <= size) {
                *pd = reinterpret_cast<const RUNTIME_FUNCTION*>(base + dd.VirtualAddress);
                *cnt = dd.Size / sizeof(RUNTIME_FUNCTION);
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline bool SmpReadStackRange(SmpNtQit qit, HANDLE h, uintptr_t* lo, uintptr_t* hi) {
    struct { LONG exitStatus; PVOID teb; PVOID cid[2]; ULONG_PTR aff; LONG prio, basePrio; } tbi{};
    if (!qit || qit(h, 0 /*ThreadBasicInformation*/, &tbi, sizeof tbi, nullptr) < 0 || !tbi.teb) return false;
    __try {
        const NT_TIB* tib = static_cast<const NT_TIB*>(tbi.teb);
        const uintptr_t base = reinterpret_cast<uintptr_t>(tib->StackBase);
        const uintptr_t limit = reinterpret_cast<uintptr_t>(tib->StackLimit);
        const uintptr_t dealloc = *reinterpret_cast<const uintptr_t*>(static_cast<const char*>(tbi.teb) + 0x1478);
        *hi = base;
        *lo = (dealloc && dealloc < limit) ? dealloc : limit;
        return base > *lo;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Calibration / test helpers: spin in a known function until *stop becomes non-zero.
__declspec(noinline) inline uint64_t SmpCalibSpin(volatile long* stop) {
    volatile uint64_t acc[4] = {};
    while (!*stop) {
        for (int i = 0; i < 64; ++i) acc[i & 3] = acc[i & 3] * 6364136223846793005ULL + 1442695040888963407ULL;
    }
    return acc[0] ^ acc[1];
}
inline DWORD WINAPI SmpCalibThread(void* p) {
    SmpCalibSpin(static_cast<volatile long*>(p));
    return 0;
}

class Sampler {
    struct RootSig { uint8_t mod; uint32_t rva; };   // a thread's outermost non-system frame
public:
    typedef void (*LogFn)(const char* fmt, ...);

    Sampler() = default;
    Sampler(const Sampler&) = delete;
    Sampler& operator=(const Sampler&) = delete;

    // Setup (single-threaded, before Start). funcFlags[kMaxFuncs]: kSmpFlagPlayer / kSmpFlagJob.
    // primaryBase/Size = the GameCore image (tests: their own exe).
    bool Init(Profiler* prof, const SmpConfig& cfg, uintptr_t primaryBase, size_t primarySize,
              const uint8_t* funcFlags, LogFn log, const std::wstring& csvPath) {
        prof_ = prof;
        cfg_ = cfg;
        if (cfg_.hz < 10) cfg_.hz = 10;
        if (cfg_.hz > 10000) cfg_.hz = 10000;
        if (cfg_.stackBytes < 0) cfg_.stackBytes = 0;
        if (cfg_.stackBytes > kSmpMaxStackBytes) cfg_.stackBytes = kSmpMaxStackBytes;
        if (cfg_.frames < 1) cfg_.frames = 1;
        if (cfg_.frames > kSmpMaxFrames) cfg_.frames = kSmpMaxFrames;
        if (cfg_.maxThreads < 1) cfg_.maxThreads = 1;
        if (cfg_.maxThreads > kSmpMaxTargets) cfg_.maxThreads = kSmpMaxTargets;
        primaryBase_ = primaryBase;
        primaryEnd_ = primaryBase + primarySize;
        if (funcFlags) memcpy(funcFlags_, funcFlags, sizeof funcFlags_);
        log_ = log;
        csvPath_ = csvPath;
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        freq_ = static_cast<double>(f.QuadPart);
        qit_ = reinterpret_cast<SmpNtQit>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread"));
        exeBase_ = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&SmpCalibSpin), &self);
        selfBase_ = reinterpret_cast<uintptr_t>(self);
        strcpy_s(names_[kSmpModUnknown], "?");
        strcpy_s(names_[kSmpModPrimary], "gamecore");
        strcpy_s(names_[kSmpModExe], "exe");
        strcpy_s(names_[kSmpModSelf], "self");
        nameCount_.store(4);
        limit_ = static_cast<uint32_t>(kSmpTableCap * cfg_.fillLimit);
        for (int i = 0; i < 2; ++i) {
            tables_[i].e = static_cast<SmpEntry*>(VirtualAlloc(nullptr, sizeof(SmpEntry) * kSmpTableCap,
                                                               MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
            tables_[i].used = static_cast<uint32_t*>(VirtualAlloc(nullptr, sizeof(uint32_t) * kSmpTableCap,
                                                                  MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
            if (!tables_[i].e || !tables_[i].used) return false;
            // pre-touch: no demand-zero page faults later (not needed for correctness, cheaper)
            memset(tables_[i].e, 0, sizeof(SmpEntry) * kSmpTableCap);
            memset(tables_[i].used, 0, sizeof(uint32_t) * kSmpTableCap);
            tables_[i].nUsed = 0;
            memset(&tables_[i].st, 0, sizeof(SmpStats));
        }
        stack_ = static_cast<uint8_t*>(VirtualAlloc(nullptr, kSmpMaxStackBytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        ctx_ = static_cast<CONTEXT*>(VirtualAlloc(nullptr, sizeof(CONTEXT) + 64, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        rootBuf_ = static_cast<uint8_t*>(VirtualAlloc(nullptr, kRootBytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!stack_ || !ctx_ || !rootBuf_) return false;
        memset(rootBuf_, 0, kRootBytes);
        memset(stack_, 0, kSmpMaxStackBytes);
        memset(ctx_, 0, sizeof(CONTEXT));
        RefreshModules();
        ok_ = true;
        return true;
    }

    // Markers: GameCore function starts (e.g. job Execute functions). The innermost marker frame
    // on an unwound stack is recorded per sample. Returns false if rva is not a .pdata function
    // start of the primary image (then it is not added).
    bool AddMarker(uint32_t rva) {
        if (nMarkers_ >= kSmpMaxMarkers || !IsPrimaryFunctionStart(rva)) return false;
        int i = nMarkers_++;
        while (i > 0 && markers_[i - 1] > rva) { markers_[i] = markers_[i - 1]; --i; }
        markers_[i] = rva;
        return true;
    }
    int MarkerCount() const { return nMarkers_; }
    // Phase functions: hooked functions whose presence anywhere on the game thread's hook stack is
    // recorded per sample (game_phases column), e.g. AI::GlobalAi::WaitForJobs. Call before Start.
    bool SetPhase(uint16_t func) {
        if (func >= kMaxFuncs || nPhases_ >= kSmpMaxPhases) return false;
        for (int i = 0; i < nPhases_; ++i) if (phaseFunc_[i] == func) return true;
        phaseFunc_[nPhases_] = func;
        phaseBit_[func] = static_cast<uint16_t>(1u << nPhases_);
        ++nPhases_;
        return true;
    }
    bool IsPrimaryFunctionStart(uint32_t rva) const {
        const SmpModule* m = FindModule(primaryBase_ + rva);
        if (!m || m->nameId != kSmpModPrimary) return false;
        const RUNTIME_FUNCTION* rf = FindFunc(m, primaryBase_ + rva);
        return rf && rf->BeginAddress == rva && PrimaryStart(m, rf) == rva;
    }

    bool Start() {
        if (!ok_ || thread_) return false;
        stop_.store(false);
        stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        HMODULE ref = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&SmpCalibSpin), &ref);
        selfRef_ = ref;   // released by the sampler thread itself (FreeLibraryAndExitThread)
        thread_ = CreateThread(nullptr, 256 * 1024, &ThreadProc, this, 0, &threadId_);
        if (!thread_) {
            if (selfRef_ && reinterpret_cast<uintptr_t>(selfRef_) != exeBase_) FreeLibrary(selfRef_);
            selfRef_ = nullptr;
            return false;
        }
        return true;
    }
    // Stops the sampler thread (all targets resumed, nothing suspended afterwards).
    void Stop() {
        if (!thread_) return;
        stop_.store(true);
        SetEvent(stopEvent_);
        const DWORD w = WaitForSingleObject(thread_, 5000);
        if (w != WAIT_OBJECT_0) {
            Log("[AutoCivPerf] sampler: thread did not stop within 5 s (left running, module reference kept)");
            return;
        }
        CloseHandle(thread_);
        thread_ = nullptr;
        CloseHandle(stopEvent_);
        stopEvent_ = nullptr;
        for (int i = 0; i < nTargets_; ++i) CloseHandle(targets_[i].h);
        nTargets_ = 0;
    }
    bool Running() const { return thread_ != nullptr; }
    DWORD ThreadId() const { return threadId_; }

    // ---- flush (any thread, normally the game thread from Profiler::Flush) ----
    static void FlushThunk(void* ctx, int interval, const char* reason, int turn, double wallMs) {
        static_cast<Sampler*>(ctx)->Flush(interval, reason, turn, wallMs);
    }
    int Flush(int interval, const char* reason, int turn, double wallMs) {
        if (!ok_) return 0;
        const int old = cur_.load(std::memory_order_seq_cst);
        cur_.store(old ^ 1, std::memory_order_seq_cst);
        // Wait until a tick that may still be writing the old table has finished. The sampler
        // never waits for this thread, so this cannot deadlock; the timeout only guards against a
        // sampler that died mid-tick.
        const uint32_t s = seq_.load(std::memory_order_seq_cst);
        if (s & 1) {
            const uint64_t t0 = Now();
            while (seq_.load(std::memory_order_seq_cst) == s) {
                if ((Now() - t0) > freq_ * 0.5) { Log("[AutoCivPerf] sampler: flush hand-off timed out"); return 0; }
                SwitchToThread();
            }
        }
        SmpTable& t = tables_[old];
        const std::string& session = prof_->Session();
        std::string out;
        out.reserve(512 + t.nUsed * 120);
        char line[1600];
        int rows = 0;
        for (uint32_t u = 0; u < t.nUsed; ++u) {
            SmpEntry& e = t.e[t.used[u]];
            const SmpKey& k = e.key;
            char fr[16], cr[16], gr[16], mr[16];
            Rva(fr, k.module, k.funcRva, true);
            Rva(cr, k.callerModule, k.callerRva, false);
            Rva(gr, kSmpModPrimary, k.gcRva, false);
            Rva(mr, kSmpModPrimary, k.markerRva, false);
            _snprintf_s(line, _TRUNCATE, "%s,%d,%s,%d,%s,%s,%d,%s,%s,%s,%s,%s,%s,%s,%s,%s,%u\n", session.c_str(),
                        interval, reason, turn, kSmpKindName[k.kind], Label(k.hooked).c_str(), k.slot - 1,
                        Label(k.gameFunc).c_str(), Label(k.gamePlayerFunc).c_str(), Phases(k.phases).c_str(),
                        Name(k.module), fr,
                        (k.callerModule || k.callerRva) ? Name(k.callerModule) : "-", cr, gr, mr, e.count);
            out += line;
            ++rows;
            memset(&e, 0, sizeof e);
        }
        const SmpStats st = t.st;
        t.nUsed = 0;
        memset(&t.st, 0, sizeof t.st);
        FILETIME c, x, k, us;
        uint64_t cpu100ns = 0;
        if (thread_ && GetThreadTimes(thread_, &c, &x, &k, &us))
            cpu100ns = (static_cast<uint64_t>(k.dwHighDateTime) << 32 | k.dwLowDateTime) +
                       (static_cast<uint64_t>(us.dwHighDateTime) << 32 | us.dwLowDateTime);
        const uint64_t cpuDelta = cpu100ns >= lastCpu_ ? cpu100ns - lastCpu_ : 0;
        lastCpu_ = cpu100ns;
        auto meta = [&](const char* kind, const char* name, uint64_t v) {
            _snprintf_s(line, _TRUNCATE, "%s,%d,%s,%d,%s,%s,-1,-,-,-,-,-,-,-,-,-,%llu\n", session.c_str(), interval, reason,
                        turn, kind, name, static_cast<unsigned long long>(v));
            out += line;
            ++rows;
        };
        meta("all", "__hz", static_cast<uint64_t>(cfg_.hz));
        meta("all", "__ticks", st.ticks);
        meta("all", "__wall_ms", static_cast<uint64_t>(wallMs + 0.5));
        meta("all", "__tick_us", static_cast<uint64_t>(Us(st.tickTicks)));
        meta("all", "__stall_us", static_cast<uint64_t>(Us(st.stallTicks)));
        meta("all", "__stall_max_us", static_cast<uint64_t>(Us(st.stallMax)));
        meta("all", "__frames", st.frames);
        meta("all", "__overflow", st.overflow);
        meta("all", "__targets_max", st.maxTargets);
        meta("all", "__stride", st.maxStride ? st.maxStride : 1);
        meta("all", "__sampler_cpu_ms", cpuDelta / 10000);
        for (int kk = 0; kk < 3; ++kk) {
            if (!st.threadSamples[kk] && !st.failed[kk]) continue;
            meta(kSmpKindName[kk], "__thread_samples", st.threadSamples[kk]);
            meta(kSmpKindName[kk], "__recorded", st.recorded[kk]);
            meta(kSmpKindName[kk], "__failed", st.failed[kk]);
            meta(kSmpKindName[kk], "__no_stack", st.noStack[kk]);
            // thread time the recorded samples stand for (each sample = stride/hz s of one thread)
            meta(kSmpKindName[kk], "__sample_ms", static_cast<uint64_t>(st.weight[kk] * 1000.0 / cfg_.hz + 0.5));
        }
        lastFlushText_ = out;
        lastStats_ = st;
        WriteCsv(out);
        const uint64_t ts = st.threadSamples[0] + st.threadSamples[1] + st.threadSamples[2];
        Log("[AutoCivPerf] sampler interval %d: %llu ticks (%.0f Hz achieved), thread-samples game %llu worker %llu "
            "other %llu, failed %llu, suspended %.1f us/sample (max %.0f), tick %.1f us, sampler cpu %llu ms, "
            "overflow %llu, rows %d",
            interval, static_cast<unsigned long long>(st.ticks), wallMs > 0 ? st.ticks * 1000.0 / wallMs : 0.0,
            static_cast<unsigned long long>(st.threadSamples[0]), static_cast<unsigned long long>(st.threadSamples[1]),
            static_cast<unsigned long long>(st.threadSamples[2]),
            static_cast<unsigned long long>(st.failed[0] + st.failed[1] + st.failed[2]),
            ts ? Us(st.stallTicks) / ts : 0.0, Us(st.stallMax), st.ticks ? Us(st.tickTicks) / st.ticks : 0.0,
            static_cast<unsigned long long>(cpuDelta / 10000), static_cast<unsigned long long>(st.overflow), rows);
        return rows;
    }
    static const char* CsvHeader() {
        return "session,interval,reason,turn,thread_kind,hooked_func,player,game_func,game_player_func,game_phases,module,"
               "func_rva,caller_module,caller_rva,gc_func_rva,marker_rva,samples\n";
    }
    const std::string& LastFlushText() const { return lastFlushText_; }
    const SmpStats& LastStats() const { return lastStats_; }

    // ---- targets (sampler thread, or the test thread while the sampler thread is not running) ----
    bool AddTarget(DWORD tid, int kind, const char* why) {
        if (nTargets_ >= cfg_.maxThreads || tid == threadId_ || (tid == GetCurrentThreadId() && Running())) return false;
        for (int i = 0; i < nTargets_; ++i) if (targets_[i].tid == tid) return false;
        HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION | SYNCHRONIZE,
                              FALSE, tid);
        if (!h) return false;
        if (WaitForSingleObject(h, 0) == WAIT_OBJECT_0) {   // exited (a ThreadState outlives its thread)
            CloseHandle(h);
            return false;
        }
        SmpTarget t{};
        t.tid = tid;
        t.h = h;
        t.kind = kind;
        t.ts = FindThreadState(tid);
        SmpReadStackRange(qit_, h, &t.stackLo, &t.stackHi);
        t.start = StartAddress(h);
        // game thread first in the array: its snapshot is the phase context of the other samples
        if (kind == kSmpGame) {
            for (int i = nTargets_; i > 0; --i) targets_[i] = targets_[i - 1];
            targets_[0] = t;
        } else {
            targets_[nTargets_] = t;
        }
        ++nTargets_;
        char where[96];
        Where(t.start, where, sizeof where);
        Log("[AutoCivPerf] sampler: + %s thread %lu (start %s; stack %p..%p) - %s", kSmpKindName[kind], tid, where,
            reinterpret_cast<void*>(t.stackLo), reinterpret_cast<void*>(t.stackHi), why);
        return true;
    }
    int TargetCount() const { return nTargets_; }
    const SmpTarget& Target(int i) const { return targets_[i]; }

    // One sampling pass over all targets (the sampler thread's tick; tests call it directly).
    void Tick() {
        seq_.fetch_add(1, std::memory_order_seq_cst);   // odd: inside a tick
        SmpTable& t = tables_[cur_.load(std::memory_order_seq_cst)];
        const uint64_t t0 = Now();
        ++t.st.ticks;
        if (static_cast<uint32_t>(nTargets_) > t.st.maxTargets) t.st.maxTargets = nTargets_;
        if (static_cast<uint32_t>(stride_) > t.st.maxStride) t.st.maxStride = stride_;
        game_.valid = false;
        const uint64_t ti = tickIndex_++;
        for (int i = 0; i < nTargets_; ++i)    // round robin: thread i on ticks where (tick + i) % stride == 0
            if (stride_ <= 1 || (ti + i) % stride_ == 0) SampleOne(targets_[i], &t, nullptr);
        t.st.tickTicks += Now() - t0;
        seq_.fetch_add(1, std::memory_order_seq_cst);   // even
        ticksTotal_.fetch_add(1, std::memory_order_relaxed);
    }
    uint64_t TicksTotal() const { return ticksTotal_.load(std::memory_order_relaxed); }
    int Stride() const { return stride_; }
    // Ticks between two samples of the same thread so that the per-thread stall stays in budget.
    int StrideFor(double stallUs) const {
        if (cfg_.budgetPct <= 0 || stallUs <= 0) return 1;
        const double perThreadHz = cfg_.budgetPct * 1e4 / stallUs;
        int st = static_cast<int>(cfg_.hz / perThreadHz + 0.999);
        return st < 1 ? 1 : (st > 100 ? 100 : st);
    }

    // Measures the cost of one thread-sample on a dummy thread spinning in SmpCalibSpin (the
    // sampler thread runs it at start-up; tests call it directly). Nothing is recorded.
    SmpCalib Calibrate(int samples) {
        SmpCalib r;
        volatile long stop = 0;
        DWORD tid = 0;
        HANDLE h = CreateThread(nullptr, 0, &SmpCalibThread, const_cast<long*>(&stop), 0, &tid);
        if (!h) return r;
        calibTid_ = tid;
        HANDLE hs = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION | SYNCHRONIZE,
                               FALSE, tid);
        SmpTarget tg{};
        tg.tid = tid;
        tg.h = hs ? hs : h;
        tg.kind = kSmpOther;
        SmpReadStackRange(qit_, tg.h, &tg.stackLo, &tg.stackHi);
        Sleep(5);
        double stall = 0, smax = 0, post = 0, frames = 0;
        int n = 0;
        if (samples > kSmpWin) samples = kSmpWin;
        for (int i = 0; i < samples; ++i) {
            SmpCalib one;
            if (SampleOne(tg, nullptr, &one)) {
                calibBuf_[n] = static_cast<float>(one.stallUs);
                ++n;
                stall += one.stallUs;
                post += one.postUs;
                frames += one.frames;
                if (one.stallUs > smax) smax = one.stallUs;
            }
            Sleep(1);
        }
        InterlockedExchange(const_cast<long*>(&stop), 1);
        WaitForSingleObject(h, 5000);
        if (hs) CloseHandle(hs);
        CloseHandle(h);
        r.samples = n;
        if (n) {
            r.stallUs = stall / n;
            r.stallMaxUs = smax;
            r.stallP75Us = P75(calibBuf_, n);
            r.postUs = post / n;
            r.frames = frames / n;
        }
        return r;
    }
    const SmpCalib& StartupCalibration() const { return calib_; }

    // ---- unwinder (sampler thread only; public for the offline tests) ----
    void RefreshModules() {
        HMODULE* hm = modScratch_;
        DWORD need = 0;
        if (!K32EnumProcessModules(GetCurrentProcess(), hm, sizeof modScratch_, &need)) return;
        int n = static_cast<int>(need / sizeof(HMODULE));
        if (n > kSmpMaxModules) n = kSmpMaxModules;
        int m = 0;
        for (int i = 0; i < n; ++i) {
            const uintptr_t base = reinterpret_cast<uintptr_t>(hm[i]);
            SmpModule mod{};
            mod.base = base;
            if (!SmpParseModule(base, &mod.end, &mod.pdata, &mod.pdataCount)) continue;
            if (base == primaryBase_) {
                mod.nameId = kSmpModPrimary;
                if (primaryEnd_ > base) mod.end = primaryEnd_;
            } else if (base == exeBase_) {
                mod.nameId = kSmpModExe;
            } else if (base == selfBase_) {
                mod.nameId = kSmpModSelf;
            } else {
                wchar_t wn[MAX_PATH] = {};
                char nm[40] = {};
                if (K32GetModuleBaseNameW(GetCurrentProcess(), hm[i], wn, MAX_PATH)) {
                    int j = 0;
                    for (; wn[j] && j < 39; ++j) {
                        wchar_t c = wn[j];
                        if (c >= L'A' && c <= L'Z') c = c - L'A' + L'a';
                        nm[j] = (c > 32 && c < 127 && c != ',' && c != '"') ? static_cast<char>(c) : '_';
                    }
                    nm[j] = 0;
                    char* dot = strrchr(nm, '.');
                    if (dot && _stricmp(dot, ".dll") == 0) *dot = 0;
                } else {
                    strcpy_s(nm, "module");
                }
                mod.nameId = InternName(nm);
            }
            modTmp_[m++] = mod;
        }
        // insertion sort by base (n is small, runs once per refresh)
        for (int i = 1; i < m; ++i) {
            SmpModule v = modTmp_[i];
            int j = i;
            while (j > 0 && modTmp_[j - 1].base > v.base) { modTmp_[j] = modTmp_[j - 1]; --j; }
            modTmp_[j] = v;
        }
        memcpy(mods_, modTmp_, sizeof(SmpModule) * m);
        nMods_ = m;
    }

    const SmpModule* FindModule(uintptr_t pc) const {
        int lo = 0, hi = nMods_;
        while (lo < hi) {
            const int mid = (lo + hi) / 2;
            if (pc < mods_[mid].base) hi = mid;
            else if (pc >= mods_[mid].end) lo = mid + 1;
            else return &mods_[mid];
        }
        return nullptr;
    }
    static const RUNTIME_FUNCTION* FindFunc(const SmpModule* m, uintptr_t pc) {
        if (!m->pdata) return nullptr;
        const uint32_t rva = static_cast<uint32_t>(pc - m->base);
        uint32_t lo = 0, hi = m->pdataCount;
        while (lo < hi) {
            const uint32_t mid = (lo + hi) / 2;
            const RUNTIME_FUNCTION& f = m->pdata[mid];
            if (rva < f.BeginAddress) hi = mid;
            else if (rva >= f.EndAddress) lo = mid + 1;
            else return &f;
        }
        return nullptr;
    }

    // Unwinds a copied stack. ctx = registers captured while the thread was suspended; stack =
    // copy of [ctx.Rsp, ctx.Rsp + copied). Frame 0 is the interrupted pc, then return addresses.
    // Every stack read is translated into the copy and bounds checked; unwinding stops at the end
    // of the copy, at code outside any loaded image (loader stubs, trampolines) or on a malformed
    // step. Reads unwind data and code bytes from the mapped images.
    int Walk(const CONTEXT& ctx, const uint8_t* stack, size_t copied, int maxFrames, SmpFrame* out) const {
        View v{ ctx.Rsp, copied, stack };
        uint64_t r[16];
        memcpy(r, &ctx.Rax, sizeof r);     // CONTEXT keeps Rax..R15 in x64 register-number order
        uint64_t rip = ctx.Rip;
        int n = 0;
        for (;;) {
            const bool first = n == 0;
            const uintptr_t look = first ? rip : rip - 1;
            const SmpModule* m = FindModule(look);
            const RUNTIME_FUNCTION* rf = m ? FindFunc(m, look) : nullptr;
            out[n].pc = rip;
            out[n].mod = m;
            out[n].funcRva = m ? (rf ? PrimaryStart(m, rf) : static_cast<uint32_t>(rip - m->base)) : 0;
            ++n;
            if (n >= maxFrames || !m || (!rf && !first)) break;
            const uint64_t oldRsp = r[4];
            if (!Step(m, rf, r, rip, v)) break;
            if (r[4] <= oldRsp || rip == 0) break;
        }
        return n;
    }

private:
    struct View {
        uintptr_t lo;
        size_t n;
        const uint8_t* buf;
        bool Read(uint64_t a, uint64_t* val) const {
            if (a < lo || n < 8 || a - lo > n - 8) return false;
            memcpy(val, buf + (a - lo), 8);
            return true;
        }
    };
    struct GameCtx {
        bool valid;
        int player;
        uint16_t innermost, playerFunc, phases;
    };

    static DWORD WINAPI ThreadProc(void* p) {
        Sampler* s = static_cast<Sampler*>(p);
        s->Run();
        HMODULE ref = s->selfRef_;
        if (ref && reinterpret_cast<uintptr_t>(ref) != s->exeBase_) FreeLibraryAndExitThread(ref, 0);
        return 0;
    }

    void Run() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
        calib_ = Calibrate(200);
        stride_ = StrideFor(calib_.stallUs);
        const double perThreadHz = static_cast<double>(cfg_.hz) / stride_;
        const double perTick17 = 17 * (calib_.stallUs + calib_.postUs) / stride_;
        Log("[AutoCivPerf] sampler: calibration on a spinning dummy thread (%d samples): suspended %.1f us per "
            "thread-sample (75th percentile %.1f, max %.1f), unwind+record %.1f us, %.1f frames. Tick %d Hz, each "
            "thread every %d tick(s) = %.0f Hz per thread (budget %.1f%% stall): per-thread stall %.2f%% (at the "
            "75th percentile %.2f%%); 1 game + 16 worker threads: %.0f us per tick (%.1f%% of the sampler's time, mostly waiting in "
            "GetThreadContext)",
            calib_.samples, calib_.stallUs, calib_.stallP75Us, calib_.stallMaxUs, calib_.postUs, calib_.frames,
            cfg_.hz, stride_, perThreadHz, cfg_.budgetPct, calib_.stallUs * perThreadHz / 1e4,
            calib_.stallP75Us * perThreadHz / 1e4, perTick17, perTick17 * cfg_.hz / 1e4);
        HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/,
                                              TIMER_ALL_ACCESS);
        if (!timer) Log("[AutoCivPerf] sampler: no high-resolution timer, using Sleep(1) pacing");
        const uint64_t period = static_cast<uint64_t>(freq_ / cfg_.hz);
        uint64_t next = Now();
        uint64_t nextRefresh = 0, nextScan = 0;
        while (!stop_.load()) {
            uint64_t now = Now();
            if (now >= nextRefresh) {
                AdaptStride();
                RefreshTargets(now >= nextScan);
                if (now >= nextScan) nextScan = now + static_cast<uint64_t>(2 * freq_);
                nextRefresh = Now() + static_cast<uint64_t>(freq_);
                now = Now();
            }
            next += period;
            if (next <= now) next = now + 1;
            if (timer) {
                LARGE_INTEGER due;
                const double hns = (next - now) * 1e7 / freq_;
                due.QuadPart = -static_cast<LONGLONG>(hns < 1 ? 1 : hns);
                SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
                HANDLE hs[2] = { timer, stopEvent_ };
                if (WaitForMultipleObjects(2, hs, FALSE, INFINITE) != WAIT_OBJECT_0) break;
            } else {
                if (WaitForSingleObject(stopEvent_, 1) == WAIT_OBJECT_0) break;
            }
            if (stop_.load()) break;
            Tick();
        }
        if (timer) CloseHandle(timer);
    }

    // Re-derives the stride from the stall measured over the last second (game load changes it).
    // The mean is used (conservative: it includes the waits for a target that was not running; the
    // 75th percentile is logged for comparison).
    void AdaptStride() {
        if (winN_ < 50) return;
        const double us = Us(winStall_) / winN_;
        const double p75 = P75(winBuf_, static_cast<int>(winN_ < kSmpWin ? winN_ : kSmpWin));
        winStall_ = 0;
        winN_ = 0;
        const int st = StrideFor(us);
        // hysteresis: move only on a clear change
        if (st > stride_ || st * 4 < stride_ * 3) {
            Log("[AutoCivPerf] sampler: suspended %.1f us per thread-sample over the last second (75th percentile "
                "%.1f) -> each thread every %d tick(s) (%.0f Hz per thread, was every %d)", us, p75, st,
                static_cast<double>(cfg_.hz) / st, stride_);
            stride_ = st;
        }
    }
    static double P75(float* v, int n) {
        if (n <= 0) return 0;
        std::nth_element(v, v + (n * 3) / 4, v + n);
        return v[(n * 3) / 4];
    }

    // Discovery (sampler thread, between ticks: may allocate, lock and log).
    void RefreshTargets(bool scan) {
        RefreshModules();
        if (!cfg_.autoDiscover) return;
        // drop exited threads
        for (int i = 0; i < nTargets_;) {
            if (WaitForSingleObject(targets_[i].h, 0) == WAIT_OBJECT_0) {
                Log("[AutoCivPerf] sampler: - %s thread %lu exited", kSmpKindName[targets_[i].kind], targets_[i].tid);
                CloseHandle(targets_[i].h);
                for (int j = i + 1; j < nTargets_; ++j) targets_[j - 1] = targets_[j];
                --nTargets_;
            } else {
                ++i;
            }
        }
        const DWORD gt = prof_->GameTid();
        for (int i = 0; i < nTargets_; ++i) {
            SmpTarget& t = targets_[i];
            if (!t.ts) t.ts = FindThreadState(t.tid);
            if (t.kind == kSmpGame && t.tid != gt) {
                t.kind = cfg_.other ? kSmpOther : kSmpWorker;   // game thread changed (rare): keep sampling
                Log("[AutoCivPerf] sampler: thread %lu is no longer the game thread", t.tid);
            }
        }
        if (gt && cfg_.game && !HasTarget(gt)) AddTarget(gt, kSmpGame, "game thread (runs Game::Processor::Update)");
        // threads that entered hooked functions
        const int nt = prof_->ThreadCount();
        for (int i = 0; i < nt; ++i) {
            ThreadState* ts = prof_->ThreadAt(i);
            if (!ts || ts->tid == gt || HasTarget(ts->tid)) continue;
            if (RanJob(ts)) {
                if (cfg_.workers && AddTarget(ts->tid, kSmpWorker, "observed in a hooked job Execute")) NoteWorkerStart(ts->tid);
            } else if (cfg_.other) {
                AddTarget(ts->tid, kSmpOther, "entered a hooked function");
            }
        }
        for (int i = 0; i < nTargets_; ++i)
            if (targets_[i].kind == kSmpWorker) NoteWorkerStart(targets_[i].tid);
        // threads that share a worker start address or, for generic CRT/OS entries, a worker's
        // outermost non-system frame (also those that only ran unhooked jobs)
        if (scan && ((cfg_.workers && (nStarts_ > 0 || nRoots_ > 0)) || cfg_.all)) {
            HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
            if (snap != INVALID_HANDLE_VALUE) {
                THREADENTRY32 te;
                te.dwSize = sizeof te;
                const DWORD pid = GetCurrentProcessId();
                for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
                    if (te.th32OwnerProcessID != pid || te.th32ThreadID == threadId_ || te.th32ThreadID == calibTid_ ||
                        HasTarget(te.th32ThreadID))
                        continue;
                    if (nTargets_ >= cfg_.maxThreads) break;
                    HANDLE h = OpenThread(THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID);
                    if (!h) continue;
                    const uintptr_t st = StartAddress(h);
                    CloseHandle(h);
                    bool shared = false;
                    for (int k = 0; k < nStarts_; ++k) if (starts_[k] == st) shared = true;
                    if (shared && cfg_.workers) {
                        AddTarget(te.th32ThreadID, kSmpWorker, "same start address as an observed job worker");
                        continue;
                    }
                    if (cfg_.workers && nRoots_ > 0 && IsGenericStart(st) && !Probed(te.th32ThreadID)) {
                        RootSig r;
                        if (ProbeRoot(te.th32ThreadID, &r)) {
                            bool match = false;
                            for (int k = 0; k < nRoots_; ++k) if (roots_[k].mod == r.mod && roots_[k].rva == r.rva) match = true;
                            if (match) {
                                AddTarget(te.th32ThreadID, kSmpWorker, "same thread entry frame as an observed job worker");
                                continue;
                            }
                        }
                    }
                    if (cfg_.all) AddTarget(te.th32ThreadID, kSmpOther, "SampleThreads=all");
                }
                CloseHandle(snap);
            }
        }
    }
    bool IsSystemModule(const SmpModule* m) const {
        if (!m) return true;
        const char* nm = Name(m->nameId);
        return strncmp(nm, "ucrtbase", 8) == 0 || strncmp(nm, "msvcr", 5) == 0 || strncmp(nm, "msvcp", 5) == 0 ||
               strncmp(nm, "vcruntime", 9) == 0 || strcmp(nm, "kernel32") == 0 || strcmp(nm, "kernelbase") == 0 ||
               strcmp(nm, "ntdll") == 0;
    }
    bool IsGenericStart(uintptr_t st) const { return IsSystemModule(FindModule(st)); }
    bool Probed(DWORD tid) {
        for (int i = 0; i < nProbed_; ++i) if (probed_[i] == tid) return true;
        if (nProbed_ >= 512) nProbed_ = 0;     // thread ids get reused; forget old ones
        probed_[nProbed_++] = tid;
        return false;
    }
    // Outermost frame of a thread that is not in a CRT/OS module (e.g. TBB's worker routine in the
    // exe for _beginthreadex threads, whose start address is ucrtbase's generic thread_start).
    // Same suspension rules as a sample; the stack (up to 256 KB) is unwound after ResumeThread.
    bool ProbeRoot(DWORD tid, RootSig* out) {
        HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tid);
        if (!h) return false;
        uintptr_t lo = 0, hi = 0;
        const bool range = SmpReadStackRange(qit_, h, &lo, &hi);
        CONTEXT* c = ctx_;
        c->ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
        size_t copied = 0;
        bool ok = false;
        if (range && SuspendThread(h) != static_cast<DWORD>(-1)) {
            // ======== suspended: no locks, no heap, no exceptions ========
            if (GetThreadContext(h, c) && c->Rsp >= lo && c->Rsp < hi && hi - c->Rsp <= kRootBytes) {
                SIZE_T got = 0;
                if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(c->Rsp), rootBuf_, hi - c->Rsp, &got))
                    copied = got;
                ok = true;
            }
            ResumeThread(h);
        }
        CloseHandle(h);
        if (!ok || !copied) return false;
        static SmpFrame fr[256];
        int n = 0;
        if (!WalkRootSafe(*c, copied, fr, &n) || n < 2) return false;
        // the walk must have reached the thread's base (ntdll/kernel32 thread start frames)
        if (!fr[n - 1].mod || !IsSystemModule(fr[n - 1].mod)) return false;
        for (int i = n - 1; i >= 0; --i)
            if (fr[i].mod && !IsSystemModule(fr[i].mod)) {
                out->mod = fr[i].mod->nameId;
                out->rva = fr[i].funcRva;
                return true;
            }
        return false;
    }
    bool WalkRootSafe(const CONTEXT& c, size_t copied, SmpFrame* fr, int* n) {
        __try {
            *n = Walk(c, rootBuf_, copied, 256, fr);
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }
    bool HasTarget(DWORD tid) const {
        for (int i = 0; i < nTargets_; ++i) if (targets_[i].tid == tid) return true;
        return false;
    }
    ThreadState* FindThreadState(DWORD tid) const {
        if (!prof_) return nullptr;
        const int nt = prof_->ThreadCount();
        for (int i = 0; i < nt; ++i) {
            ThreadState* ts = prof_->ThreadAt(i);
            if (ts && ts->tid == tid) return ts;
        }
        return nullptr;
    }
    bool RanJob(ThreadState* ts) const {
        const int nf = prof_->FuncCount();
        for (int s = 0; s < kPlayerSlots; ++s) {
            Block* b = ts->blocks[s].load(std::memory_order_acquire);
            if (!b) continue;
            for (int f = 0; f < nf; ++f)
                if ((funcFlags_[f] & kSmpFlagJob) && b->s[f].calls.load(std::memory_order_relaxed) > 0) return true;
        }
        return false;
    }
    uintptr_t StartAddress(HANDLE h) const {
        uintptr_t a = 0;
        if (qit_) qit_(h, 9 /*ThreadQuerySetWin32StartAddress*/, &a, sizeof a, nullptr);
        return a;
    }
    // A start address identifies the job pool only if it is not a generic thread entry of the CRT
    // or the OS (std::thread/_beginthreadex threads all share ucrtbase's entry). For generic entries
    // the worker's outermost non-system frame is used instead (ProbeRoot).
    void NoteWorkerStart(DWORD tid) {
        for (int i = 0; i < nTargets_; ++i) {
            if (targets_[i].tid != tid) continue;
            const uintptr_t st = targets_[i].start;
            if (!st) return;
            for (int k = 0; k < nStarts_; ++k) if (starts_[k] == st) return;
            char where[96];
            Where(st, where, sizeof where);
            if (!IsGenericStart(st)) {
                if (nStarts_ < 16) {
                    starts_[nStarts_++] = st;
                    Log("[AutoCivPerf] sampler: worker start address %s (from thread %lu) - threads with this start "
                        "address are sampled as workers", where, tid);
                }
                return;
            }
            bool known = false;
            for (int k = 0; k < nRejected_; ++k) if (rejected_[k] == st) known = true;
            if (!known && nRejected_ < 16) {
                rejected_[nRejected_++] = st;
                Log("[AutoCivPerf] sampler: worker start address %s is a generic CRT/OS entry - identifying workers by "
                    "their outermost non-system frame instead", where);
            }
            if (Probed(tid)) return;
            RootSig r;
            if (!ProbeRoot(tid, &r)) {
                Log("[AutoCivPerf] sampler: thread %lu: entry frame not found (stack not fully unwound) - retried with "
                    "the next observed worker", tid);
                return;
            }
            for (int k = 0; k < nRoots_; ++k) if (roots_[k].mod == r.mod && roots_[k].rva == r.rva) return;
            if (nRoots_ < 16) {
                roots_[nRoots_++] = r;
                Log("[AutoCivPerf] sampler: worker entry frame %s+0x%x (from thread %lu) - threads with this entry "
                    "frame are sampled as workers", Name(r.mod), r.rva, tid);
            }
            return;
        }
    }

    // ---- the sample ----
    // Returns true if a context was captured. `t` null = do not record (calibration).
    bool SampleOne(const SmpTarget& tg, SmpTable* t, SmpCalib* one) {
        CONTEXT* c = ctx_;
        c->ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
        size_t copied = 0;
        SmpSnap& sn = snap_;
        sn.depth = 0;
        sn.player = -1;
        const uint64_t s0 = Now();
        // ======== target suspended from here: no locks, no heap, no exceptions ========
        if (SuspendThread(tg.h) == static_cast<DWORD>(-1)) {
            if (t) { ++t->st.failed[tg.kind]; ++t->st.threadSamples[tg.kind]; }
            return false;
        }
        const BOOL ok = GetThreadContext(tg.h, c);
        if (ok) {
            if (ThreadState* ts = tg.ts) {
                int d = *reinterpret_cast<volatile int*>(&ts->depth);
                if (d < 0) d = 0;
                if (d > kMaxDepth) d = kMaxDepth;
                for (int i = 0; i < d; ++i) sn.funcs[i] = *reinterpret_cast<volatile uint16_t*>(&ts->stack[i].func);
                sn.depth = d;
                sn.player = *reinterpret_cast<volatile int*>(&ts->player);
            }
            const uintptr_t rsp = c->Rsp;
            uintptr_t hi = 0;
            if (rsp >= tg.stackLo && rsp < tg.stackHi) {
                hi = tg.stackHi;
            } else {
                MEMORY_BASIC_INFORMATION mbi;
                if (VirtualQuery(reinterpret_cast<void*>(rsp), &mbi, sizeof mbi) && mbi.State == MEM_COMMIT &&
                    (mbi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) && !(mbi.Protect & PAGE_GUARD))
                    hi = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
            }
            if (hi > rsp && cfg_.stackBytes > 0) {
                size_t n = hi - rsp;
                if (n > static_cast<size_t>(cfg_.stackBytes)) n = cfg_.stackBytes;
                SIZE_T got = 0;
                if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(rsp), stack_, n, &got) || got)
                    copied = got;
            }
        }
        ResumeThread(tg.h);
        // ======== target running again ========
        const uint64_t s1 = Now();
        const uint64_t stall = s1 - s0;
        winStall_ += stall;
        if (winN_ < kSmpWin) winBuf_[winN_] = static_cast<float>(Us(stall));
        ++winN_;
        if (t) {
            ++t->st.threadSamples[tg.kind];
            t->st.stallTicks += stall;
            if (stall > t->st.stallMax) t->st.stallMax = stall;
            if (!ok) { ++t->st.failed[tg.kind]; return false; }
            if (!copied) ++t->st.noStack[tg.kind];
        }
        if (!ok) return false;
        int nf = 0;
        if (!WalkSafe(*c, copied, &nf)) nf = 0;
        if (nf == 0) {   // walk failed: keep at least the interrupted pc
            frames_[0].pc = c->Rip;
            frames_[0].mod = FindModule(c->Rip);
            frames_[0].funcRva = frames_[0].mod ? static_cast<uint32_t>(c->Rip - frames_[0].mod->base) : 0;
            nf = 1;
        }
        SmpKey k;
        memset(&k, 0, sizeof k);
        k.kind = static_cast<uint8_t>(tg.kind);
        k.hooked = sn.depth > 0 ? sn.funcs[sn.depth - 1] : kSmpNone;
        uint16_t playerFunc = kSmpNone;
        for (int i = sn.depth - 1; i >= 0; --i)
            if (sn.funcs[i] < kMaxFuncs && (funcFlags_[sn.funcs[i]] & kSmpFlagPlayer)) { playerFunc = sn.funcs[i]; break; }
        uint16_t phases = 0;
        for (int i = 0; i < sn.depth; ++i)
            if (sn.funcs[i] < kMaxFuncs) phases |= phaseBit_[sn.funcs[i]];
        int player = sn.player;
        if (tg.kind == kSmpGame) {
            game_.valid = true;
            game_.innermost = k.hooked;
            game_.playerFunc = playerFunc;
            game_.player = player;
            game_.phases = phases;
            k.gameFunc = k.hooked;
            k.gamePlayerFunc = playerFunc;
            k.phases = phases;
        } else {
            if (!game_.valid) ReadGameRacy();
            k.gameFunc = game_.innermost;
            k.gamePlayerFunc = game_.playerFunc;
            k.phases = game_.phases;
            if (player < 0 && prof_ && prof_->WorkerHint()) player = game_.player;
        }
        k.slot = static_cast<uint8_t>((player >= 0 && player < kPlayerSlots - 1) ? player + 1 : 0);
        k.module = frames_[0].mod ? frames_[0].mod->nameId : kSmpModUnknown;
        k.funcRva = frames_[0].funcRva;
        if (nf > 1) {
            k.callerModule = frames_[1].mod ? frames_[1].mod->nameId : kSmpModUnknown;
            k.callerRva = frames_[1].funcRva;
        }
        for (int i = 0; i < nf; ++i)
            if (frames_[i].mod && frames_[i].mod->nameId == kSmpModPrimary) { k.gcRva = frames_[i].funcRva; break; }
        if (nMarkers_)
            for (int i = 0; i < nf; ++i)
                if (frames_[i].mod && frames_[i].mod->nameId == kSmpModPrimary && IsMarker(frames_[i].funcRva)) {
                    k.markerRva = frames_[i].funcRva;
                    break;
                }
        if (t) {
            t->st.frames += nf;
            if (Record(t, k)) {
                ++t->st.recorded[tg.kind];
                t->st.weight[tg.kind] += static_cast<uint64_t>(stride_ > 1 ? stride_ : 1);
            }
        }
        if (one) {
            one->stallUs = Us(stall);
            one->postUs = Us(Now() - s1);
            one->frames = nf;
        }
        return true;
    }
    // Game-thread phase when the game thread is not itself a target (racy read, no suspension).
    void ReadGameRacy() {
        game_.valid = true;
        game_.innermost = kSmpNone;
        game_.playerFunc = kSmpNone;
        game_.phases = 0;
        game_.player = prof_ ? prof_->GamePlayer() : -1;
        ThreadState* gts = prof_ ? FindThreadState(prof_->GameTid()) : nullptr;
        if (!gts) return;
        int d = *reinterpret_cast<volatile int*>(&gts->depth);
        if (d < 0) d = 0;
        if (d > kMaxDepth) d = kMaxDepth;
        if (d > 0) game_.innermost = *reinterpret_cast<volatile uint16_t*>(&gts->stack[d - 1].func);
        for (int i = d - 1; i >= 0; --i) {
            const uint16_t f = *reinterpret_cast<volatile uint16_t*>(&gts->stack[i].func);
            if (f < kMaxFuncs && (funcFlags_[f] & kSmpFlagPlayer)) { game_.playerFunc = f; break; }
        }
        for (int i = 0; i < d; ++i) {
            const uint16_t f = *reinterpret_cast<volatile uint16_t*>(&gts->stack[i].func);
            if (f < kMaxFuncs) game_.phases |= phaseBit_[f];
        }
    }
    bool WalkSafe(const CONTEXT& c, size_t copied, int* nf) {
        __try {
            *nf = Walk(c, stack_, copied, cfg_.frames, frames_);
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {   // module unloaded since the last refresh
            return false;
        }
    }
    bool IsMarker(uint32_t rva) const {
        int lo = 0, hi = nMarkers_;
        while (lo < hi) {
            const int mid = (lo + hi) / 2;
            if (markers_[mid] < rva) lo = mid + 1;
            else if (markers_[mid] > rva) hi = mid;
            else return true;
        }
        return false;
    }
    bool Record(SmpTable* t, const SmpKey& k) {
        uint64_t h = 1469598103934665603ULL;
        const unsigned char* p = reinterpret_cast<const unsigned char*>(&k);
        for (size_t i = 0; i < sizeof k; ++i) { h ^= p[i]; h *= 1099511628211ULL; }
        h ^= h >> 29;
        const uint32_t mask = kSmpTableCap - 1;
        for (int probe = 0; probe < kSmpMaxProbe; ++probe) {
            const uint32_t idx = (static_cast<uint32_t>(h) + probe) & mask;
            SmpEntry& e = t->e[idx];
            if (e.count == 0) {
                if (t->nUsed >= limit_) break;
                e.key = k;
                e.count = 1;
                t->used[t->nUsed++] = idx;
                return true;
            }
            if (memcmp(&e.key, &k, sizeof k) == 0) { ++e.count; return true; }
        }
        ++t->st.overflow;
        return false;
    }

public:
    // test hooks
    void RefreshForTest(bool scan) { RefreshTargets(scan); }
    void SetStackBytesForTest(int n) { cfg_.stackBytes = n < 0 ? 0 : (n > kSmpMaxStackBytes ? kSmpMaxStackBytes : n); }
    void SetFillLimitForTest(uint32_t n) { limit_ = n; }
    bool RecordForTest(const SmpKey& k) {
        SmpTable& t = tables_[cur_.load()];
        return Record(&t, k);
    }

private:
    static int OpSize(int op, int info) {
        switch (op) {
        case 1: return info ? 3 : 2;    // UWOP_ALLOC_LARGE
        case 4: case 6: case 8: return 2;   // SAVE_NONVOL, EPILOG (v2) / SAVE_XMM (v1), SAVE_XMM128
        case 5: case 9: return 3;       // SAVE_NONVOL_FAR, SAVE_XMM128_FAR
        default: return 1;
        }
    }
    static bool InMod(const SmpModule* m, const void* p, size_t len) {
        const uintptr_t a = reinterpret_cast<uintptr_t>(p);
        return a >= m->base && a < m->end && len <= m->end - a;
    }
    const RUNTIME_FUNCTION* Indirect(const SmpModule* m, const RUNTIME_FUNCTION* rf) const {
        for (int k = 0; k < 4 && rf && (rf->UnwindData & 1); ++k) {
            rf = reinterpret_cast<const RUNTIME_FUNCTION*>(m->base + rf->UnwindData - 1);
            if (!InMod(m, rf, sizeof *rf)) return nullptr;
        }
        return rf;
    }
    uint32_t PrimaryStart(const SmpModule* m, const RUNTIME_FUNCTION* rf) const {
        const uint32_t first = rf->BeginAddress;
        for (int k = 0; k < 32; ++k) {
            rf = Indirect(m, rf);
            if (!rf) return first;
            const uint8_t* ui = reinterpret_cast<const uint8_t*>(m->base + rf->UnwindData);
            if (!InMod(m, ui, 4)) return rf->BeginAddress;
            if (!((ui[0] >> 3) & UNW_FLAG_CHAININFO)) return rf->BeginAddress;
            const RUNTIME_FUNCTION* next = reinterpret_cast<const RUNTIME_FUNCTION*>(ui + 4 + ((ui[2] + 1) & ~1) * 2);
            if (!InMod(m, next, sizeof *next)) return rf->BeginAddress;
            rf = next;
        }
        return rf->BeginAddress;
    }
    // x64 epilog recognition and emulation (same rules as RtlVirtualUnwind / Wine).
    static bool InEpilog(const SmpModule* m, const RUNTIME_FUNCTION* rf, uintptr_t pc) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(pc);
        if (!InMod(m, p, 16)) return false;
        if ((p[0] & 0xf8) == 0x48) {
            switch (p[1]) {
            case 0x81: if (p[0] == 0x48 && p[2] == 0xc4) { p += 7; break; } return false;
            case 0x83: if (p[0] == 0x48 && p[2] == 0xc4) { p += 4; break; } return false;
            case 0x8d:
                if (p[0] & 0x06) return false;
                if (((p[2] >> 3) & 7) != 4) return false;
                if ((p[2] & 7) == 4) return false;
                if ((p[2] >> 6) == 1) { p += 4; break; }
                if ((p[2] >> 6) == 2) { p += 7; break; }
                return false;
            }
        }
        for (int guard = 0; guard < 32; ++guard) {
            if (!InMod(m, p, 8)) return false;
            if ((*p & 0xf0) == 0x40) ++p;
            switch (*p) {
            case 0x58: case 0x59: case 0x5a: case 0x5b: case 0x5c: case 0x5d: case 0x5e: case 0x5f:
                ++p;
                continue;
            case 0xc2: case 0xc3:
                return true;
            case 0xe9: {
                int32_t d;
                memcpy(&d, p + 1, 4);
                p += 5 + d;
                const uintptr_t r = reinterpret_cast<uintptr_t>(p) - m->base;
                if (r >= rf->BeginAddress && r < rf->EndAddress) continue;
                return false;
            }
            case 0xeb: {
                p += 2 + static_cast<int8_t>(p[1]);
                const uintptr_t r = reinterpret_cast<uintptr_t>(p) - m->base;
                if (r >= rf->BeginAddress && r < rf->EndAddress) continue;
                return false;
            }
            case 0xf3:
                return p[1] == 0xc3;
            }
            return false;
        }
        return false;
    }
    static bool Epilog(const SmpModule* m, uint64_t r[16], uint64_t& rip, const View& v) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(rip);
        for (int guard = 0; guard < 32; ++guard) {
            if (!InMod(m, p, 8)) return false;
            uint8_t rex = 0;
            if ((*p & 0xf0) == 0x40) rex = *p++ & 0x0f;
            uint64_t val;
            switch (*p) {
            case 0x58: case 0x59: case 0x5a: case 0x5b: case 0x5c: case 0x5d: case 0x5e: case 0x5f:
                if (!v.Read(r[4], &val)) return false;
                r[(*p - 0x58) + (rex & 1) * 8] = val;
                r[4] += 8;
                ++p;
                continue;
            case 0x81: { int32_t d; memcpy(&d, p + 2, 4); r[4] += d; p += 6; continue; }
            case 0x83: r[4] += static_cast<int8_t>(p[2]); p += 3; continue;
            case 0x8d:
                if ((p[1] >> 6) == 1) { r[4] = r[(p[1] & 7) + (rex & 1) * 8] + static_cast<int8_t>(p[2]); p += 3; }
                else { int32_t d; memcpy(&d, p + 2, 4); r[4] = r[(p[1] & 7) + (rex & 1) * 8] + d; p += 6; }
                continue;
            case 0xc2: {
                if (!v.Read(r[4], &val)) return false;
                uint16_t pop;
                memcpy(&pop, p + 1, 2);
                rip = val;
                r[4] += 8 + pop;
                return true;
            }
            case 0xc3: case 0xf3:
                if (!v.Read(r[4], &val)) return false;
                rip = val;
                r[4] += 8;
                return true;
            case 0xe9: { int32_t d; memcpy(&d, p + 1, 4); p += 5 + d; continue; }
            case 0xeb: p += 2 + static_cast<int8_t>(p[1]); continue;
            }
            return false;
        }
        return false;
    }
    // One virtual unwind step (RtlVirtualUnwind semantics, reads translated into the copy).
    bool Step(const SmpModule* m, const RUNTIME_FUNCTION* rf, uint64_t r[16], uint64_t& rip, const View& v) const {
        uint64_t val;
        if (!rf) {   // leaf function without unwind data (frame 0 only): [rsp] = return address
            if (!v.Read(r[4], &val)) return false;
            rip = val;
            r[4] += 8;
            return true;
        }
        const uintptr_t base = m->base;
        uint64_t frame = r[4];
        bool machFrame = false;
        for (int chain = 0; chain < 32; ++chain) {
            rf = Indirect(m, rf);
            if (!rf) return false;
            const uint8_t* ui = reinterpret_cast<const uint8_t*>(base + rf->UnwindData);
            if (!InMod(m, ui, 4)) return false;
            const int ver = ui[0] & 7, flags = ui[0] >> 3, prolog = ui[1], cnt = ui[2];
            const int freg = ui[3] & 15, foff = ui[3] >> 4;
            if (ver != 1 && ver != 2) return false;
            if (!InMod(m, ui, 4 + ((cnt + 1) & ~1) * 2 + sizeof(RUNTIME_FUNCTION))) return false;
            const uint16_t* codes = reinterpret_cast<const uint16_t*>(ui + 4);
            const uintptr_t fbeg = base + rf->BeginAddress;
            uint64_t prologOff;
            if (chain == 0 && rip >= fbeg && rip < fbeg + prolog) {
                prologOff = rip - fbeg;
            } else {
                prologOff = ~0ULL;
                if (chain == 0 && cnt && InEpilog(m, rf, static_cast<uintptr_t>(rip))) return Epilog(m, r, rip, v);
            }
            // Establisher frame (RtlpUnwindPrologue rules): the frame register counts only once the
            // SET_FPREG instruction has executed.
            if (freg) {
                bool established = prologOff == ~0ULL || (flags & UNW_FLAG_CHAININFO) != 0;
                if (!established) {
                    for (int i = 0; i < cnt; i += OpSize((codes[i] >> 8) & 15, codes[i] >> 12))
                        if (((codes[i] >> 8) & 15) == 3) { established = prologOff >= (codes[i] & 0xffu); break; }
                }
                frame = established ? r[freg] - static_cast<uint64_t>(foff) * 16 : r[4];
            } else if (chain == 0) {
                frame = r[4];
            }
            for (int i = 0; i < cnt;) {
                const uint16_t code = codes[i];
                const int off = code & 0xff, op = (code >> 8) & 15, info = code >> 12;
                const int size = OpSize(op, info);
                if (i + size > cnt) return false;
                if (prologOff < static_cast<uint64_t>(off)) { i += size; continue; }
                switch (op) {
                case 0:   // PUSH_NONVOL
                    if (!v.Read(r[4], &val)) return false;
                    r[info] = val;
                    r[4] += 8;
                    break;
                case 1:   // ALLOC_LARGE
                    r[4] += info ? (codes[i + 1] | static_cast<uint32_t>(codes[i + 2]) << 16) : codes[i + 1] * 8u;
                    break;
                case 2:   // ALLOC_SMALL
                    r[4] += (info + 1) * 8;
                    break;
                case 3:   // SET_FPREG
                    r[4] = frame;
                    break;
                case 4:   // SAVE_NONVOL
                    if (!v.Read(frame + codes[i + 1] * 8u, &val)) return false;
                    r[info] = val;
                    break;
                case 5:   // SAVE_NONVOL_FAR
                    if (!v.Read(frame + (codes[i + 1] | static_cast<uint32_t>(codes[i + 2]) << 16), &val)) return false;
                    r[info] = val;
                    break;
                case 10: {   // PUSH_MACHFRAME
                    const uint64_t a = r[4] + (info ? 8 : 0);
                    uint64_t nrip, nrsp;
                    if (!v.Read(a, &nrip) || !v.Read(a + 24, &nrsp)) return false;
                    rip = nrip;
                    r[4] = nrsp;
                    machFrame = true;
                    break;
                }
                default:   // SAVE_XMM128(_FAR), EPILOG: nothing to restore for integer unwinding
                    break;
                }
                i += size;
            }
            if (!(flags & UNW_FLAG_CHAININFO)) break;
            rf = reinterpret_cast<const RUNTIME_FUNCTION*>(codes + ((cnt + 1) & ~1));
        }
        if (!machFrame) {
            if (!v.Read(r[4], &val)) return false;
            rip = val;
            r[4] += 8;
        }
        return true;
    }

    // ---- helpers ----
    double Us(uint64_t ticks) const { return ticks * 1e6 / freq_; }
    uint8_t InternName(const char* nm) {
        const int n = nameCount_.load(std::memory_order_relaxed);
        for (int i = 4; i < n; ++i) if (strcmp(names_[i], nm) == 0) return static_cast<uint8_t>(i);
        if (n >= kSmpMaxNames) return kSmpModUnknown;
        strncpy_s(names_[n], nm, _TRUNCATE);
        nameCount_.store(n + 1, std::memory_order_release);
        return static_cast<uint8_t>(n);
    }
    const char* Name(uint8_t id) const {
        return id < nameCount_.load(std::memory_order_acquire) ? names_[id] : "?";
    }
    std::string Phases(uint16_t m) const {
        if (!m || !prof_) return "-";
        std::string r;
        for (int i = 0; i < nPhases_; ++i)
            if (m & (1u << i)) {
                if (!r.empty()) r += '|';
                r += prof_->Func(phaseFunc_[i]).label;
            }
        return Profiler::Csv(r.c_str());
    }
    std::string Label(uint16_t f) const {
        if (f == kSmpNone || !prof_ || f >= prof_->FuncCount()) return "-";
        return Profiler::Csv(prof_->Func(f).label);
    }
    static void Rva(char* buf, uint8_t mod, uint32_t rva, bool always) {
        if (!always && !rva) strcpy_s(buf, 16, "-");
        else if (mod == kSmpModUnknown && !rva) strcpy_s(buf, 16, "-");
        else sprintf_s(buf, 16, "0x%x", rva);
    }
    void Where(uintptr_t a, char* buf, size_t cap) const {
        const SmpModule* m = FindModule(a);
        if (m) sprintf_s(buf, cap, "%s+0x%llx", Name(m->nameId), static_cast<unsigned long long>(a - m->base));
        else sprintf_s(buf, cap, "%p", reinterpret_cast<void*>(a));
    }
    void Log(const char* fmt, ...) const {
        if (!log_) return;
        char buf[1024];
        va_list ap;
        va_start(ap, fmt);
        _vsnprintf_s(buf, _TRUNCATE, fmt, ap);
        va_end(ap);
        log_("%s", buf);
    }
    void WriteCsv(const std::string& text) const {
        if (csvPath_.empty()) return;
        HANDLE h = CreateFileW(csvPath_.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return;
        LARGE_INTEGER size{};
        DWORD w = 0;
        if (GetFileSizeEx(h, &size) && size.QuadPart == 0) WriteFile(h, CsvHeader(), static_cast<DWORD>(strlen(CsvHeader())), &w, nullptr);
        WriteFile(h, text.data(), static_cast<DWORD>(text.size()), &w, nullptr);
        CloseHandle(h);
    }

    // configuration / identity
    Profiler* prof_ = nullptr;
    SmpConfig cfg_;
    bool ok_ = false;
    double freq_ = 1;
    uintptr_t primaryBase_ = 0, primaryEnd_ = 0, exeBase_ = 0, selfBase_ = 0;
    uint8_t funcFlags_[kMaxFuncs] = {};
    uint16_t phaseBit_[kMaxFuncs] = {};
    uint16_t phaseFunc_[kSmpMaxPhases] = {};
    int nPhases_ = 0;
    LogFn log_ = nullptr;
    std::wstring csvPath_;
    SmpNtQit qit_ = nullptr;
    // thread
    HANDLE thread_ = nullptr;
    HANDLE stopEvent_ = nullptr;
    DWORD threadId_ = 0;
    DWORD calibTid_ = 0;
    HMODULE selfRef_ = nullptr;
    std::atomic<bool> stop_{false};
    SmpCalib calib_;
    // targets and discovery (sampler thread)
    SmpTarget targets_[kSmpMaxTargets] = {};
    int nTargets_ = 0;
    uintptr_t starts_[16] = {};
    int nStarts_ = 0;
    uintptr_t rejected_[16] = {};
    int nRejected_ = 0;
    int stride_ = 1;
    uint64_t tickIndex_ = 0;
    uint64_t winStall_ = 0, winN_ = 0;
    static constexpr int kSmpWin = 1024;
    float winBuf_[kSmpWin] = {};
    float calibBuf_[kSmpWin] = {};
    RootSig roots_[16] = {};
    int nRoots_ = 0;
    DWORD probed_[512] = {};
    int nProbed_ = 0;
    uint8_t* rootBuf_ = nullptr;
    static constexpr size_t kRootBytes = 256 * 1024;
    // modules (sampler thread)
    SmpModule mods_[kSmpMaxModules] = {};
    SmpModule modTmp_[kSmpMaxModules] = {};
    HMODULE modScratch_[kSmpMaxModules] = {};
    int nMods_ = 0;
    char names_[kSmpMaxNames][40] = {};
    std::atomic<int> nameCount_{0};
    uint32_t markers_[kSmpMaxMarkers] = {};
    int nMarkers_ = 0;
    // per-sample scratch (preallocated; touched while a target is suspended)
    CONTEXT* ctx_ = nullptr;
    uint8_t* stack_ = nullptr;
    SmpSnap snap_ = {};
    SmpFrame frames_[kSmpMaxFrames] = {};
    GameCtx game_ = {};
    // tables and hand-off
    SmpTable tables_[2] = {};
    std::atomic<int> cur_{0};
    std::atomic<uint32_t> seq_{0};
    std::atomic<uint64_t> ticksTotal_{0};
    uint32_t limit_ = 0;
    uint64_t lastCpu_ = 0;
    std::string lastFlushText_;
    SmpStats lastStats_ = {};
};

}  // namespace acp
