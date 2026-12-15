// Game-independent parts of Civ6Perf_GameCore: ini parsing, entry-byte classification, per-turn
// accounting and the plugin log file. No game memory is touched here; the offline tests use it as is.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <climits>
#include <intrin.h>
#include <string>
#include <vector>

namespace aggr {

// ---------------- configuration ----------------
struct Config {
    bool skipHumanGreatWorks = true;     // SkipHumanGreatWorks (default ON)
    bool fastPlotChanged = true;         // FastPlotChangedRequirement (default ON, result-identical)
    long long verifyPlotChanged = 0;     // VerifyPlotChanged: first N filtered calls also run the original
    bool fileFound = false;
    std::vector<std::string> warnings;   // unknown keys / unreadable values (logged at load)
};

inline std::string Trim(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
    return s.substr(b, e - b);
}
inline std::string Lower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}
// 1/0, true/false, on/off, yes/no (case-insensitive). Returns false if the text is none of these.
inline bool ParseBool(const std::string& text, bool* out) {
    const std::string v = Lower(Trim(text));
    if (v == "1" || v == "true" || v == "on" || v == "yes") { *out = true; return true; }
    if (v == "0" || v == "false" || v == "off" || v == "no") { *out = false; return true; }
    return false;
}

// Non-negative decimal integer (at most 1e15). Returns false otherwise.
inline bool ParseCount(const std::string& text, long long* out) {
    const std::string v = Trim(text);
    if (v.empty() || v.size() > 15) return false;
    long long n = 0;
    for (char ch : v) {
        if (ch < '0' || ch > '9') return false;
        n = n * 10 + (ch - '0');
    }
    *out = n;
    return true;
}

// Parses the ini text (UTF-8, optional BOM). Sections are accepted but not required; ';' and '#'
// start comment lines; a value may be followed by ';' comment. Unknown keys and bad values keep the
// default and add a warning.
inline Config ParseConfig(const std::string& rawText) {
    Config c;
    std::string text = rawText;
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF)
        text.erase(0, 3);
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        const std::string line = Trim(text.substr(pos, nl - pos));
        pos = nl + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            c.warnings.push_back("ignored line without '=': " + line);
            continue;
        }
        const std::string key = Lower(Trim(line.substr(0, eq)));
        std::string val = line.substr(eq + 1);
        const size_t sc = val.find(';');
        if (sc != std::string::npos) val = val.substr(0, sc);
        bool* slot = nullptr;
        long long* count = nullptr;
        if (key == "skiphumangreatworks") slot = &c.skipHumanGreatWorks;
        else if (key == "fastplotchangedrequirement") slot = &c.fastPlotChanged;
        else if (key == "verifyplotchanged") count = &c.verifyPlotChanged;
        if (count) {
            long long n = 0;
            if (ParseCount(val, &n)) *count = n;
            else c.warnings.push_back("bad value for " + Trim(line.substr(0, eq)) + " (use a count >= 0), default kept: " + Trim(val));
            continue;
        }
        if (!slot) {
            c.warnings.push_back("unknown key: " + Trim(line.substr(0, eq)));
            continue;
        }
        bool b = false;
        if (ParseBool(val, &b)) *slot = b;
        else c.warnings.push_back("bad value for " + Trim(line.substr(0, eq)) + " (use 1 or 0), default kept: " + Trim(val));
    }
    return c;
}

// Reads a UTF-8 or UTF-16LE (BOM) file. Returns false if it cannot be opened.
inline bool ReadTextFile(const std::wstring& path, std::string* out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    std::string data;
    char buf[4096];
    DWORD got = 0;
    while (ReadFile(h, buf, sizeof buf, &got, nullptr) && got > 0) {
        data.append(buf, got);
        if (data.size() > (1u << 20)) break;   // an ini is never this large
    }
    CloseHandle(h);
    if (data.size() >= 2 && static_cast<unsigned char>(data[0]) == 0xFF && static_cast<unsigned char>(data[1]) == 0xFE) {
        const int wlen = static_cast<int>((data.size() - 2) / 2);
        std::wstring w(reinterpret_cast<const wchar_t*>(data.data() + 2), static_cast<size_t>(wlen));
        const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), wlen, nullptr, 0, nullptr, nullptr);
        std::string u(static_cast<size_t>(n > 0 ? n : 0), '\0');
        if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), wlen, &u[0], n, nullptr, nullptr);
        data.swap(u);
    }
    *out = data;
    return true;
}

inline Config LoadConfig(const std::wstring& path) {
    std::string text;
    if (!ReadTextFile(path, &text)) return Config{};
    Config c = ParseConfig(text);
    c.fileFound = true;
    return c;
}

// ---------------- entry bytes ----------------
enum class Entry { Match, HookedByOther, Mismatch };

