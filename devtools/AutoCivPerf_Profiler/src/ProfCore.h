// AutoCivPerf_Profiler core: thread-safe inclusive wall-time accounting, independent of the
// loader and of the game (the offline tests use it directly).
//
// Accounting rules (also written into the CSV header comment of the log):
//   * every hooked call increments `calls` (recursive/re-entrant calls included);
//   * `incl` time is recorded only for the OUTERMOST active frame of a function on a thread, so
//     recursion/re-entrancy never double counts. Re-entrant calls are counted in `nested_calls`;
//   * the time of a frame is attributed to the player context active when the frame was ENTERED
//     and to the interval in which the frame EXITED;
//   * each thread writes only its own counters (relaxed atomics, no locks on the hot path); the
//     flusher reads them and reports deltas against its own snapshot. `max_ms` is best effort for
//     frames that end on another thread exactly while a flush runs.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace acp {

constexpr int kMaxFuncs = 512;
constexpr int kPlayerSlots = 65;     // slot 0 = player unknown, slot p+1 = player p (0..63)
constexpr int kMaxThreads = 256;
constexpr int kMaxDepth = 128;
constexpr int kNameLen = 64;
constexpr int kNameTable = 1024;     // open-addressing table for dynamic (Lua event) names

enum ThreadKind { kThreadGame = 0, kThreadWorker = 1, kThreadUnknown = 2 };
static const char* const kThreadKindName[3] = { "game", "worker", "unknown" };

inline uint64_t Now() {
    LARGE_INTEGER v;
    QueryPerformanceCounter(&v);
    return static_cast<uint64_t>(v.QuadPart);
}

struct Slot {
    std::atomic<uint64_t> calls{0};
    std::atomic<uint64_t> nested{0};
    std::atomic<uint64_t> ticks{0};
    std::atomic<uint64_t> maxv[2]{};
    std::atomic<uint32_t> maxEpoch[2]{};
};
struct Block {
    Slot s[kMaxFuncs];
};
struct SnapSlot {
    uint64_t calls, nested, ticks;
};
struct SnapBlock {
    SnapSlot s[kMaxFuncs];
};

struct Frame {
    uint16_t func;
    uint8_t outer;
    uint8_t slot;
    uint64_t start;
};

struct ThreadState {
    DWORD tid = 0;
    std::atomic<Block*> blocks[kPlayerSlots]{};
    std::atomic<uint64_t> dropped{0};      // frames dropped (stack overflow) or healed
    // owner thread only
    int depth = 0;
    int player = -1;
    uint16_t active[kMaxFuncs]{};
    Frame stack[kMaxDepth]{};
    // flusher only
    SnapBlock* snap[kPlayerSlots]{};
    uint64_t snapDropped = 0;
};

struct FuncInfo {
    char label[96];
    char group[16];
    int mode;      // 0 timed, 1 count
};

struct Calibration {
    double timedNs = 0;   // cost of one timed wrapper (enter+exit, two QPC) on top of the call
    double countNs = 0;   // cost of one count-only wrapper
    double qpcNs = 0;     // one QueryPerformanceCounter
};

class Profiler {
public:
    Profiler() {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        freq_ = static_cast<double>(f.QuadPart);
        InitializeSRWLock(&lock_);
        lastFlush_ = Now();
        funcs_.resize(kMaxFuncs);
    }
    Profiler(const Profiler&) = delete;
    Profiler& operator=(const Profiler&) = delete;
    // Thread states are intentionally leaked by the plugin (see report: never freed while hooks may
    // still run). Tests may call Destroy() when no thread uses the instance any more.
    void Destroy() {
        for (int i = 0; i < threadCount_.load(); ++i) {
            ThreadState* ts = threads_[i].load();
            if (!ts) continue;
            for (int s = 0; s < kPlayerSlots; ++s) { delete ts->blocks[s].load(); delete ts->snap[s]; }
            delete ts;
            threads_[i].store(nullptr);
        }
        threadCount_.store(0);
    }

