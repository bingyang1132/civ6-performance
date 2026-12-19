// Offline tests for Civ6Perf_SyncFix (modeled on the GameCore plugin's test). The plugin
// source is compiled into this TU. No game code is executed:
//   * the two real executables are mapped (headers + sections at their RVAs, read only from disk) so
//     the plugin's byte verification runs against the real bytes;
//   * the loader is faked (Log / InstallHook / GetImageInfo); "hooking" records the detour and hands
//     back a faithful C++ model of the vanilla function as the original;
//   * the game functions the plugin calls (GetRehashRequired, operator new[], DoRehash, deallocate)
//     are replaced after OnLoad by line-by-line transliterations of their disassembly, which the
//     vanilla model of Register / Unregister / DoInsertKey / Erase also uses.
// The main test runs the same random operation stream (GameCore's SetID / load / destructor
// semantics plus raw calls that reach every log path) against table A through the vanilla model and
// against table B through the plugin's detours, and after every operation compares the return value,
// the sequence of helper calls (kind, sizes, rehash decisions) and - every operation for the first
// part, then periodically - the complete table: bucket count, element count, rehash policy state and
// every bucket chain in order (which fixes the iteration order).
//
// Usage: test_syncfix.exe            all tests
//        test_syncfix.exe --bench    synthetic N = 50k / 100k / 150k timing, vanilla model vs plugin
//        test_syncfix.exe --quick    all tests except the 120k one (that one spends minutes in the vanilla model)
#define CIV6SF_NO_DLLMAIN
#include "../src/Civ6Perf_SyncFix.cpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

static int g_fail = 0, g_pass = 0;
static void Check(bool ok, const char* name) {
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    fflush(stdout);
    if (ok) ++g_pass; else ++g_fail;
}

