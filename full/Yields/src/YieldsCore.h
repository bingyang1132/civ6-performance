// Game-independent parts of Civ6Perf_Yields: ini parsing, entry-byte classification, per-turn call counters and the
// plugin log file. No game memory is touched here.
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
#include <string>
#include <vector>

namespace yld {

// ---------------- configuration ----------------
struct Config {
    bool fastStepInsert = true;             // FastStepInsert (default ON, result-identical)
    long long verifyStepInsert = 0;         // VerifyStepInsert: first N calls also run the original on a copy
    bool fastFindUpdateChange = true;       // FastFindUpdateChange (default ON, result-identical)
    long long verifyFindUpdateChange = 0;   // VerifyFindUpdateChange: first N calls also run the original
    bool mergeYieldEvents = true;           // MergeYieldEvents (default ON): one cache refresh per city and policy card
    bool fastResourceYields = true;         // FastResourceYields (default ON, result-identical)
    long long verifyResourceYields = 0;     // VerifyResourceYields: first N calls also run the original
    bool fastEntertainmentAmenities = true; // FastEntertainmentAmenities (default ON, result-identical)
    long long verifyEntertainmentAmenities = 0;   // VerifyEntertainmentAmenities: first N calls also run the original
    bool logMerge = false;                  // LogMerge: one line per policy confirmation / government switch
    bool logCounts = false;                 // LogCounts: per-turn call counts (default OFF, see the ini)
    bool fileFound = false;
    std::vector<std::string> warnings;      // unknown keys / unreadable values (logged at load)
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

// Parses the ini text (UTF-8, optional BOM). Sections are accepted but not required; ';' and '#' start comment lines; a
// value may be followed by a ';' comment. Unknown keys and bad values keep the default and add a warning.
inline Config ParseConfig(const std::string& rawText) {
    Config c;
    std::string text = rawText;
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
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
        const std::string name = Trim(line.substr(0, eq)), key = Lower(name);
        std::string val = line.substr(eq + 1);
        const size_t sc = val.find(';');
        if (sc != std::string::npos) val = val.substr(0, sc);
        bool* slot = nullptr;
        long long* count = nullptr;
        if (key == "faststepinsert") slot = &c.fastStepInsert;
        else if (key == "fastfindupdatechange") slot = &c.fastFindUpdateChange;
        else if (key == "mergeyieldevents") slot = &c.mergeYieldEvents;
        else if (key == "fastresourceyields") slot = &c.fastResourceYields;
        else if (key == "fastentertainmentamenities") slot = &c.fastEntertainmentAmenities;
        else if (key == "verifyresourceyields") count = &c.verifyResourceYields;
        else if (key == "verifyentertainmentamenities") count = &c.verifyEntertainmentAmenities;
        else if (key == "logmerge") slot = &c.logMerge;
        else if (key == "logcounts") slot = &c.logCounts;
        else if (key == "verifystepinsert") count = &c.verifyStepInsert;
        else if (key == "verifyfindupdatechange") count = &c.verifyFindUpdateChange;
        else {
            c.warnings.push_back("unknown key: " + name);
            continue;
        }
        if (slot ? !ParseBool(val, slot) : !ParseCount(val, count))
            c.warnings.push_back("bad value for " + name + (slot ? " (use 1 or 0)" : " (use a count >= 0)") + ", default kept: " + Trim(val));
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

// ---------------- per-turn counters (LogCounts / verify mode only) ----------------
// Striped, cache-line padded, interlocked adds: no lock on the hot path. One row per game turn is written when the first
// call of another turn arrives, the last one at unload. A call racing with a flush may land in the next row; totals are exact.
enum Ctr { kStepCalls, kStepMoved, kStepVerified, kStepMismatch, kFucCalls, kFucVerified, kFucMismatch, kResCalls, kResVerified, kResMismatch,
           kAmeCalls, kAmeVerified, kAmeMismatch, kCtrCount };

class TurnStats {
public:
    typedef void (*Sink)(int turn, const long long (&v)[kCtrCount]);
    void Init(Sink sink) {
        InitializeSRWLock(&lock_);
        sink_ = sink;
        turn_ = INT_MIN;
        for (long long& t : total_) t = 0;
        for (Stripe& s : stripes_) for (volatile LONG64& v : s.v) v = 0;
    }
    void Touch(int turn) {
        if (turn == turn_) return;
        AcquireSRWLockExclusive(&lock_);
        if (turn != turn_) {
            FlushLocked();
            turn_ = turn;
        }
        ReleaseSRWLockExclusive(&lock_);
    }
    void Count(Ctr c, long long n) { InterlockedExchangeAdd64(&stripes_[(GetCurrentThreadId() >> 2) & (kStripes - 1)].v[c], n); }
    void Flush() {
        AcquireSRWLockExclusive(&lock_);
        FlushLocked();
        ReleaseSRWLockExclusive(&lock_);
    }
    long long Total(Ctr c) const {   // flushed + pending
        long long n = total_[c];
        for (const Stripe& s : stripes_) n += s.v[c];
        return n;
    }

private:
    static const int kStripes = 16;
    struct Stripe {
        volatile LONG64 v[kCtrCount];
        char pad[128 - kCtrCount * sizeof(LONG64)];
    };
    void FlushLocked() {
        long long row[kCtrCount] = {};
        bool any = false;
        for (Stripe& s : stripes_)
            for (int c = 0; c < kCtrCount; ++c) {
                const long long v = InterlockedExchange64(&s.v[c], 0);
                row[c] += v;
                if (v) any = true;
            }
        for (int c = 0; c < kCtrCount; ++c) total_[c] += row[c];
        if (any && sink_) sink_(turn_, row);
    }
    SRWLOCK lock_ = SRWLOCK_INIT;
    Sink sink_ = nullptr;
    volatile int turn_ = INT_MIN;
    long long total_[kCtrCount] = {};
    Stripe stripes_[kStripes] = {};
};

}  // namespace yld