    // ---- setup (single-threaded, before hooks go live) ----
    int RegisterFunc(const char* label, const char* group, int mode) {
        int id = nextFunc_.fetch_add(1);
        if (id >= kMaxFuncs) { nextFunc_.store(kMaxFuncs); return -1; }
        SetFunc(id, label, group, mode);
        return id;
    }
    void SetStaticCount(int n) { if (nextFunc_.load() < n) nextFunc_.store(n); }
    void SetFunc(int id, const char* label, const char* group, int mode) {
        FuncInfo& f = funcs_[id];
        strncpy_s(f.label, label, _TRUNCATE);
        strncpy_s(f.group, group, _TRUNCATE);
        f.mode = mode;
    }
    void SetOutput(const std::wstring& csvPath, const std::string& session) {
        csvPath_ = csvPath;
        session_ = session;
    }
    void SetWorkerPlayerHint(bool on) { workerHint_ = on; }
    void SetCalibration(const Calibration& c) { calib_ = c; }
    const Calibration& GetCalibration() const { return calib_; }
    // Lua-name "other" buckets used when the dynamic table is full.
    void InitLuaBuckets() {
        luaOther_[0] = RegisterFunc("Lua::CallHook:<other>", "lua", 0);
        luaOther_[1] = RegisterFunc("Lua::SendLuaEvent:<other>", "lua", 0);
    }

    // ---- game thread identity / player context ----
    void NoteGameThread() {
        DWORD t = GetCurrentThreadId();
        if (gameTid_.load(std::memory_order_relaxed) != t) gameTid_.store(t, std::memory_order_relaxed);
    }
    DWORD GameTid() const { return gameTid_.load(std::memory_order_relaxed); }

    ThreadState* TS() {
        if (t_owner == this) return t_ts;
        return TSSlow();
    }

    int SetPlayer(ThreadState* ts, int player) {
        int prev = ts->player;
        ts->player = player;
        if (ts->tid == gameTid_.load(std::memory_order_relaxed))
            gamePlayer_.store(player, std::memory_order_relaxed);
        return prev;
    }

    // ---- hot path ----
    void Count(int func) {
        if (func < 0) return;
        ThreadState* ts = TS();
        Slot& s = SlotFor(ts, CurrentSlot(ts), func);
        Inc(s.calls);
    }

    // Returns the frame index (to pass to Exit) or -1.
    int Enter(ThreadState* ts, int func) {
        if (func < 0) return -1;
        const int slot = CurrentSlot(ts);
        Slot& s = SlotFor(ts, slot, func);
        Inc(s.calls);
        if (ts->depth >= kMaxDepth) {
            Inc(ts->dropped);
            return -1;
        }
        // The frame is written before the depth is published: the sampler reads depth and
        // stack[depth-1].func while this thread is suspended (program order is what counts there,
        // so a compiler barrier is enough; it costs nothing at run time).
        const int idx = ts->depth;
        Frame& f = ts->stack[idx];
        f.func = static_cast<uint16_t>(func);
        f.slot = static_cast<uint8_t>(slot);
        std::atomic_signal_fence(std::memory_order_seq_cst);
        ts->depth = idx + 1;
        if (ts->active[func]++ == 0) {
            f.outer = 1;
            f.start = Now();
        } else {
            f.outer = 0;
            Inc(s.nested);
        }
        return idx;
    }

    // Returns true when this was the outermost frame of the function on this thread.
    bool Exit(ThreadState* ts, int idx) {
        if (idx < 0) return false;
        const uint64_t now = Now();
        // Heal frames above idx that never exited (longjmp across a detour). Their time is lost.
        while (ts->depth > idx + 1) {
            Frame& g = ts->stack[--ts->depth];
            if (ts->active[g.func] > 0) --ts->active[g.func];
            Inc(ts->dropped);
        }
        if (ts->depth != idx + 1) return false;    // already healed away by an outer frame
        ts->depth = idx;
        Frame& f = ts->stack[idx];
        if (ts->active[f.func] > 0) --ts->active[f.func];
        if (!f.outer) return false;
        const uint64_t d = now - f.start;
        Slot& s = SlotFor(ts, f.slot, f.func);
        s.ticks.store(s.ticks.load(std::memory_order_relaxed) + d, std::memory_order_relaxed);
        const uint32_t e = epoch_.load(std::memory_order_relaxed);
        const int b = e & 1;
        if (s.maxEpoch[b].load(std::memory_order_relaxed) != e) {
            s.maxv[b].store(d, std::memory_order_relaxed);
            s.maxEpoch[b].store(e, std::memory_order_release);
        } else if (d > s.maxv[b].load(std::memory_order_relaxed)) {
            s.maxv[b].store(d, std::memory_order_relaxed);
        }
        return true;
    }