// ---------------- real executables, mapped ----------------
static const wchar_t* kGame = L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Sid Meier's Civilization VI\\Base\\Binaries\\Win64Steam\\";
// The environment variable CIV6_GAME_DIR (the Civilization VI install folder) overrides kGame.
static std::wstring GameBinDir() {
    wchar_t v[MAX_PATH] = {};
    const DWORD n = GetEnvironmentVariableW(L"CIV6_GAME_DIR", v, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return kGame;
    std::wstring d(v);
    if (!d.empty() && d.back() != L'\\' && d.back() != L'/') d += L'\\';
    return d + L"Base\\Binaries\\Win64Steam\\";
}
struct Image {
    unsigned char* base = nullptr;
    size_t size = 0;
};
static Image g_img12, g_img11;

static bool MapImage(const std::wstring& path, Image* out) {
    std::string data;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz;
    GetFileSizeEx(h, &sz);
    data.resize(static_cast<size_t>(sz.QuadPart));
    DWORD got = 0;
    size_t off = 0;
    while (off < data.size() && ReadFile(h, &data[off], static_cast<DWORD>(std::min<size_t>(data.size() - off, 1 << 24)), &got, nullptr) && got)
        off += got;
    CloseHandle(h);
    const unsigned char* d = reinterpret_cast<const unsigned char*>(data.data());
    const uint32_t pe = *reinterpret_cast<const uint32_t*>(d + 0x3C);
    const uint16_t nsec = *reinterpret_cast<const uint16_t*>(d + pe + 6);
    const uint16_t optsz = *reinterpret_cast<const uint16_t*>(d + pe + 20);
    const uint32_t sizeOfImage = *reinterpret_cast<const uint32_t*>(d + pe + 24 + 56);
    const uint32_t sizeOfHeaders = *reinterpret_cast<const uint32_t*>(d + pe + 24 + 60);
    unsigned char* img = static_cast<unsigned char*>(VirtualAlloc(nullptr, sizeOfImage, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!img) return false;
    memcpy(img, d, sizeOfHeaders);
    const unsigned char* s = d + pe + 24 + optsz;
    for (int i = 0; i < nsec; ++i, s += 40) {
        const uint32_t va = *reinterpret_cast<const uint32_t*>(s + 12);
        const uint32_t rsz = *reinterpret_cast<const uint32_t*>(s + 16);
        const uint32_t rptr = *reinterpret_cast<const uint32_t*>(s + 20);
        if (rsz) memcpy(img + va, d + rptr, std::min<uint32_t>(rsz, sizeOfImage - va));
    }
    // The executables have no relocations and always load at 0x140000000: the vtable holds absolute
    // pointers. Rebase the two slots we check onto this buffer, as the loader would see them at base.
    out->base = img;
    out->size = sizeOfImage;
    return true;
}
static void RebaseVtable(Image& im, const sf::ExeTargets& tg) {
    uint64_t* vt = reinterpret_cast<uint64_t*>(im.base + tg.vtable);
    for (int i = 0; i < 2; ++i) vt[i] = vt[i] - 0x140000000ull + reinterpret_cast<uint64_t>(im.base);
}

// ---------------- trace of the game helper calls ----------------
struct TraceEntry {
    char op;
    uint64_t a, b, c;
    bool operator==(const TraceEntry& o) const { return op == o.op && a == o.a && b == o.b && c == o.c; }
};
static std::vector<TraceEntry>* g_trace = nullptr;
static void Trace(char op, uint64_t a, uint64_t b = 0, uint64_t c = 0) {
    if (g_trace) g_trace->push_back(TraceEntry{ op, a, b, c });
}

// ---------------- vanilla model (transliterations of the disassembly, DX12 addresses) ----------------
static const uint32_t* g_primes = nullptr;   // the game's gPrimeNumberArray[256], read from the mapped image

// prime_rehash_policy::GetRehashRequired 0xea2520
static sf::RehashPair* __fastcall V_GetRehash(void* policy, sf::RehashPair* out, uint32_t nB, uint32_t nE, uint32_t nAdd) {
    float* pol = static_cast<float*>(policy);
    uint32_t* nextResize = reinterpret_cast<uint32_t*>(pol + 2);
    const uint32_t ecx = nAdd + nE;
    if (ecx <= *nextResize) {                                        // 0xea252d jbe 0xea26ed
        out->first = 0;
        out->second = 0;
        Trace('R', nB, nE, 0);
        return out;
    }
    const float maxLoad = pol[0];
    const uint32_t r8 = (nB == 1) ? 0u : nB;                          // cmovne
    float f0 = static_cast<float>(static_cast<int64_t>(r8));
    float f1 = static_cast<float>(static_cast<int64_t>(ecx)) / maxLoad;
    auto floorD = [](double d) {                                      // cvttsd2si + sign fix-up
        int64_t r = static_cast<int64_t>(d);
        if (r != INT64_MIN && static_cast<double>(r) != d) { r -= std::signbit(d) ? 1 : 0; d = static_cast<double>(r); }
        return d;
    };
    auto ceilD = [](double d) {
        int64_t r = static_cast<int64_t>(d);
        if (r != INT64_MIN && static_cast<double>(r) != d) { r += std::signbit(d) ? 0 : 1; d = static_cast<double>(r); }
        return d;
    };
    if (f1 > f0) {                                                    // comiss xmm1, xmm0 ; jbe
        f0 = f0 * pol[1];
        f0 = (f0 > f1) ? f0 : f1;                                     // maxss xmm0, xmm1
        const uint32_t want = static_cast<uint32_t>(static_cast<int64_t>(f0));
        const uint32_t* p = std::lower_bound(g_primes, g_primes + 256, want);
        const uint32_t prime = *p;
        double d = floorD(static_cast<double>(maxLoad));
        d = d * static_cast<double>(static_cast<int64_t>(prime));
        d = ceilD(d);
        out->first = 1;
        out->second = prime;
        *nextResize = static_cast<uint32_t>(static_cast<int64_t>(d));
        Trace('R', nB, nE, prime);
        return out;
    }
    double d = floorD(static_cast<double>(maxLoad));
    d = d * static_cast<double>(static_cast<int64_t>(r8));
    d = ceilD(d);
    out->first = 0;
    out->second = 0;
    *nextResize = static_cast<uint32_t>(static_cast<int64_t>(d));
    Trace('R', nB, nE, 1);
    return out;
}
static long long g_liveAllocs = 0;
// operator new[] 0xea1dd0 -> 0x990ca0
static void* __fastcall V_Alloc(size_t size, const char*, int flags, unsigned, const char*, int) {
    Trace('A', size, static_cast<uint64_t>(flags));
    ++g_liveAllocs;
    return malloc(size);
}
// allocator::deallocate 0x267cd0 -> free
static void __fastcall V_Free(void*, void* p, size_t n) {
    Trace('F', n);
    --g_liveAllocs;
    free(p);
}
// hashtable::DoRehash 0x7f3160
static void __fastcall V_Rehash(sf::Table* t, uint32_t n) {
    Trace('H', n);
    sf::Node** nb = static_cast<sf::Node**>(V_Alloc(static_cast<size_t>(n + 1) << 3, nullptr, 0x400000, 0, nullptr, 0));
    memset(nb, 0, static_cast<size_t>(n) * 8);
    nb[n] = reinterpret_cast<sf::Node*>(~0ull);
    for (uint32_t i = 0; i < t->nBuckets; ++i) {
        sf::Node* x;
        while ((x = t->buckets[i]) != nullptr) {
            const uint32_t b = static_cast<uint32_t>(x->key) % n;
            t->buckets[i] = x->next;
            x->next = nb[b];
            nb[b] = x;
        }
    }
    if (t->nBuckets > 1) V_Free(&t->allocator, t->buckets, static_cast<size_t>(t->nBuckets + 1) << 3);
    t->nBuckets = n;
    t->buckets = nb;
}
// hashtable::DoInsertKey 0x7f2f30 (pair = {key, value})
static sf::Node* V_DoInsertKey(sf::Table* t, const uint64_t pair[2], bool* inserted) {
    const uint32_t k32 = static_cast<uint32_t>(pair[0]);
    uint32_t b = k32 % t->nBuckets;
    for (sf::Node* x = t->buckets[b]; x; x = x->next)
        if (pair[0] == x->key) { *inserted = false; return x; }
    sf::RehashPair rp;
    V_GetRehash(&t->maxLoad, &rp, t->nBuckets, t->nElements, 1);
    sf::Node* nn = static_cast<sf::Node*>(V_Alloc(0x18, nullptr, 0, 0, nullptr, 0));
    if (nn) memcpy(nn, pair, 16);
    nn->next = nullptr;
    if (rp.first) {
        b = k32 % rp.second;
        V_Rehash(t, rp.second);
    }
    nn->next = t->buckets[b];
    t->buckets[b] = nn;
    ++t->nElements;
    *inserted = true;
    return nn;
}
static sf::Node* V_Find(sf::Table* t, uint64_t id, sf::Node*** bucketOut) {
    const uint32_t b = static_cast<uint32_t>(id) % t->nBuckets;
    if (bucketOut) *bucketOut = &t->buckets[b];
    for (sf::Node* x = t->buckets[b]; x; x = x->next)
        if (id == x->key) return x;
    if (bucketOut) *bucketOut = &t->buckets[t->nBuckets];
    return nullptr;
}
static long long g_logRegNoId = 0, g_logCollision = 0, g_logUnregNoId = 0, g_logNotIn = 0, g_logMismatch = 0;
static sf::Table* TableOf(void* mgr) { return reinterpret_cast<sf::Table*>(static_cast<char*>(mgr) + 0x10); }
static uint64_t& IdOf(void* a) { return *reinterpret_cast<uint64_t*>(static_cast<char*>(a) + 0x58); }
static unsigned char& FlagOf(void* a) { return *reinterpret_cast<unsigned char*>(static_cast<char*>(a) + 0x48); }

// FGameSyncManager::Register 0x7f77c0
static bool __fastcall V_Register(void* mgr, void* archive) {
    if (!archive) return false;
    sf::Table* t = TableOf(mgr);
    const uint64_t id = IdOf(archive);
    if (id == 0) { ++g_logRegNoId; return false; }                    // log, then r8 == 0 -> return 0
    if (V_Find(t, id, nullptr)) {                                      // 0x7f7a12: found
        sf::Node* g = V_Find(t, id, nullptr);                          // second find, operator[] semantics
        if (!g) { bool ins; const uint64_t pair[2] = { id, 0 }; g = V_DoInsertKey(t, pair, &ins); }
        if (g->value != archive) { ++g_logCollision; return false; }   // "AutoArchive ID Collision!"
    }
    sf::Node* h = V_Find(t, id, nullptr);                              // 0x7f81f1
    if (h) { h->value = archive; return true; }
    bool ins;
    const uint64_t pair[2] = { id, 0 };
    sf::Node* n = V_DoInsertKey(t, pair, &ins);
    n->value = archive;
    return true;
}
// hashtable::erase(const_iterator) 0x7f9e20
static void V_Erase(sf::Table* t, sf::Node* node, sf::Node** bucket) {
    sf::Node* outNode = node->next;                                    // the returned iterator (unused by Unregister)
    if (!outNode) {
        sf::Node** p = bucket;
        do { ++p; } while (!*p);                                       // stops at the -1 sentinel at worst
        outNode = *p;
    }
    (void)outNode;
    sf::Node* head = *bucket;
    if (head == node) {
        *bucket = head->next;
    } else {
        sf::Node* prev = head;
        sf::Node* x = head->next;
        while (x != node) { prev = x; x = x->next; }
        prev->next = node->next;
    }
    V_Free(&t->allocator, node, 0x18);
    --t->nElements;
}
// FGameSyncManager::Unregister 0x7f9200
static void __fastcall V_Unregister(void* mgr, void* archive) {
    if (!archive) return;
    if (FlagOf(archive) == 0) return;
    sf::Table* t = TableOf(mgr);
    const uint64_t id = IdOf(archive);
    if (id == 0) { ++g_logUnregNoId; return; }
    sf::Node** bucket = nullptr;
    sf::Node* n = V_Find(t, id, &bucket);
    if (!n) { ++g_logNotIn; return; }                                  // "not in m_syncArchives"
    if (n->value != archive) { ++g_logMismatch; return; }
    V_Erase(t, n, bucket);
}

// ---------------- fake loader ----------------
static std::vector<std::string> g_loaderLog;
static void F_Log(const char* fmt, ...) {
    char b[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    g_loaderLog.push_back(b);
}
static HookImageId g_fakeExe = kHookImageExeDx12;
static Image* g_fakeImg = &g_img12;
static bool F_GetImageInfo(HookImageId image, HookImageInfo* out) {
    if (image != g_fakeExe || !g_fakeImg || !g_fakeImg->base) return false;
    out->image = image;
    out->base = reinterpret_cast<uintptr_t>(g_fakeImg->base);
    out->imageSize = g_fakeImg->size;
    return true;
}
struct HookRec { void* target; void* detour; };
static std::vector<HookRec> g_hooks;
static bool g_refuseUnregHook = false;
static bool F_InstallHook(void* target, void* detour, void** original) {
    const sf::ExeTargets& tg = g_fakeExe == kHookImageExeDx12 ? sf::kTargetsDX12 : sf::kTargetsDX11;
    unsigned char* base = g_fakeImg->base;
    if (target == base + tg.r[sf::kR_Register].rva) *original = reinterpret_cast<void*>(&V_Register);
    else if (target == base + tg.r[sf::kR_Unregister].rva) {
        if (g_refuseUnregHook) return false;
        *original = reinterpret_cast<void*>(&V_Unregister);
    } else return false;
    g_hooks.push_back(HookRec{ target, detour });
    return true;
}
static void* F_Query(const char* name) {
    if (!strcmp(name, "Log")) return reinterpret_cast<void*>(&F_Log);
    if (!strcmp(name, "InstallHook")) return reinterpret_cast<void*>(&F_InstallHook);
    if (!strcmp(name, "GetImageInfo")) return reinterpret_cast<void*>(&F_GetImageInfo);
    return nullptr;
}
static HookContext g_ctx = { sizeof(HookContext), CIV6_HOOK_API_VERSION, &F_Query };

static std::wstring TempFile(const wchar_t* name) {
    wchar_t dir[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    return std::wstring(dir) + name;
}
static void WriteIni(const char* text) {
    HANDLE h = CreateFileW(g_iniPathOverride.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD w;
    WriteFile(h, text, static_cast<DWORD>(strlen(text)), &w, nullptr);
    CloseHandle(h);
}
static std::string ReadLog() {
    std::string s;
    sf::ReadTextFile(g_logPathOverride, &s);
    return s;
}

// Plugin state back to "process just started" (a Global plugin is loaded once per process).
static void ResetPlugin() {
    if (g_csReady) EnterCriticalSection(&g_cs), LeaveCriticalSection(&g_cs);
    g_cfg = sf::Config{};
    g_origRegister = nullptr;
    g_origUnregister = nullptr;
    g_h = sf::Helpers{};
    g_vtable = nullptr;
    g_targets = nullptr;
    g_index.Invalidate();
    g_fast = 0;
    g_installed = false;
    g_regHooked = g_unregHooked = false;
    g_verifyLeft = 0;
    g_mismatchLines = 0;
    g_burst = sf::Burst{};
    g_total = sf::Burst{};
    g_burstNo = 0;
    g_auditPending = false;
    g_nsPerStep = 0.0;
    g_hooks.clear();
    g_loaderLog.clear();
    g_refuseUnregHook = false;
}
static int Load(const char* ini, HookImageId exe = kHookImageExeDx12) {
    ResetPlugin();
    WriteIni(ini);
    DeleteFileW(g_logPathOverride.c_str());
    g_fakeExe = exe;
    g_fakeImg = exe == kHookImageExeDx11 ? &g_img11 : &g_img12;
    const int r = OnLoad(&g_ctx);
    // the game helpers: the transliterations (the image buffer is not executable code)
    if (g_fast) {
        g_h.getRehash = &V_GetRehash;
        g_h.alloc = &V_Alloc;
        g_h.rehash = &V_Rehash;
        g_h.free = &V_Free;
    }
    return r;
}
typedef bool(__fastcall* DetourReg)(void*, void*);
typedef void(__fastcall* DetourUnreg)(void*, void*);
static DetourReg HookedRegister() { return g_hooks.size() > 0 ? reinterpret_cast<DetourReg>(g_hooks[0].detour) : nullptr; }
static DetourUnreg HookedUnregister() { return g_hooks.size() > 1 ? reinterpret_cast<DetourUnreg>(g_hooks[1].detour) : nullptr; }

// ---------------- fake manager / archives ----------------
static sf::Node* g_emptyBuckets[2] = { nullptr, reinterpret_cast<sf::Node*>(~0ull) };   // gpEmptyBucketArray
struct FakeManager {
    const void* vtable;
    char pad[8];
    sf::Table t;
    char rest[0xc8 - 0x10 - sizeof(sf::Table)];
};
static_assert(offsetof(FakeManager, t) == 0x10, "manager layout");
static void InitManager(FakeManager* m, const void* vtable) {   // FGameSyncManager ctor 0x7f1d50
    memset(m, 0, sizeof *m);
    m->vtable = vtable;
    m->t.buckets = g_emptyBuckets;
    m->t.nBuckets = 1;
    m->t.nElements = 0;
    m->t.maxLoad = 1.0f;
    m->t.growth = 2.0f;
    m->t.nextResize = 0;
}
static void FreeManager(FakeManager* m) {   // free nodes and buckets without tracing
    std::vector<TraceEntry>* save = g_trace;
    g_trace = nullptr;
    for (uint32_t b = 0; b < m->t.nBuckets; ++b) {
        sf::Node* x = m->t.buckets[b];
        while (x) { sf::Node* n = x->next; free(x); --g_liveAllocs; x = n; }
    }
    if (m->t.nBuckets > 1) { free(m->t.buckets); --g_liveAllocs; }
    m->t.buckets = g_emptyBuckets;
    m->t.nBuckets = 1;
    m->t.nElements = 0;
    g_trace = save;
}
struct FakeArchive { char pad[0x48]; unsigned char flag; char pad2[0xf]; uint64_t id; char pad3[0x20]; };
static_assert(offsetof(FakeArchive, flag) == 0x48 && offsetof(FakeArchive, id) == 0x58, "archive layout");

// Two worlds: A (vanilla model) and B (plugin detours). Same archives by index.
struct World {
    FakeManager* m;
    std::vector<FakeArchive> a;
    std::vector<TraceEntry> trace;
    bool plugin;
    bool Reg(size_t i) {
        g_trace = &trace;
        bool r = plugin ? HookedRegister()(m, &a[i]) : V_Register(m, &a[i]);
        g_trace = nullptr;
        return r;
    }
    void Unreg(size_t i) {
        g_trace = &trace;
        if (plugin) HookedUnregister()(m, &a[i]); else V_Unregister(m, &a[i]);
        g_trace = nullptr;
    }
    // GameCore FAutoArchive::SetID 0x9966e0
    void SetID(size_t i, uint64_t id) {
        if (id == a[i].id) return;
        if (a[i].flag) { Unreg(i); a[i].flag = 0; }
        a[i].id = id;
        if (id != 0xFFFFFFFFull && Reg(i)) a[i].flag = 1;
    }
    // FAutoArchive::load 0x996da0 (unregister if registered, header load sets the id, register)
    void Load(size_t i, uint64_t id) {
        if (a[i].flag) { Unreg(i); a[i].flag = 0; }
        a[i].id = id;
        if (id != 0xFFFFFFFFull && Reg(i)) a[i].flag = 1;
    }
    // FAutoArchive destructor 0x995830
    void Destroy(size_t i) {
        if (a[i].flag) Unreg(i);
        a[i].flag = 0;
        a[i].id = 0;
    }
};

static bool SameTables(World& A, World& B, std::string* why) {
    const sf::Table& x = A.m->t;
    const sf::Table& y = B.m->t;
    char b[200];
    if (x.nBuckets != y.nBuckets || x.nElements != y.nElements || x.maxLoad != y.maxLoad || x.growth != y.growth ||
        x.nextResize != y.nextResize) {
        snprintf(b, sizeof b, "header: n %u/%u count %u/%u nextResize %u/%u", x.nBuckets, y.nBuckets, x.nElements, y.nElements,
                 x.nextResize, y.nextResize);
        *why = b;
        return false;
    }
    if ((x.nBuckets > 1 || y.nBuckets > 1) && (x.buckets[x.nBuckets] != y.buckets[y.nBuckets] ||
                                               x.buckets[x.nBuckets] != reinterpret_cast<sf::Node*>(~0ull))) {
        *why = "sentinel";
        return false;
    }
    const FakeArchive* a0 = A.a.data();
    const FakeArchive* b0 = B.a.data();
    for (uint32_t i = 0; i < x.nBuckets; ++i) {
        const sf::Node* p = x.buckets[i];
        const sf::Node* q = y.buckets[i];
        uint32_t pos = 0;
        for (; p && q; p = p->next, q = q->next, ++pos) {
            const ptrdiff_t ia = static_cast<const FakeArchive*>(p->value) - a0;
            const ptrdiff_t ib = static_cast<const FakeArchive*>(q->value) - b0;
            if (p->key != q->key || ia != ib) {
                snprintf(b, sizeof b, "bucket %u position %u: key %llx/%llx archive %lld/%lld", i, pos,
                         static_cast<unsigned long long>(p->key), static_cast<unsigned long long>(q->key),
                         static_cast<long long>(ia), static_cast<long long>(ib));
                *why = b;
                return false;
            }
        }
        if (p || q) {
            snprintf(b, sizeof b, "bucket %u: chain lengths differ", i);
            *why = b;
            return false;
        }
    }
    for (size_t i = 0; i < A.a.size(); ++i)
        if (A.a[i].flag != B.a[i].flag || A.a[i].id != B.a[i].id) {
            snprintf(b, sizeof b, "archive %zu flag %d/%d", i, A.a[i].flag, B.a[i].flag);
            *why = b;
            return false;
        }
    return true;
}

// ---------------- random workload ----------------
struct Gen {
    std::mt19937_64 rng;
    uint32_t nextInstance = 1;
    explicit Gen(uint64_t seed) : rng(seed) {}
    uint64_t R(uint64_t n) { return n ? rng() % n : 0; }
    uint64_t Id(World& w, size_t self) {
        const uint64_t c = R(100);
        if (c < 45) {   // GameEffects modifier: {player -1, type 0x45, instance in the high dword}
            const uint32_t inst = R(4) == 0 ? static_cast<uint32_t>(R(nextInstance + 1)) : nextInstance++;
            return (static_cast<uint64_t>(inst) << 32) | 0x0045FFFFull;
        }
        if (c < 65) {   // unit/city-like: {player, type, index}
            const uint64_t player = R(8), type = 1 + R(6), idx = R(4000);
            return (idx << 32) | (type << 16) | player;
        }
        if (c < 75) return rng();
        if (c < 80) return 0;
        if (c < 85) return 0xFFFFFFFFull;
        if (c < 95) {   // an id some other archive holds right now (collision)
            const size_t j = static_cast<size_t>(R(w.a.size()));
            return w.a[j].id ? w.a[j].id : rng();
        }
        return w.a[self].id;   // same id: SetID returns at once
    }
};

struct RunResult { long long ops = 0, compared = 0; bool ok = true; std::string why; };

static RunResult RunRandom(uint64_t seed, size_t archives, long long ops, long long fullCompareFirst, long long compareEvery,
                           FakeManager* mA, FakeManager* mB, const void* vtable) {
    RunResult res;
    InitManager(mA, vtable);
    InitManager(mB, vtable);
    World A{ mA, std::vector<FakeArchive>(archives), {}, false };
    World B{ mB, std::vector<FakeArchive>(archives), {}, true };
    for (auto* w : { &A, &B }) memset(w->a.data(), 0, archives * sizeof(FakeArchive));
    Gen gen(seed);
    for (long long k = 0; k < ops; ++k) {
        const uint64_t c = gen.R(100);
        const size_t i = static_cast<size_t>(gen.R(archives));
        bool rA = false, rB = false;
        bool hasRet = false;
        if (c < 55) {
            const uint64_t id = gen.Id(A, i);
            A.SetID(i, id);
            B.SetID(i, id);
        } else if (c < 68) {
            A.Destroy(i);
            B.Destroy(i);
        } else if (c < 78) {
            const uint64_t id = gen.Id(A, i);
            A.Load(i, id);
            B.Load(i, id);
        } else if (c < 86) {   // raw register (already registered -> 1, collision -> 0, id 0 -> 0)
            hasRet = true;
            rA = A.Reg(i);
            rB = B.Reg(i);
        } else if (c < 93) {   // raw unregister with the flag forced: unknown id / other archive / registered
            const unsigned char fa = A.a[i].flag, fb = B.a[i].flag;
            A.a[i].flag = B.a[i].flag = 1;
            A.Unreg(i);
            B.Unreg(i);
            A.a[i].flag = fa;
            B.a[i].flag = fb;
        } else if (c < 97) {   // a burst of new modifiers (grows the table, rehashes)
            const size_t n = static_cast<size_t>(gen.R(64));
            for (size_t j = 0; j < n; ++j) {
                const size_t x = static_cast<size_t>(gen.R(archives));
                const uint64_t id = (static_cast<uint64_t>(gen.nextInstance++) << 32) | 0x0045FFFFull;
                A.SetID(x, id);
                B.SetID(x, id);
            }
        } else {               // a burst of destructions (game end / unit deaths)
            const size_t n = static_cast<size_t>(gen.R(128));
            for (size_t j = 0; j < n; ++j) {
                const size_t x = static_cast<size_t>(gen.R(archives));
                A.Destroy(x);
                B.Destroy(x);
            }
        }
        ++res.ops;
        if (hasRet && rA != rB) {
            res.ok = false;
            res.why = "return value differs at op " + std::to_string(k);
            break;
        }
        if (A.trace.size() != B.trace.size() || !std::equal(A.trace.begin(), A.trace.end(), B.trace.begin())) {
            res.ok = false;
            res.why = "helper call sequence differs at op " + std::to_string(k);
            break;
        }
        A.trace.clear();
        B.trace.clear();
        if (k < fullCompareFirst || k % compareEvery == 0 || k == ops - 1) {
            ++res.compared;
            std::string why;
            if (!SameTables(A, B, &why)) {
                res.ok = false;
                res.why = "op " + std::to_string(k) + ": " + why;
                break;
            }
        }
    }
    FreeManager(mA);
    FreeManager(mB);
    return res;
}

// ---------------- tests ----------------
static const sf::ExeTargets& Tg12() { return sf::kTargetsDX12; }
static const void* Vt12() { return g_img12.base + sf::kTargetsDX12.vtable; }
static const void* Vt11() { return g_img11.base + sf::kTargetsDX11.vtable; }

static void TestConfig() {
    sf::Config c = sf::ParseConfig("\xEF\xBB\xBF[Civ6Perf_SyncFix]\r\nEnable=0 ; x\nVerify=123\nAudit=off\nBurstGapMs=50\nFoo=1\nVerify=abc\n");
    Check(!c.enable && c.verify == 123 && !c.audit && c.burstGapMs == 100 && c.warnings.size() == 2, "ini parsing (BOM, comments, clamp, warnings)");
    sf::Config d = sf::ParseConfig("");
    Check(d.enable && d.verify == 0 && d.audit && d.burstGapMs == 2000, "ini defaults: Enable=1 Verify=0 Audit=1 BurstGapMs=2000");
}

static void TestLoadAndVerify() {
    // DX12, defaults
    int r = Load("Enable=1\n");
    Check(r == 1 && g_fast == 1 && g_hooks.size() == 2, "DX12: all ranges verified, Register and Unregister hooked");
    Check(g_hooks.size() == 2 && g_hooks[0].target == g_img12.base + 0x7f77c0 && g_hooks[1].target == g_img12.base + 0x7f9200,
          "DX12: hooks at 0x7f77c0 / 0x7f9200");
    Check(OnLoad(&g_ctx) == 1 && g_hooks.size() == 2, "second OnLoad is a no-op (Global plugin, idempotent)");
    // DX11
    r = Load("Enable=1\n", kHookImageExeDx11);
    Check(r == 1 && g_fast == 1 && g_hooks.size() == 2 && g_hooks[0].target == g_img11.base + 0x7f65b0 &&
              g_hooks[1].target == g_img11.base + 0x7f7ff0, "DX11: verified, hooks at 0x7f65b0 / 0x7f7ff0");
    // Enable=0
    r = Load("Enable=0\n");
    Check(r == 1 && g_fast == 0 && g_hooks.empty(), "Enable=0: nothing hooked");
    // unknown executable
    ResetPlugin();
    WriteIni("");
    g_fakeExe = kHookImageInvalid;
    r = OnLoad(&g_ctx);
    Check(r == 0 && g_hooks.empty(), "unknown executable: refused, nothing hooked");
    // every range: one changed byte -> refused
    bool allRefused = true;
    for (int i = 0; i < sf::kRangeCount; ++i) {
        unsigned char* p = g_img12.base + Tg12().r[i].rva + Tg12().r[i].len / 2;
        const unsigned char old = *p;
        *p ^= 0x01;
        r = Load("");
        if (r != 0 || !g_hooks.empty() || g_fast) allRefused = false;
        *p = old;
    }
    Check(allRefused, "one changed byte in any of the 11 verified ranges -> refused, nothing hooked");
    // entry hooked by another plugin
    unsigned char* e = g_img12.base + 0x7f77c0;
    unsigned char save[5];
    memcpy(save, e, 5);
    e[0] = 0xE9;
    r = Load("");
    memcpy(e, save, 5);
    Check(r == 0 && g_hooks.empty() && ReadLog().find("another plugin hooks it") != std::string::npos,
          "Register entry already jumped (another plugin) -> refused with a message");
    // vtable slot changed
    uint64_t* vt = reinterpret_cast<uint64_t*>(g_img12.base + Tg12().vtable);
    const uint64_t s0 = vt[0];
    vt[0] += 0x10;
    r = Load("");
    vt[0] = s0;
    Check(r == 0 && g_hooks.empty(), "vtable slot 0 not Register -> refused");
    // loader refuses the second hook
    ResetPlugin();
    WriteIni("");
    g_fakeExe = kHookImageExeDx12;
    g_fakeImg = &g_img12;
    g_refuseUnregHook = true;
    r = OnLoad(&g_ctx);
    g_refuseUnregHook = false;
    Check(r == 1 && g_fast == 0 && g_hooks.size() == 1, "loader refuses Unregister hook -> fast path off (Register detour passes through)");
    // pass-through detour behaves like vanilla
    static FakeManager mA, mB;
    InitManager(&mA, Vt12());
    InitManager(&mB, Vt12());
    FakeArchive arA = {}, arB = {};
    arA.id = arB.id = (7ull << 32) | 0x0045FFFF;
    const bool ra = V_Register(&mA, &arA);
    const bool rb = HookedRegister()(&mB, &arB);
    Check(ra == rb && mA.t.nElements == 1 && mB.t.nElements == 1, "pass-through detour = original");
    FreeManager(&mA);
    FreeManager(&mB);
}

static void TestRandom(const char* ini, const char* label, int seeds, long long ops, size_t archives, HookImageId exe) {
    Load(ini, exe);
    const void* vt = exe == kHookImageExeDx11 ? Vt11() : Vt12();
    static FakeManager mA, mB;
    long long total = 0, compared = 0;
    bool ok = g_fast == 1;
    std::string why = ok ? "" : "plugin not active";
    for (int s = 0; s < seeds && ok; ++s) {
        RunResult r = RunRandom(0x5eed0000ull + static_cast<uint64_t>(s) * 7919ull + (exe == kHookImageExeDx11 ? 99 : 0), archives, ops,
                                20000, 97, &mA, &mB, vt);
        total += r.ops;
        compared += r.compared;
        if (!r.ok) { ok = false; why = "seed " + std::to_string(s) + ": " + r.why; }
        if (!g_fast) { ok = false; why = "fast path switched itself off: " + ReadLog(); }
    }
    char name[400];
    snprintf(name, sizeof name, "%s: %d seeds x %lld ops (%zu archives): %lld ops, %lld full table comparisons, identical%s%s", label,
             seeds, ops, archives, total, compared, ok ? "" : " - ", why.c_str());
    Check(ok, name);
    Check(g_total.mismatches == 0, "  no verify/audit mismatch");
    printf("      stats: register %lld (inserted %lld, already %lld, original %lld), unregister %lld (erased %lld, original %lld), "
           "rehash %lld, rebuild %lld, verified %lld; vanilla log paths: no-id %lld, collision %lld, unreg no-id %lld, not-in %lld, "
           "other-archive %lld\n",
           g_total.regCalls, g_total.regInserted, g_total.regAlready, g_total.regOriginal, g_total.unregCalls, g_total.unregErased,
           g_total.unregOriginal, g_total.rehashes, g_total.rebuilds, g_total.verified, g_logRegNoId, g_logCollision, g_logUnregNoId,
           g_logNotIn, g_logMismatch);
}

// Large table: one stream that grows to 120k entries (all modifier ids in one bucket + others),
// many rehashes, then tears most of it down. Compared at checkpoints.
static void TestLarge() {
    Load("Verify=50000\nAudit=1\nBurstGapMs=100\n");
    static FakeManager mA, mB;
    InitManager(&mA, Vt12());
    InitManager(&mB, Vt12());
    const size_t n = 120000;
    World A{ &mA, std::vector<FakeArchive>(n), {}, false };
    World B{ &mB, std::vector<FakeArchive>(n), {}, true };
    memset(A.a.data(), 0, n * sizeof(FakeArchive));
    memset(B.a.data(), 0, n * sizeof(FakeArchive));
    std::mt19937_64 rng(42);
    bool ok = true;
    std::string why;
    // register: 70% modifiers (one bucket), 30% unit-like
    for (size_t i = 0; i < n && ok; ++i) {
        const uint64_t id = (rng() % 10 < 7) ? ((static_cast<uint64_t>(i + 1) << 32) | 0x0045FFFF)
                                             : ((static_cast<uint64_t>(i) << 32) | ((1 + rng() % 6) << 16) | (rng() % 8));
        A.SetID(i, id);
        B.SetID(i, id);
        if (A.trace.size() != B.trace.size() || !std::equal(A.trace.begin(), A.trace.end(), B.trace.begin())) { ok = false; why = "trace"; }
        A.trace.clear();
        B.trace.clear();
        if (i % 20000 == 19999 && !SameTables(A, B, &why)) ok = false;
    }
    const uint32_t buckets = mB.t.nBuckets;
    Sleep(150);   // end the burst -> the next operation audits
    // tear down in random order, re-register some
    std::vector<size_t> order(n);
    for (size_t i = 0; i < n; ++i) order[i] = i;
    std::shuffle(order.begin(), order.end(), rng);
    for (size_t k = 0; k < n && ok; ++k) {
        const size_t i = order[k];
        if (k % 5 == 0) { A.SetID(i, A.a[i].id ^ (1ull << 40)); B.SetID(i, B.a[i].id ^ (1ull << 40)); }
        else { A.Destroy(i); B.Destroy(i); }
        if (A.trace.size() != B.trace.size() || !std::equal(A.trace.begin(), A.trace.end(), B.trace.begin())) { ok = false; why = "trace"; }
        A.trace.clear();
        B.trace.clear();
        if (k % 20000 == 19999 && !SameTables(A, B, &why)) ok = false;
    }
    if (ok && !SameTables(A, B, &why)) ok = false;
    char name[300];
    snprintf(name, sizeof name, "large: 120k registrations (%u buckets after growth, %lld rehashes), shuffled teardown, identical%s%s",
             buckets, g_total.rehashes, ok ? "" : " - ", why.c_str());
    Check(ok && g_fast == 1, name);
    const std::string log = ReadLog();
    Check(log.find("audit ok") != std::string::npos && g_total.verified == 50000 && g_total.mismatches == 0,
          "large: Verify=50000 all matched, audit at the burst boundary passed");
    FreeManager(&mA);
    FreeManager(&mB);
}

// The table changed behind the plugin's back (count changes): detected, index rebuilt, still identical.
static void TestExternalMutation() {
    Load("Audit=1\n");
    static FakeManager mA, mB;
    InitManager(&mA, Vt12());
    InitManager(&mB, Vt12());
    World A{ &mA, std::vector<FakeArchive>(200), {}, false };
    World B{ &mB, std::vector<FakeArchive>(200), {}, true };
    memset(A.a.data(), 0, 200 * sizeof(FakeArchive));
    memset(B.a.data(), 0, 200 * sizeof(FakeArchive));
    for (size_t i = 0; i < 100; ++i) {
        const uint64_t id = (static_cast<uint64_t>(i + 1) << 32) | 0x0045FFFF;
        A.SetID(i, id);
        B.SetID(i, id);
    }
    // an unknown mutator: vanilla register directly on B (and the same on A)
    A.a[150].id = B.a[150].id = (999ull << 32) | 0x0045FFFF;
    V_Register(&mA, &A.a[150]);
    V_Register(&mB, &B.a[150]);
    A.a[150].flag = B.a[150].flag = 1;
    const long long rb = g_index.Rebuilds();
    for (size_t i = 100; i < 140; ++i) {
        const uint64_t id = (static_cast<uint64_t>(i + 1) << 32) | 0x0045FFFF;
        A.SetID(i, id);
        B.SetID(i, id);
    }
    A.Destroy(150);
    B.Destroy(150);
    std::string why;
    const bool same = SameTables(A, B, &why);
    Check(same && g_fast == 1 && g_index.Rebuilds() > rb && ReadLog().find("changed outside") != std::string::npos,
          "external insert behind the hooks: detected by the fingerprint, index rebuilt, results identical");
    FreeManager(&mA);
    FreeManager(&mB);
}

// Same-count corruption (two nodes swapped in a chain, count unchanged): Verify catches it before acting.
static void SwapFirstTwo(FakeManager* m, uint32_t b) {
    sf::Node* h = m->t.buckets[b];
    sf::Node* s = h->next;
    h->next = s->next;
    s->next = h;
    m->t.buckets[b] = s;
}
static void TestCorruptionCaught(bool verify) {
    Load(verify ? "Verify=1000000\nAudit=0\n" : "Verify=0\nAudit=1\nBurstGapMs=100\n");
    static FakeManager mA, mB;
    InitManager(&mA, Vt12());
    InitManager(&mB, Vt12());
    World A{ &mA, std::vector<FakeArchive>(300), {}, false };
    World B{ &mB, std::vector<FakeArchive>(300), {}, true };
    memset(A.a.data(), 0, 300 * sizeof(FakeArchive));
    memset(B.a.data(), 0, 300 * sizeof(FakeArchive));
    for (size_t i = 0; i < 200; ++i) {
        const uint64_t id = (static_cast<uint64_t>(i + 1) << 32) | 0x0045FFFF;
        A.SetID(i, id);
        B.SetID(i, id);
    }
    const uint32_t b = 0x0045FFFFu % mB.t.nBuckets;
    SwapFirstTwo(&mA, b);
    SwapFirstTwo(&mB, b);
    if (!verify) Sleep(150);
    // operations after the corruption: B must keep behaving exactly like A
    for (size_t i = 0; i < 200; i += 3) { A.Destroy(i); B.Destroy(i); }
    for (size_t i = 200; i < 260; ++i) {
        const uint64_t id = (static_cast<uint64_t>(i + 1) << 32) | 0x0045FFFF;
        A.SetID(i, id);
        B.SetID(i, id);
    }
    std::string why;
    const bool same = SameTables(A, B, &why);
    const std::string log = ReadLog();
    Check(same && g_fast == 0 &&
              log.find(verify ? "VERIFY MISMATCH" : "AUDIT MISMATCH") != std::string::npos && log.find("fast path OFF") != std::string::npos,
          verify ? "same-count corruption: Verify detects it before acting, fast path off, results stay identical to vanilla"
                 : "same-count corruption: Audit detects it at the burst boundary, fast path off, results stay identical");
    FreeManager(&mA);
    FreeManager(&mB);
}

// The head check: an insert the plugin did not see sits at the head of its bucket; with the same count
// (one unseen erase elsewhere) the fingerprint cannot see it, the head check must.
static void TestHeadCheck() {
    Load("Audit=0\n");
    static FakeManager mA, mB;
    InitManager(&mA, Vt12());
    InitManager(&mB, Vt12());
    World A{ &mA, std::vector<FakeArchive>(100), {}, false };
    World B{ &mB, std::vector<FakeArchive>(100), {}, true };
    memset(A.a.data(), 0, 100 * sizeof(FakeArchive));
    memset(B.a.data(), 0, 100 * sizeof(FakeArchive));
    for (size_t i = 0; i < 50; ++i) {
        const uint64_t id = (static_cast<uint64_t>(i + 1) << 32) | 0x0045FFFF;
        A.SetID(i, id);
        B.SetID(i, id);
    }
    // unseen: erase archive 3 (unit bucket? no - same modifier bucket, not the head) and insert archive 60
    for (World* w : { &A, &B }) {
        V_Unregister(w->m, &w->a[3]);
        w->a[3].flag = 0;
        w->a[60].id = (777ull << 32) | 0x0045FFFF;
        V_Register(w->m, &w->a[60]);
        w->a[60].flag = 1;
    }
    // now register another modifier through the plugin: bucket head is unknown to the index
    A.a[61].id = 0; B.a[61].id = 0;
    A.SetID(61, (778ull << 32) | 0x0045FFFF);
    B.SetID(61, (778ull << 32) | 0x0045FFFF);
    std::string why;
    const bool same = SameTables(A, B, &why);
    Check(same && g_fast == 1 && ReadLog().find("index inconsistent at register") != std::string::npos,
          "unseen insert+erase with unchanged count: head check detects it, index rebuilt, results identical");
    FreeManager(&mA);
    FreeManager(&mB);
}

// ---------------- benchmark ----------------
static double NowMs() {
    LARGE_INTEGER q, f;
    QueryPerformanceCounter(&q);
    QueryPerformanceFrequency(&f);
    return 1000.0 * static_cast<double>(q.QuadPart) / static_cast<double>(f.QuadPart);
}
static void Bench() {
    printf("synthetic: N modifier ids {player -1, type 0x45, instance} registered, then all unregistered in random order\n");
    printf("%8s  %14s %14s   %14s %14s\n", "N", "vanilla reg", "plugin reg", "vanilla unreg", "plugin unreg");
    for (size_t n : { 50000u, 100000u, 150000u }) {
        double t[4];
        for (int side = 0; side < 2; ++side) {
            if (side == 1) Load("Audit=1\nBurstGapMs=100000\n");
            static FakeManager m;
            InitManager(&m, Vt12());
            World w{ &m, std::vector<FakeArchive>(n), {}, side == 1 };
            memset(w.a.data(), 0, n * sizeof(FakeArchive));
            double t0 = NowMs();
            for (size_t i = 0; i < n; ++i) w.SetID(i, (static_cast<uint64_t>(i + 1) << 32) | 0x0045FFFF);
            double t1 = NowMs();
            std::vector<size_t> order(n);
            for (size_t i = 0; i < n; ++i) order[i] = i;
            std::shuffle(order.begin(), order.end(), std::mt19937_64(7));
            for (size_t i : order) w.Destroy(i);
            double t2 = NowMs();
            t[side * 2] = t1 - t0;
            t[side * 2 + 1] = t2 - t1;
            FreeManager(&m);
        }
        printf("%8zu  %12.0f ms %12.1f ms   %12.0f ms %12.1f ms\n", n, t[0], t[2], t[1], t[3]);
        fflush(stdout);
    }
}

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    g_iniPathOverride = TempFile(L"Civ6Perf_SyncFix_test.ini");
    g_logPathOverride = TempFile(L"Civ6Perf_SyncFix_test.log");
    g_testNoThread = true;
    if (!MapImage(GameBinDir() + L"CivilizationVI_DX12.exe", &g_img12) ||
        !MapImage(GameBinDir() + L"CivilizationVI.exe", &g_img11)) {
        printf("cannot read the game executables\n");
        return 2;
    }
    RebaseVtable(g_img12, sf::kTargetsDX12);
    RebaseVtable(g_img11, sf::kTargetsDX11);
    g_primes = reinterpret_cast<const uint32_t*>(g_img12.base + sf::kTargetsDX12.r[sf::kR_PrimeTable].rva);
    if (argc > 1 && !strcmp(argv[1], "--bench")) {
        Bench();
        return 0;
    }
    TestConfig();
    TestLoadAndVerify();
    TestRandom("Audit=1\nBurstGapMs=100000\n", "random DX12, Audit", 40, 60000, 1500, kHookImageExeDx12);
    TestRandom("Verify=100000000\nAudit=1\nBurstGapMs=100000\n", "random DX12, Verify every op", 10, 60000, 1500, kHookImageExeDx12);
    TestRandom("Audit=0\n", "random DX11, no audit", 10, 60000, 3000, kHookImageExeDx11);
    TestRandom("Audit=1\nBurstGapMs=100000\n", "random DX12, small pool (heavy reuse/collision)", 20, 60000, 60, kHookImageExeDx12);
    if (!(argc > 1 && !strcmp(argv[1], "--quick"))) TestLarge();
    TestExternalMutation();
    TestCorruptionCaught(true);
    TestCorruptionCaught(false);
    TestHeadCheck();
    printf("live allocations at exit: %lld\n", g_liveAllocs);
    Check(g_liveAllocs == 0, "no leaked nodes or bucket arrays (model + plugin share the allocator)");
    printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