// Bytes after an entry jump: each equals the reference, except that the remainder of an instruction
// cut by the jump may have been filled with nop/int3 (a run of at most 10 bytes right after the jump).
inline bool TailMatches(const unsigned char* p, const unsigned char* want, size_t from, size_t len) {
    size_t i = from;
    while (i < len && i < from + 10 && p[i] != want[i] && (p[i] == 0x90 || p[i] == 0xCC)) ++i;
    return i < len && memcmp(p + i, want + i, len - i) == 0;
}

// Match: the reference prologue. HookedByOther: the first bytes were replaced by a MinHook-style
// jump (E9 rel32, or EB rel8 for the hot-patch variant) and the bytes after the jump still match,
// i.e. this is the right function and somebody (another plugin through the loader) already hooks it.
inline Entry ClassifyEntry(const unsigned char* p, const unsigned char* want, size_t len) {
    if (!p) return Entry::Mismatch;
    if (memcmp(p, want, len) == 0) return Entry::Match;
    if (p[0] == 0xE9 && len > 5 && TailMatches(p, want, 5, len)) return Entry::HookedByOther;
    if (p[0] == 0xEB && len > 2 && TailMatches(p, want, 2, len)) return Entry::HookedByOther;
    return Entry::Mismatch;
}

// ---------------- plugin log file ----------------
class LogFile {
public:
    void Open(const std::wstring& path) {
        path_ = path;
        InitializeSRWLock(&lock_);
    }
    const std::wstring& Path() const { return path_; }
    void Line(const char* fmt, ...) {
        if (path_.empty()) return;
        char msg[2048];
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(msg, sizeof msg, fmt, ap);
        va_end(ap);
        SYSTEMTIME st;
        GetLocalTime(&st);
        char line[2200];
        const int n = snprintf(line, sizeof line, "[%04u-%02u-%02u %02u:%02u:%02u] %s\r\n", st.wYear, st.wMonth,
                               st.wDay, st.wHour, st.wMinute, st.wSecond, msg);
        if (n <= 0) return;
        AcquireSRWLockExclusive(&lock_);
        HANDLE h = CreateFileW(path_.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD w = 0;
            WriteFile(h, line, static_cast<DWORD>(n < static_cast<int>(sizeof line) ? n : sizeof line - 1), &w, nullptr);
            CloseHandle(h);
        }
        ReleaseSRWLockExclusive(&lock_);
    }

private:
    std::wstring path_;
    SRWLOCK lock_ = SRWLOCK_INIT;
};

// ---------------- per-turn accounting ----------------
// One row per game turn: human great-work jobs skipped, AI great-work jobs run (and their summed
// wall time), plus the FastPlotChangedRequirement counters below. A row is written when the first
// event of a later turn arrives, and the last one at unload. Events come from the game thread and
// from job worker threads.
//
// The great-work events are rare (a few per player per turn) and take the lock. The plot path is hot
// (OnPlotChanged: one call per requirement instance per plot event, ~10^4 per event), so it adds into
// striped counters (one cache-line-padded slot per thread-id hash, interlocked adds, no lock) and
// only take the lock when the turn number they read differs from the row's (Touch). A flush folds and
// zeroes the stripes. An add racing with a flush lands in the next row: attribution at a turn
// boundary may be off by a call, totals are exact.
enum Ctr {
    kPlotCalls,       // filtered GetPurchasedPlots calls (= OnPlotChanged calls that reached 0x9684a9)
    kPlotMatched,     // ... of which the changed plot belongs to the subject city (one element pushed)
    kPlotTicks,       // TSC ticks inside the filtered path (verify-mode time included)
    kPlotFallback,    // vtable not the verified one -> the original GetPurchasedPlots was run instead
    kPlotVerified,    // verify mode: calls compared with the original
    kPlotMismatch,    // verify mode: membership or order differed (expected 0)
    kCtrCount
};
static const char* const kCtrNames[kCtrCount] = { "plot_calls", "plot_matched", "plot_ticks", "plot_fallback",
                                                  "plot_verified", "plot_mismatch" };

struct TurnRow {
    int turn = -1;
    long long gwSkipped = 0;
    long long gwAiCalls = 0;
    long long gwAiTicks = 0;
    long long ctr[kCtrCount] = {};
    bool any = false;
};

class TurnStats {
public:
    typedef void (*Sink)(const TurnRow& row, double gwMs, double plotMs);
    static const int kStripes = 16;
    void Init(Sink sink, long long qpcFreq) {
        InitializeSRWLock(&lock_);
        sink_ = sink;
        freq_ = qpcFreq > 0 ? qpcFreq : 1;
        row_ = TurnRow{};
        for (long long& v : total_) v = 0;
        for (Stripe& s : stripes_) for (volatile LONG64& v : s.v) v = 0;
        lastTurn_ = INT_MIN;
        LARGE_INTEGER q;
        QueryPerformanceCounter(&q);
        qpc0_ = q.QuadPart;
        tsc0_ = static_cast<long long>(__rdtsc());
        tscHz_ = 0.0;
    }
    void AddGwSkip(int turn) { Add(turn, 1, 0, 0); }
    void AddGwAi(int turn, long long ticks) { Add(turn, 0, 1, ticks); }