    // Interns a dynamic Lua event name; kind 0 = CallHook, 1 = SendLuaEvent. `name` must already
    // be a safe local copy (the plugin copies it under SEH).
    int InternLua(int kind, const char* name) {
        uint64_t h = 1469598103934665603ULL ^ static_cast<uint64_t>(kind + 1);
        for (const char* p = name; *p; ++p) { h ^= static_cast<unsigned char>(*p); h *= 1099511628211ULL; }
        if (h == 0) h = 1;
        unsigned idx = static_cast<unsigned>(h) & (kNameTable - 1);
        for (int probe = 0; probe < kNameTable; ++probe) {
            NameEntry& e = names_[(idx + probe) & (kNameTable - 1)];
            const uint64_t eh = e.hash.load(std::memory_order_acquire);
            if (eh == 0) break;
            if (eh == h && e.kind == kind && strcmp(e.name, name) == 0) return e.id;
        }
        // slow path: insert under the lock
        AcquireSRWLockExclusive(&lock_);
        int result = -1;
        for (int probe = 0; probe < kNameTable; ++probe) {
            NameEntry& e = names_[(idx + probe) & (kNameTable - 1)];
            const uint64_t eh = e.hash.load(std::memory_order_relaxed);
            if (eh == h && e.kind == kind && strcmp(e.name, name) == 0) { result = e.id; break; }
            if (eh == 0) {
                char label[96];
                _snprintf_s(label, _TRUNCATE, "%s:%s", kind == 0 ? "Lua::CallHook" : "Lua::SendLuaEvent", name);
                const int id = RegisterFunc(label, "lua", 0);
                if (id < 0) break;
                strncpy_s(e.name, name, _TRUNCATE);
                e.kind = kind;
                e.id = id;
                e.hash.store(h, std::memory_order_release);
                result = id;
                break;
            }
        }
        ReleaseSRWLockExclusive(&lock_);
        return result >= 0 ? result : luaOther_[kind & 1];
    }

    // ---- flush (one thread at a time; normally the game thread with no open game frames) ----
    // Returns the number of data rows written (meta rows included).
    int Flush(int turn, const char* reason) {
        AcquireSRWLockExclusive(&flushLock_);
        const uint32_t oldEpoch = epoch_.fetch_add(1, std::memory_order_acq_rel);
        const uint64_t now = Now();
        const uint64_t wall = now - lastFlush_;
        lastFlush_ = now;
        const int nf = (std::min)(nextFunc_.load(), kMaxFuncs);
        const DWORD gtid = gameTid_.load();
        agg_.clear();
        if (aggIndex_.size() != static_cast<size_t>(3 * kPlayerSlots * kMaxFuncs))
            aggIndex_.assign(3 * kPlayerSlots * kMaxFuncs, -1);
        uint64_t droppedDelta = 0, totalTimedCalls = 0, totalCountCalls = 0;
        const int nt = threadCount_.load(std::memory_order_acquire);
        for (int i = 0; i < nt; ++i) {
            ThreadState* ts = threads_[i].load(std::memory_order_acquire);
            if (!ts) continue;
            const int kind = gtid == 0 ? kThreadUnknown : (ts->tid == gtid ? kThreadGame : kThreadWorker);
            const uint64_t dr = ts->dropped.load(std::memory_order_relaxed);
            droppedDelta += dr - ts->snapDropped;
            ts->snapDropped = dr;
            for (int sl = 0; sl < kPlayerSlots; ++sl) {
                Block* b = ts->blocks[sl].load(std::memory_order_acquire);
                if (!b) continue;
                if (!ts->snap[sl]) ts->snap[sl] = new SnapBlock();   // zero-initialised
                SnapBlock* sb = ts->snap[sl];
                for (int f = 0; f < nf; ++f) {
                    Slot& s = b->s[f];
                    const uint64_t c = s.calls.load(std::memory_order_relaxed);
                    const uint64_t t = s.ticks.load(std::memory_order_relaxed);
                    SnapSlot& o = sb->s[f];
                    if (c == o.calls && t == o.ticks) continue;
                    const uint64_t n = s.nested.load(std::memory_order_relaxed);
                    uint64_t mx = 0;
                    const int bb = oldEpoch & 1;
                    if (s.maxEpoch[bb].load(std::memory_order_acquire) == oldEpoch)
                        mx = s.maxv[bb].load(std::memory_order_relaxed);
                    const int key = (kind * kPlayerSlots + sl) * kMaxFuncs + f;
                    int ai = aggIndex_[key];
                    if (ai < 0) {
                        ai = static_cast<int>(agg_.size());
                        aggIndex_[key] = ai;
                        agg_.push_back(Agg{ kind, sl, f, 0, 0, 0, 0 });
                    }
                    Agg& a = agg_[ai];
                    a.calls += c - o.calls;
                    a.nested += n - o.nested;
                    a.ticks += t - o.ticks;
                    if (mx > a.maxTicks) a.maxTicks = mx;
                    if (funcs_[f].mode == 1) totalCountCalls += c - o.calls; else totalTimedCalls += c - o.calls;
                    o.calls = c; o.nested = n; o.ticks = t;
                }
            }
        }
        ++interval_;
        std::string out;
        out.reserve(256 + agg_.size() * 96);
        char line[512];
        int rows = 0;
        for (const Agg& a : agg_) {
            aggIndex_[(a.kind * kPlayerSlots + a.slot) * kMaxFuncs + a.func] = -1;
            const FuncInfo& fi = funcs_[a.func];
            _snprintf_s(line, _TRUNCATE, "%s,%d,%s,%d,%d,%s,%s,%s,%s,%llu,%llu,%.3f,%.3f\n",
                        session_.c_str(), interval_, reason, turn, a.slot - 1, kThreadKindName[a.kind],
                        Csv(fi.label).c_str(), fi.group, fi.mode == 1 ? "count" : "timed",
                        static_cast<unsigned long long>(a.calls), static_cast<unsigned long long>(a.nested),
                        fi.mode == 1 ? 0.0 : Ms(a.ticks), fi.mode == 1 ? 0.0 : Ms(a.maxTicks));
            out += line;
            ++rows;
        }
        const double overheadMs = (totalTimedCalls * calib_.timedNs + totalCountCalls * calib_.countNs) / 1e6;
        _snprintf_s(line, _TRUNCATE, "%s,%d,%s,%d,-1,game,__interval_wall,meta,timed,1,0,%.3f,%.3f\n",
                    session_.c_str(), interval_, reason, turn, Ms(wall), Ms(wall));
        out += line;
        _snprintf_s(line, _TRUNCATE, "%s,%d,%s,%d,-1,all,__overhead_est,meta,timed,%llu,0,%.3f,0.000\n",
                    session_.c_str(), interval_, reason, turn,
                    static_cast<unsigned long long>(totalTimedCalls + totalCountCalls), overheadMs);
        out += line;
        _snprintf_s(line, _TRUNCATE, "%s,%d,%s,%d,-1,all,__dropped_frames,meta,count,%llu,0,0.000,0.000\n",
                    session_.c_str(), interval_, reason, turn, static_cast<unsigned long long>(droppedDelta));
        out += line;
        rows += 3;
        lastFlushText_ = out;
        WriteCsv(out);
        if (flushListener_) flushListener_(flushListenerCtx_, interval_, reason, turn, Ms(wall));
        ReleaseSRWLockExclusive(&flushLock_);
        return rows;
    }

