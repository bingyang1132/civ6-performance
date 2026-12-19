// Game-independent parts of Civ6Perf_SyncFix: configuration, the plugin log, the layout of the
// sync-archive hash table, the side index and the fast register / unregister paths. The game's own
// helper functions are reached through function pointers (sf::Helpers), so the offline tests run
// exactly this code against a faithful model of the vanilla functions.
//
// The table (the author's analysis notes section 2): FGameSyncManager+0x10 is an
// eastl::hash_map<uint64_t, FAutoArchive*> with 32-bit size_type:
//   +0x08 Node** buckets   (bucket array of nBuckets+1 entries, the last one is the -1 sentinel)
//   +0x10 uint32 nBuckets  +0x14 uint32 nElements
//   +0x18 prime_rehash_policy { float maxLoad; float growth; uint32 nextResize; }
//   +0x24 allocator (only its address is passed to deallocate)
// Node = { uint64 key; FAutoArchive* value; Node* next; } (0x18 bytes). Bucket index of a key at
// every hashing site = (uint32)key % nBuckets. Insert links the new node at the head of its bucket.
//
// What this file changes compared with vanilla: nothing in the table. It keeps a second structure
// (key -> {node, predecessor}) so that the duplicate check of an insert and the predecessor search
// of an erase do not walk the bucket chain; every store into the table, every call of the game's
// allocator / rehash policy / rehash, and their order and arguments, are those of vanilla.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace sf {

// ---------------- configuration ----------------
struct Config {
    bool enable = true;              // Enable: install the two hooks and use the fast paths
    long long verify = 0;            // Verify=N: the first N operations are also checked against a vanilla chain walk
    bool audit = true;               // Audit: full table-vs-index comparison at the start of every burst
    long long burstGapMs = 2000;     // BurstGapMs: idle time that ends a burst (one log line per burst)
    bool fileFound = false;
    std::vector<std::string> warnings;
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
inline bool ParseBool(const std::string& text, bool* out) {
    const std::string v = Lower(Trim(text));
    if (v == "1" || v == "true" || v == "on" || v == "yes") { *out = true; return true; }
    if (v == "0" || v == "false" || v == "off" || v == "no") { *out = false; return true; }
    return false;
}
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

inline Config ParseConfig(const std::string& rawText) {
    Config c;
    std::string text = rawText;
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF)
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
        bool* flag = nullptr;
        long long* count = nullptr;
        if (key == "enable") flag = &c.enable;
        else if (key == "audit") flag = &c.audit;
        else if (key == "verify") count = &c.verify;
        else if (key == "burstgapms") count = &c.burstGapMs;
        if (count) {
            long long n = 0;
            if (ParseCount(val, &n)) *count = n;
            else c.warnings.push_back("bad value for " + Trim(line.substr(0, eq)) + " (use a count >= 0), default kept: " + Trim(val));
            continue;
        }
        if (!flag) {
            c.warnings.push_back("unknown key: " + Trim(line.substr(0, eq)));
            continue;
        }
        bool b = false;
        if (ParseBool(val, &b)) *flag = b;
        else c.warnings.push_back("bad value for " + Trim(line.substr(0, eq)) + " (use 1 or 0), default kept: " + Trim(val));
    }
    if (c.burstGapMs < 100) c.burstGapMs = 100;
    return c;
}