    // Hot paths: Touch(turn) once per call, then Count() per counter.
    void Touch(int turn) {
        if (turn != lastTurn_) TouchSlow(turn);
    }
    void Count(Ctr c, long long n) {
        InterlockedExchangeAdd64(&stripes_[GetCurrentThreadId() & (kStripes - 1)].v[c], n);
    }
    void Flush() {
        AcquireSRWLockExclusive(&lock_);
        FlushLocked();
        ReleaseSRWLockExclusive(&lock_);
    }
    TurnRow Snapshot() {
        AcquireSRWLockShared(&lock_);
        TurnRow r = row_;
        ReleaseSRWLockShared(&lock_);
        return r;
    }
    // Not yet flushed hot-path count (tests and the unload summary).
    long long Pending(Ctr c) const {
        long long n = 0;
        for (const Stripe& s : stripes_) n += s.v[c];
        return n;
    }
    // Sum over all rows written so far (unload summary).
    long long Total(Ctr c) const { return total_[c]; }
    double TscToMs(long long ticks) {
        if (tscHz_ <= 0.0) Calibrate();
        return tscHz_ > 0.0 ? static_cast<double>(ticks) * 1000.0 / tscHz_ : 0.0;
    }

private:
    // 128 bytes per slot; the >= 56-byte gap keeps two slots off one 64-byte cache line whatever the
    // base alignment (no alignas: that only pads the struct and warns under /W4).
    struct Stripe {
        volatile LONG64 v[kCtrCount];
        char pad[128 - kCtrCount * sizeof(LONG64)];
    };

    void Add(int turn, long long skip, long long calls, long long ticks) {
        AcquireSRWLockExclusive(&lock_);
        if (row_.any && turn != row_.turn) FlushLocked();
        row_.turn = turn;
        row_.any = true;
        lastTurn_ = turn;
        row_.gwSkipped += skip;
        row_.gwAiCalls += calls;
        row_.gwAiTicks += ticks;
        ReleaseSRWLockExclusive(&lock_);
    }
    void TouchSlow(int turn) {
        AcquireSRWLockExclusive(&lock_);
        if (row_.any && turn != row_.turn) FlushLocked();
        row_.turn = turn;
        row_.any = true;
        lastTurn_ = turn;
        ReleaseSRWLockExclusive(&lock_);
    }
    // TSC rate from the QPC/TSC pair taken at Init (at least 10 ms apart; refined on every flush).
    void Calibrate() {
        LARGE_INTEGER q;
        QueryPerformanceCounter(&q);
        while (q.QuadPart - qpc0_ < freq_ / 100) {
            YieldProcessor();
            QueryPerformanceCounter(&q);
        }
        const long long dt = static_cast<long long>(__rdtsc()) - tsc0_;
        if (dt > 0) tscHz_ = static_cast<double>(dt) * static_cast<double>(freq_) / static_cast<double>(q.QuadPart - qpc0_);
    }
    void FlushLocked() {
        long long folded[kCtrCount] = {};
        bool anyCtr = false;
        for (Stripe& s : stripes_)
            for (int c = 0; c < kCtrCount; ++c) {
                const long long v = InterlockedExchange64(&s.v[c], 0);
                folded[c] += v;
                if (v) anyCtr = true;
            }
        for (int c = 0; c < kCtrCount; ++c) row_.ctr[c] += folded[c];
        if (!row_.any && !anyCtr) return;
        for (int c = 0; c < kCtrCount; ++c) total_[c] += row_.ctr[c];
        if (sink_) {
            const double plotMs = row_.ctr[kPlotTicks] ? (Calibrate(), TscToMs(row_.ctr[kPlotTicks])) : 0.0;
            sink_(row_, static_cast<double>(row_.gwAiTicks) * 1000.0 / static_cast<double>(freq_), plotMs);
        }
        row_ = TurnRow{};
        lastTurn_ = INT_MIN;
    }
    SRWLOCK lock_ = SRWLOCK_INIT;
    Sink sink_ = nullptr;
    long long freq_ = 1;
    TurnRow row_;
    Stripe stripes_[kStripes] = {};
    long long total_[kCtrCount] = {};
    volatile int lastTurn_ = INT_MIN;
    long long qpc0_ = 0;
    long long tsc0_ = 0;
    double tscHz_ = 0.0;
};

}  // namespace aggr