    // Called at the end of every Flush (same thread, same interval number), e.g. by the sampler.
    typedef void (*FlushListener)(void* ctx, int interval, const char* reason, int turn, double wallMs);
    void SetFlushListener(FlushListener fn, void* ctx) { flushListenerCtx_ = ctx; flushListener_ = fn; }

    // ---- read-only access for the sampler (lock-free; thread states are never freed) ----
    int ThreadCount() const { return threadCount_.load(std::memory_order_acquire); }
    ThreadState* ThreadAt(int i) const { return threads_[i].load(std::memory_order_acquire); }
    int GamePlayer() const { return gamePlayer_.load(std::memory_order_relaxed); }
    bool WorkerHint() const { return workerHint_; }
    const std::string& Session() const { return session_; }

    const std::string& LastFlushText() const { return lastFlushText_; }
    int Interval() const { return interval_; }
    int FuncCount() const { return (std::min)(nextFunc_.load(), kMaxFuncs); }
    const FuncInfo& Func(int id) const { return funcs_[id]; }
    double Ms(uint64_t ticks) const { return static_cast<double>(ticks) * 1000.0 / freq_; }
    double Freq() const { return freq_; }

    static const char* CsvHeader() {
        return "session,interval,reason,turn,player,thread_kind,func,group,mode,calls,nested_calls,incl_ms,max_ms\n";
    }

private:
    struct NameEntry {
        std::atomic<uint64_t> hash{0};
        int kind = 0;
        int id = -1;
        char name[kNameLen]{};
    };
    struct Agg {
        int kind, slot, func;
        uint64_t calls, nested, ticks, maxTicks;
    };