inline bool ReadTextFile(const std::wstring& path, std::string* out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    std::string data;
    char buf[4096];
    DWORD got = 0;
    while (ReadFile(h, buf, sizeof buf, &got, nullptr) && got > 0) {
        data.append(buf, got);
        if (data.size() > (1u << 20)) break;
    }
    CloseHandle(h);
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

// ---------------- plugin log file ----------------
class LogFile {
public:
    void Open(const std::wstring& path) { path_ = path; }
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
        const int n = snprintf(line, sizeof line, "[%04u-%02u-%02u %02u:%02u:%02u.%03u] %s\r\n", st.wYear, st.wMonth, st.wDay,
                               st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, msg);
        if (n <= 0) return;
        AcquireSRWLockExclusive(&lock_);
        HANDLE h = CreateFileW(path_.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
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

inline uint64_t Fnv1a64(const void* p, size_t n) {
    const unsigned char* b = static_cast<const unsigned char*>(p);
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; ++i) {
        h ^= b[i];
        h *= 0x100000001b3ull;
    }
    return h;
}

// ---------------- the game's table ----------------
struct Node {
    uint64_t key;
    void* value;     // FAutoArchive*
    Node* next;
};
struct RehashPair {  // eastl::pair<bool, uint32_t> as GetRehashRequired writes it (byte +0, dword +4)
    uint8_t first;
    uint8_t pad[3];
    uint32_t second;
};
struct Table {
    void* unk0;          // +0x00 not used by any code we reproduce
    Node** buckets;      // +0x08
    uint32_t nBuckets;   // +0x10
    uint32_t nElements;  // +0x14
    float maxLoad;       // +0x18 prime_rehash_policy (its address is GetRehashRequired's this)
    float growth;        // +0x1c
    uint32_t nextResize; // +0x20
    uint32_t allocator;  // +0x24 eastl allocator (address passed to deallocate)
};
static_assert(sizeof(Node) == 0x18 && offsetof(Node, next) == 0x10, "node layout");
static_assert(offsetof(Table, buckets) == 0x08 && offsetof(Table, nBuckets) == 0x10 && offsetof(Table, nElements) == 0x14 &&
              offsetof(Table, maxLoad) == 0x18 && offsetof(Table, nextResize) == 0x20 && offsetof(Table, allocator) == 0x24,
              "table layout");
static_assert(sizeof(RehashPair) == 8 && offsetof(RehashPair, second) == 4, "pair layout");

const size_t kOffTableInManager = 0x10;  // FGameSyncManager + 0x10
const size_t kOffArchiveId = 0x58;       // FAutoArchive: uint64 id (Register 0x7f77f7 / Unregister 0x7f9251)
const size_t kOffArchiveFlag = 0x48;     // FAutoArchive: "registered" byte (Unregister 0x7f9221)

// The game functions the fast paths call, with the exact argument lists vanilla DoInsertKey /
// Erase use (the author's analysis notes section 2.3).
typedef RehashPair*(__fastcall* FnGetRehash)(void* policy, RehashPair* out, uint32_t nBuckets, uint32_t nElements, uint32_t nAdd);
typedef void*(__fastcall* FnAlloc)(size_t size, const char* name, int flags, unsigned debugFlags, const char* file, int line);
typedef void(__fastcall* FnRehash)(Table* t, uint32_t newBucketCount);
typedef void(__fastcall* FnFree)(void* allocator, void* p, size_t n);
struct Helpers {
    FnGetRehash getRehash = nullptr;
    FnAlloc alloc = nullptr;
    FnRehash rehash = nullptr;
    FnFree free = nullptr;
};

struct KeyHash {
    size_t operator()(uint64_t k) const {
        k ^= k >> 33;
        k *= 0xff51afd7ed558ccdull;
        k ^= k >> 33;
        k *= 0xc4ceb9fe1a85ec53ull;
        k ^= k >> 33;
        return static_cast<size_t>(k);
    }
};

enum class Op { Done, Slow, Inconsistent };

struct OpInfo {
    uint32_t chainBefore = 0;   // length of the key's bucket chain before the operation
    bool inserted = false;      // register: a node was linked
    bool already = false;       // register: key present with the same archive (vanilla: no-op, returns 1)
    bool rehashed = false;      // register: GetRehashRequired asked for a rehash
};

// Vanilla lookup, as every inlined find in the game does it: walk bucket (uint32)key % n, compare
// the full key. Pure reads. Used by Verify and Audit only.
inline Node* VanillaFind(const Table* t, uint64_t key, Node** pred, uint32_t* position) {
    const uint32_t b = static_cast<uint32_t>(key) % t->nBuckets;
    Node* prev = nullptr;
    uint32_t pos = 0;
    for (Node* x = t->buckets[b]; x; prev = x, x = x->next, ++pos) {
        if (x->key == key) {
            if (pred) *pred = prev;
            if (position) *position = pos;
            return x;
        }
    }
    if (pred) *pred = nullptr;
    if (position) *position = pos;
    return nullptr;
}

class Index {
public:
    struct Entry {
        Node* node;
        Node* prev;
    };

    bool Valid() const { return valid_; }
    size_t Size() const { return map_.size(); }
    void Invalidate() {
        valid_ = false;
        map_.clear();
        chain_.clear();
        t_ = nullptr;
    }
    // The index describes this table as it was after our last operation.
    bool Matches(const Table* t) const {
        return valid_ && t == t_ && t->buckets == buckets_ && t->nBuckets == nBuckets_ && t->nElements == nElements_ &&
               map_.size() == nElements_;
    }

    // Walks the whole table. False (index left invalid, reason in *why) if it is not a consistent
    // unique-key table: a node in the wrong bucket, a duplicate key, more nodes than nElements
    // (also catches cycles) or fewer.
    bool Rebuild(Table* t, std::string* why) {
        Invalidate();
        if (!t->buckets || t->nBuckets == 0) {
            if (why) *why = "no bucket array";
            return false;
        }
        map_.reserve(static_cast<size_t>(t->nElements) + 1024);
        uint64_t count = 0;
        char msg[160];
        for (uint32_t b = 0; b < t->nBuckets; ++b) {
            Node* prev = nullptr;
            uint32_t len = 0;
            for (Node* x = t->buckets[b]; x; prev = x, x = x->next) {
                if (++count > t->nElements) {
                    snprintf(msg, sizeof msg, "more nodes than nElements=%u (cycle?)", t->nElements);
                    if (why) *why = msg;
                    Invalidate();
                    return false;
                }
                if (static_cast<uint32_t>(x->key) % t->nBuckets != b) {
                    snprintf(msg, sizeof msg, "key 0x%016llx found in bucket %u, expected %u", static_cast<unsigned long long>(x->key),
                             b, static_cast<uint32_t>(x->key) % t->nBuckets);
                    if (why) *why = msg;
                    Invalidate();
                    return false;
                }
                if (!map_.emplace(x->key, Entry{x, prev}).second) {
                    snprintf(msg, sizeof msg, "duplicate key 0x%016llx", static_cast<unsigned long long>(x->key));
                    if (why) *why = msg;
                    Invalidate();
                    return false;
                }
                ++len;
            }
            if (len) chain_[b] = len;
        }
        if (count != t->nElements) {
            snprintf(msg, sizeof msg, "%llu nodes but nElements=%u", static_cast<unsigned long long>(count), t->nElements);
            if (why) *why = msg;
            Invalidate();
            return false;
        }
        valid_ = true;
        Snap(t);
        ++rebuilds_;
        return true;
    }

    // Full comparison of the live table with the index. Pure reads of the table.
    bool Audit(const Table* t, std::string* why) const {
        char msg[200];
        if (!Matches(t)) {
            snprintf(msg, sizeof msg, "fingerprint differs (buckets %p/%p n %u/%u count %u/%u index %zu)", static_cast<void*>(t->buckets),
                     static_cast<void*>(buckets_), t->nBuckets, nBuckets_, t->nElements, nElements_, map_.size());
            if (why) *why = msg;
            return false;
        }
        uint64_t count = 0;
        for (uint32_t b = 0; b < t->nBuckets; ++b) {
            Node* prev = nullptr;
            uint32_t len = 0;
            for (Node* x = t->buckets[b]; x; prev = x, x = x->next) {
                if (++count > t->nElements) {
                    if (why) *why = "more nodes than nElements";
                    return false;
                }
                auto it = map_.find(x->key);
                if (it == map_.end() || it->second.node != x || it->second.prev != prev) {
                    snprintf(msg, sizeof msg, "key 0x%016llx: index %s", static_cast<unsigned long long>(x->key),
                             it == map_.end() ? "missing" : (it->second.node != x ? "other node" : "other predecessor"));
                    if (why) *why = msg;
                    return false;
                }
                ++len;
            }
            auto c = chain_.find(b);
            if ((c == chain_.end() ? 0u : c->second) != len) {
                snprintf(msg, sizeof msg, "bucket %u: chain length %u, index %u", b, len, c == chain_.end() ? 0u : c->second);
                if (why) *why = msg;
                return false;
            }
        }
        if (count != t->nElements) {
            if (why) *why = "node count differs from nElements";
            return false;
        }
        return true;
    }

    // ---- Register(mgr, archive) for an archive with id != 0 ----
    // Vanilla (0x7f79c9..0x7f826e): find(id); absent -> DoInsertKey({id, 0}) and node.value = archive,
    // return 1; present with value == archive -> node.value = archive (no-op), return 1; present with
    // another archive -> "AutoArchive ID Collision!" log, return 0 (left to the original: Op::Slow).
    // Op::Inconsistent: the index does not describe the table; nothing was changed.
    Op Register(Table* t, uint64_t key, void* archive, const Helpers& h, bool* ret, OpInfo* info) {
        auto it = map_.find(key);
        const uint32_t k32 = static_cast<uint32_t>(key);
        uint32_t b = k32 % t->nBuckets;
        info->chainBefore = ChainLen(b);
        if (it != map_.end()) {
            Node* x = it->second.node;
            if (x->key != key) return Op::Inconsistent;
            if (x->value != archive) return Op::Slow;
            info->already = true;
            *ret = true;
            return Op::Done;
        }
        Node* head = t->buckets[b];
        if (head) {   // an insert we did not see would sit at the head of the bucket
            auto hi = map_.find(head->key);
            if (hi == map_.end() || hi->second.node != head || hi->second.prev != nullptr) return Op::Inconsistent;
        } else if (info->chainBefore != 0) {
            return Op::Inconsistent;
        }
        // ---- vanilla DoInsertKey 0x7f2f83..0x7f3019, same calls in the same order ----
        RehashPair rp;
        rp.first = 0;
        rp.second = 0;
        h.getRehash(&t->maxLoad, &rp, t->nBuckets, t->nElements, 1);
        Node* nn = static_cast<Node*>(h.alloc(0x18, nullptr, 0, 0, nullptr, 0));
        if (nn) {
            nn->key = key;           // the {key, value} pair copied at 0x7f2fce (value = rsi = 0 on this path)
            nn->value = nullptr;
        }
        *reinterpret_cast<Node* volatile*>(&nn->next) = nullptr;   // 0x7f2fd5 (vanilla writes it even for a null node)
        if (rp.first) {
            b = k32 % rp.second;
            h.rehash(t, rp.second);
            info->rehashed = true;
        }
        nn->next = t->buckets[b];
        t->buckets[b] = nn;
        ++t->nElements;
        nn->value = archive;         // Register 0x7f8266
        info->inserted = true;
        *ret = true;
        // ---- index ----
        if (info->rehashed) {
            std::string why;
            if (!Rebuild(t, &why)) lastError_ = "rebuild after rehash: " + why;
        } else {
            Node* old = nn->next;
            map_.emplace(key, Entry{nn, nullptr});
            if (old) map_[old->key].prev = nn;
            ++chain_[b];
            Snap(t);
        }
        return Op::Done;
    }

    // ---- Unregister(mgr, archive) for archive != null, flag byte != 0, id != 0 ----
    // Vanilla (0x7f9425..0x7f96ac): find(id); present with value == archive -> Erase (0x7f9e20: unlink
    // from the bucket chain, deallocate(node, 0x18), --nElements); otherwise a log line and nothing
    // else (Op::Slow, left to the original).
    Op Unregister(Table* t, uint64_t key, void* archive, const Helpers& h, OpInfo* info) {
        auto it = map_.find(key);
        const uint32_t b = static_cast<uint32_t>(key) % t->nBuckets;
        info->chainBefore = ChainLen(b);
        if (it == map_.end()) return Op::Slow;
        Node* x = it->second.node;
        if (x->key != key) return Op::Inconsistent;
        if (x->value != archive) return Op::Slow;
        Node* p = it->second.prev;
        if (p ? p->next != x : t->buckets[b] != x) return Op::Inconsistent;
        Node* nx = x->next;
        Entry* ne = nullptr;
        if (nx) {
            auto ni = map_.find(nx->key);
            if (ni == map_.end() || ni->second.node != nx || ni->second.prev != x) return Op::Inconsistent;
            ne = &ni->second;
        }
        // ---- vanilla Erase 0x7f9e64..0x7f9ea6 ----
        if (!p) t->buckets[b] = nx;  // head == node: *bucket = node->next
        else p->next = nx;           // pred->next = node->next
        h.free(&t->allocator, x, 0x18);
        --t->nElements;
        // ---- index ----
        if (ne) ne->prev = p;
        map_.erase(it);
        auto c = chain_.find(b);
        if (c != chain_.end() && --c->second == 0) chain_.erase(c);
        Snap(t);
        return Op::Done;
    }

    uint32_t ChainLen(uint32_t b) const {
        auto c = chain_.find(b);
        return c == chain_.end() ? 0u : c->second;
    }
    // Longest chain and number of non-empty buckets (stats; index data only).
    void ChainStats(uint32_t* longest, uint32_t* longestBucket, size_t* nonEmpty) const {
        uint32_t m = 0, mb = 0;
        for (const auto& kv : chain_)
            if (kv.second > m || (kv.second == m && kv.first < mb)) {
                m = kv.second;
                mb = kv.first;
            }
        *longest = m;
        *longestBucket = mb;
        *nonEmpty = chain_.size();
    }
    long long Rebuilds() const { return rebuilds_; }
    const std::string& LastError() const { return lastError_; }
    void ClearLastError() { lastError_.clear(); }
    const Entry* Find(uint64_t key) const {
        auto it = map_.find(key);
        return it == map_.end() ? nullptr : &it->second;
    }

private:
    void Snap(const Table* t) {
        t_ = t;
        buckets_ = t->buckets;
        nBuckets_ = t->nBuckets;
        nElements_ = t->nElements;
    }
    bool valid_ = false;
    const Table* t_ = nullptr;
    Node** buckets_ = nullptr;
    uint32_t nBuckets_ = 0;
    uint32_t nElements_ = 0;
    std::unordered_map<uint64_t, Entry, KeyHash> map_;
    std::unordered_map<uint32_t, uint32_t> chain_;
    long long rebuilds_ = 0;
    std::string lastError_;
};

// ---------------- per-burst accounting ----------------
struct Burst {
    long long regCalls = 0, regInserted = 0, regAlready = 0, regOriginal = 0;
    long long unregCalls = 0, unregErased = 0, unregOriginal = 0;
    long long rehashes = 0, rebuilds = 0, verified = 0, mismatches = 0;
    long long insChainSum = 0;   // sum of chain lengths seen by inserts (vanilla walks each one 3 times)
    long long delChainSum = 0;   // sum of chain lengths seen by erases (vanilla walks to the node twice)
    long long delPosSum = 0;     // verify mode: exact positions of erased nodes
    long long delPosCount = 0;
    long long ticks = 0;         // QPC ticks inside our detours (original calls included)
    long long firstQpc = 0, lastQpc = 0;
    uint32_t maxChainSeen = 0;
    bool Any() const { return regCalls || unregCalls; }
};

}  // namespace sf