    static void Inc(std::atomic<uint64_t>& v) {
        v.store(v.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
    }

    int CurrentSlot(ThreadState* ts) const {
        int p = ts->player;
        if (p < 0 && workerHint_ && ts->tid != gameTid_.load(std::memory_order_relaxed))
            p = gamePlayer_.load(std::memory_order_relaxed);
        return (p >= 0 && p < kPlayerSlots - 1) ? p + 1 : 0;
    }

    static Slot& SlotFor(ThreadState* ts, int slot, int func) {
        Block* b = ts->blocks[slot].load(std::memory_order_relaxed);
        if (!b) {
            b = new Block();
            ts->blocks[slot].store(b, std::memory_order_release);
        }
        return b->s[func];
    }

    ThreadState* TSSlow() {
        const DWORD tid = GetCurrentThreadId();
        const int n = threadCount_.load(std::memory_order_acquire);
        for (int i = 0; i < n; ++i) {
            ThreadState* ts = threads_[i].load(std::memory_order_acquire);
            if (ts && ts->tid == tid) { t_owner = this; t_ts = ts; return ts; }
        }
        ThreadState* ts = new ThreadState();
        ts->tid = tid;
        AcquireSRWLockExclusive(&lock_);
        const int i = threadCount_.load(std::memory_order_relaxed);
        if (i < kMaxThreads) {
            threads_[i].store(ts, std::memory_order_release);
            threadCount_.store(i + 1, std::memory_order_release);
        } else {
            // Table full: the thread still works but its data is never flushed.
            overflowThreads_.fetch_add(1);
        }
        ReleaseSRWLockExclusive(&lock_);
        t_owner = this;
        t_ts = ts;
        return ts;
    }

public:
    static std::string Csv(const char* s) {
        bool quote = false;
        for (const char* p = s; *p; ++p) if (*p == ',' || *p == '"' || *p == '\n' || *p == '\r') quote = true;
        if (!quote) return s;
        std::string o = "\"";
        for (const char* p = s; *p; ++p) {
            if (*p == '"') o += "\"\"";
            else if (*p == '\n' || *p == '\r') o += ' ';
            else o += *p;
        }
        o += '"';
        return o;
    }

private:
    void WriteCsv(const std::string& text) {
        if (csvPath_.empty()) return;
        HANDLE h = CreateFileW(csvPath_.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return;
        LARGE_INTEGER size{};
        DWORD w = 0;
        if (GetFileSizeEx(h, &size) && size.QuadPart == 0) {
            const char* hdr = CsvHeader();
            WriteFile(h, hdr, static_cast<DWORD>(strlen(hdr)), &w, nullptr);
        }
        WriteFile(h, text.data(), static_cast<DWORD>(text.size()), &w, nullptr);
        CloseHandle(h);
    }

    static inline thread_local const Profiler* t_owner = nullptr;
    static inline thread_local ThreadState* t_ts = nullptr;

    double freq_ = 1;
    SRWLOCK lock_;
    SRWLOCK flushLock_ = SRWLOCK_INIT;
    std::atomic<ThreadState*> threads_[kMaxThreads]{};
    std::atomic<int> threadCount_{0};
    std::atomic<int> overflowThreads_{0};
    std::atomic<int> nextFunc_{0};
    std::atomic<uint32_t> epoch_{1};
    std::atomic<DWORD> gameTid_{0};
    std::atomic<int> gamePlayer_{-1};
    bool workerHint_ = true;
    std::vector<FuncInfo> funcs_;
    NameEntry names_[kNameTable];
    int luaOther_[2] = { -1, -1 };
    uint64_t lastFlush_ = 0;
    int interval_ = 0;
    std::vector<Agg> agg_;
    std::vector<int> aggIndex_;
    std::wstring csvPath_;
    std::string session_ = "test";
    std::string lastFlushText_;
    Calibration calib_;
    FlushListener flushListener_ = nullptr;
    void* flushListenerCtx_ = nullptr;
};

// RAII frame; safe when ts or idx is invalid.
class ScopedFrame {
public:
    ScopedFrame(Profiler* p, ThreadState* ts, int func) : p_(p), ts_(ts), idx_(p->Enter(ts, func)) {}
    ~ScopedFrame() { Close(); }
    bool Close() {
        if (closed_) return outer_;
        closed_ = true;
        outer_ = p_->Exit(ts_, idx_);
        return outer_;
    }
    ScopedFrame(const ScopedFrame&) = delete;
    ScopedFrame& operator=(const ScopedFrame&) = delete;
private:
    Profiler* p_;
    ThreadState* ts_;
    int idx_;
    bool closed_ = false;
    bool outer_ = false;
};

class ScopedPlayer {
public:
    ScopedPlayer(Profiler* p, ThreadState* ts, int player) : p_(p), ts_(ts), prev_(p->SetPlayer(ts, player)) {}
    ~ScopedPlayer() { p_->SetPlayer(ts_, prev_); }
    ScopedPlayer(const ScopedPlayer&) = delete;
    ScopedPlayer& operator=(const ScopedPlayer&) = delete;
private:
    Profiler* p_;
    ThreadState* ts_;
    int prev_;
};

}  // namespace acp
