// Civ6Perf_Terrain - 文明6性能优化-地形 / Civ6 Performance - Terrain.
// Civ6DllLoader 1.5.5 Global plugin (hooks the game executable, CivilizationVI_DX12.exe and CivilizationVI.exe).
//
// Problem: on every load the game builds, for each quarter of each terrain tile, the list of plots close to it. It
// tests every plot of the map against every quarter: about 37 million tests, 1.5-2.3 s on a 106x66 map, one thread.
//
// Fix: only the rows and columns that can pass are tested, with the same float expressions and in the same order, so
// the list is byte for byte the same. It goes into the game's own two arrays, allocated with the game's allocator.
// Anything unusual (sizes, positions that are not an even grid, no memory) goes to the original function.
//
// Safety: every function that creates, fills, reads or frees the list is hashed and compared with the analysed
// executables (tools/gen_targets.py); any difference -> nothing is hooked. VerifyTilePlots=N lets the original do the
// first N calls and only compares; a difference switches the fast path off for the session.
#ifndef CIV6_PLUGIN_GLOBAL
#define CIV6_PLUGIN_GLOBAL
#endif
#include "HookAPI.h"
#include "TerrainTargets.h"
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static const char* const kPlugin = "Civ6Perf_Terrain";
static const wchar_t* const kPluginW = L"Civ6Perf_Terrain";
static const char* const kVersion = "0.1.0";

struct PlotRef { int32_t col, row; };
struct TileRecord { int32_t start[4], count[4]; };   // one per terrain tile; the four quarters index into the plot array
template <class T> struct GameArray {                // the game's growing array; only the part used here
    T* data;             // from Alloc (_aligned_malloc, 16), freed with Release (_aligned_free)
    uint32_t capacity;
    uint32_t unused;
    uint32_t count;
};
static_assert(sizeof(PlotRef) == 8 && sizeof(TileRecord) == 32 && offsetof(GameArray<PlotRef>, count) == 0x10, "game layout");

// Fields of the terrain object (offsets checked by gen_targets.py through the functions that use them).
enum : size_t {
    kOffAxisCol = 0xd0, kOffAxisRow = 0xe0, kOffAxisSum = 0xf0, kOffOrigin = 0x100,   // hex grid -> world, x and y floats
    kOffPlotsWide = 0x150, kOffPlotsHigh = 0x154, kOffWrap = 0x158,
    kOffTilesWide = 0x5a0, kOffTilesHigh = 0x5a4, kOffTiles = 0x5a8,                  // tile = 0x3b0 bytes, quarter boxes at +0x44
    kOffRecords = 0x1298, kOffPlots = 0x12b0
};
static constexpr size_t kTileSize = 0x3b0, kQuarterBox = 0x44, kQuarterStep = 0x20;
static constexpr int kMaxSide = 1024;
static constexpr int kMaxEntries = 1 << 26;

typedef void(__fastcall* FnTilePlots)(void* self);
typedef void(__fastcall* FnHexCorners)(float* corners, const void* axes);
typedef void(__fastcall* FnPointBounds)(float* box, const float* points, uint32_t count);
typedef void*(__fastcall* FnAlloc)(size_t size, size_t align);
typedef void(__fastcall* FnRelease)(void* p);

static HookAPI* g_api = nullptr;
static FnTilePlots g_origTilePlots = nullptr;
static FnHexCorners g_hexCorners = nullptr;
static FnPointBounds g_pointBounds = nullptr;
static FnAlloc g_alloc = nullptr;
static FnRelease g_release = nullptr;
static bool g_installed = false;
static volatile LONG g_fast = 0;
static volatile LONG g_verifyLeft = 0;
static long long g_qpcFreq = 1;
static std::wstring g_logPath;
static SRWLOCK g_logLock = SRWLOCK_INIT;
static std::wstring g_iniPathOverride, g_logPathOverride;   // offline tests only

// ---- log ----
static void LogLine(const char* msg) {
    if (g_logPath.empty()) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    char line[1200];
    const int n = snprintf(line, sizeof line, "[%04u-%02u-%02u %02u:%02u:%02u.%03u] %s\r\n", st.wYear, st.wMonth, st.wDay, st.wHour,
                           st.wMinute, st.wSecond, st.wMilliseconds, msg);
    if (n <= 0) return;
    AcquireSRWLockExclusive(&g_logLock);
    HANDLE h = CreateFileW(g_logPath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD w = 0;
        WriteFile(h, line, static_cast<DWORD>(n < static_cast<int>(sizeof line) ? n : sizeof line - 1), &w, nullptr);
        CloseHandle(h);
    }
    ReleaseSRWLockExclusive(&g_logLock);
}
static void Say(const char* fmt, ...) {
    char msg[1000];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    if (g_api && g_api->Log) g_api->Log("%s", msg);
    LogLine(msg);
}
static long long Qpc() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return q.QuadPart;
}
static double Ms(long long t) { return 1000.0 * static_cast<double>(t) / static_cast<double>(g_qpcFreq); }

// ---- the list ----
template <class T> static T& At(void* p, size_t o) { return *reinterpret_cast<T*>(static_cast<unsigned char*>(p) + o); }
static GameArray<TileRecord>& Records(void* c) { return At<GameArray<TileRecord>>(c, kOffRecords); }
static GameArray<PlotRef>& Plots(void* c) { return At<GameArray<PlotRef>>(c, kOffPlots); }

struct PlotList {   // our result, on the C heap until it is copied into the game's arrays
    TileRecord* recs = nullptr;
    PlotRef* plots = nullptr;
    int tiles = 0, count = 0;
    PlotList() = default;
    PlotList(const PlotList&) = delete;
    PlotList& operator=(const PlotList&) = delete;
    ~PlotList() { free(recs); free(plots); }
};
template <class T> static bool Sane(const GameArray<T>& a) { return a.count <= a.capacity && (a.data || !a.capacity); }

// false = unusual input or no memory; nothing of the game's has been changed.
static bool BuildList(void* c, PlotList* out) {
    const int W = At<int>(c, kOffPlotsWide), H = At<int>(c, kOffPlotsHigh), tw = At<int>(c, kOffTilesWide), th = At<int>(c, kOffTilesHigh);
    const unsigned char wrap = At<unsigned char>(c, kOffWrap);
    const unsigned char* tiles = At<unsigned char*>(c, kOffTiles);
    if (W < 1 || H < 1 || tw < 1 || th < 1 || W > kMaxSide || H > kMaxSide || tw > kMaxSide || th > kMaxSide || wrap > 1 || !tiles) return false;
    if (!Sane(Records(c)) || !Sane(Plots(c))) return false;
    float corners[12] = {}, box[4] = {};   // box = bounds of one plot's hexagon around its centre: min x, min y, max x, max y
    g_hexCorners(corners, &At<char>(c, kOffAxisCol));
    g_pointBounds(box, corners, 6);
    for (float v : box) if (!std::isfinite(v)) return false;
    const float marginX = (box[2] - box[0]) * 0.1f, marginY = (box[3] - box[1]) * 0.1f;

    // Centre of every plot, plus one column on each side (the game also visits -1 and W, which wrap around).
    const float cx = At<float>(c, kOffAxisCol), cy = At<float>(c, kOffAxisCol + 4), rx = At<float>(c, kOffAxisRow), ry = At<float>(c, kOffAxisRow + 4);
    const float sx = At<float>(c, kOffAxisSum), sy = At<float>(c, kOffAxisSum + 4), ox = At<float>(c, kOffOrigin), oy = At<float>(c, kOffOrigin + 4);
    const int stride = W + 2;
    struct Row { float x0, minY, maxY; };
    struct Centres {
        float* xy; Row* rows;
        ~Centres() { free(xy); free(rows); }
    } m{ static_cast<float*>(malloc(sizeof(float) * 2 * static_cast<size_t>(stride) * H)), static_cast<Row*>(malloc(sizeof(Row) * H)) };
    if (!m.xy || !m.rows) return false;
    float *px = m.xy, *py = m.xy + static_cast<size_t>(stride) * H, step = 0;
    for (int r = 0; r < H; ++r) {
        float *x = px + static_cast<size_t>(r) * stride, *y = py + static_cast<size_t>(r) * stride;
        for (int k = 0; k < stride; ++k) {
            const float R = static_cast<float>(r), Q = static_cast<float>(k - 1 - (r >> 1)), S = R + Q;
            x[k] = R * rx + Q * cx - S * sx + ox;
            y[k] = R * ry + Q * cy - S * sy + oy;
            if (!std::isfinite(x[k]) || !std::isfinite(y[k])) return false;
        }
        if (r == 0) step = (x[stride - 1] - x[0]) / static_cast<float>(stride - 1);
        if (!std::isfinite(step) || !(step > 0)) return false;
        Row& row = m.rows[r];
        row = { x[0], y[0], y[0] };
        for (int k = 0; k < stride; ++k) {   // within half a column of an even grid, or the column window below is not valid
            if (!(std::fabs(x[k] - (x[0] + static_cast<float>(k) * step)) < step * 0.5f)) return false;
            if (y[k] < row.minY) row.minY = y[k];
            if (y[k] > row.maxY) row.maxY = y[k];
        }
    }

    size_t cap = static_cast<size_t>(tw) * th * 48 + 64;
    out->tiles = tw * th;
    out->recs = static_cast<TileRecord*>(malloc(static_cast<size_t>(out->tiles) * sizeof(TileRecord)));
    out->plots = static_cast<PlotRef*>(malloc(cap * sizeof(PlotRef)));
    if (!out->recs || !out->plots) return false;
    for (int t = 0; t < out->tiles; ++t)
        for (int k = 0; k < 4; ++k) {
            const float* q = reinterpret_cast<const float*>(tiles + static_cast<size_t>(t) * kTileSize + kQuarterBox + static_cast<size_t>(k) * kQuarterStep);
            const float x0 = q[0] - marginX, y0 = q[1] - marginY, x1 = q[3] + marginX, y1 = q[4] + marginY;
            const float lo = (x0 - box[2]) / step, hi = (x1 - box[0]) / step;
            if (!(std::fabs(lo) < 1e6f) || !(std::fabs(hi) < 1e6f) || !std::isfinite(y0) || !std::isfinite(y1)) return false;
            const int start = out->count;
            for (int r = 0; r < H; ++r) {
                const Row& row = m.rows[r];
                if (y0 > row.maxY + box[3] || y1 < row.minY + box[1]) continue;
                int from = static_cast<int>(floorf((x0 - box[2] - row.x0) / step)) - 2, to = static_cast<int>(ceilf((x1 - box[0] - row.x0) / step)) + 2;
                if (from < 0) from = 0;
                if (to > stride - 1) to = stride - 1;
                const float *x = px + static_cast<size_t>(r) * stride, *y = py + static_cast<size_t>(r) * stride;
                for (int i = from; i <= to; ++i) {
                    int col = i - 1;
                    if (col < 0 || col >= W) {
                        if (!wrap) continue;
                        col = col < 0 ? W - 1 : 0;
                    }
                    if (x0 > x[i] + box[2] || x1 < x[i] + box[0] || y0 > y[i] + box[3] || y1 < y[i] + box[1]) continue;
                    if (static_cast<size_t>(out->count) == cap) {
                        if (out->count >= kMaxEntries) return false;
                        void* bigger = realloc(out->plots, cap * 2 * sizeof(PlotRef));
                        if (!bigger) return false;
                        out->plots = static_cast<PlotRef*>(bigger);
                        cap *= 2;
                    }
                    out->plots[out->count++] = { col, r };
                }
            }
            out->recs[t].start[k] = start;
            out->recs[t].count[k] = out->count - start;
        }
    return true;
}

// Leaves both arrays as the original would: the record array sized exactly, the plot array doubled from its old
// capacity as by one-by-one appends, old blocks released. false = no memory, nothing changed.
static bool StoreList(void* c, const PlotList& l) {
    GameArray<TileRecord>& recs = Records(c);
    GameArray<PlotRef>& plots = Plots(c);
    const uint32_t tiles = static_cast<uint32_t>(l.tiles), count = static_cast<uint32_t>(l.count);
    uint32_t cap = plots.capacity;
    while (cap < count) cap = cap ? cap * 2 : 1;   // count <= 2^27, and a larger old capacity never enters the loop
    void* newRecs = recs.capacity < tiles ? g_alloc(static_cast<size_t>(tiles) * sizeof(TileRecord), 16) : nullptr;
    void* newPlots = plots.capacity < count ? g_alloc(static_cast<size_t>(cap) * sizeof(PlotRef), 16) : nullptr;
    if ((recs.capacity < tiles && !newRecs) || (plots.capacity < count && !newPlots)) {
        if (newRecs) g_release(newRecs);
        if (newPlots) g_release(newPlots);
        return false;
    }
    if (newRecs) {
        g_release(recs.data);
        recs.data = static_cast<TileRecord*>(newRecs);
        recs.capacity = tiles;
    }
    if (newPlots) {
        g_release(plots.data);
        plots.data = static_cast<PlotRef*>(newPlots);
        plots.capacity = cap;
    }
    memcpy(recs.data, l.recs, static_cast<size_t>(tiles) * sizeof(TileRecord));
    if (count) memcpy(plots.data, l.plots, static_cast<size_t>(count) * sizeof(PlotRef));
    recs.count = tiles;
    plots.count = count;
    return true;
}
static bool SameList(void* c, const PlotList& l) {
    const GameArray<TileRecord>& recs = Records(c);
    const GameArray<PlotRef>& plots = Plots(c);
    return recs.count == static_cast<uint32_t>(l.tiles) && plots.count == static_cast<uint32_t>(l.count) &&
           !memcmp(recs.data, l.recs, static_cast<size_t>(l.tiles) * sizeof(TileRecord)) &&
           (!l.count || !memcmp(plots.data, l.plots, static_cast<size_t>(l.count) * sizeof(PlotRef)));
}

static void __fastcall Detour_TilePlots(void* self) {
    void* c = g_fast && self ? At<void*>(self, 8) : nullptr;   // the terrain object
    if (!c) return g_origTilePlots(self);
    PlotList l;
    const long long t0 = Qpc();
    if (g_verifyLeft > 0 && InterlockedDecrement(&g_verifyLeft) >= 0) {
        g_origTilePlots(self);
        const long long t1 = Qpc();
        const bool built = BuildList(c, &l);
        const long long t2 = Qpc();
        if (!built) return Say("%s: verify skipped, unusual map data, original used / 数据特殊，用原版", kPlugin);
        if (SameList(c, l)) return Say("%s: verify same, %d entries, original %.0f ms, new %.2f ms / 校验一致", kPlugin, l.count, Ms(t1 - t0), Ms(t2 - t1));
        InterlockedExchange(&g_fast, 0);
        return Say("%s: VERIFY MISMATCH, original used, switched off for this session / 校验不一致，已用原版结果并关闭", kPlugin);
    }
    if (BuildList(c, &l) && StoreList(c, l)) return Say("%s: %dx%d plots, %d tiles, %.2f ms", kPlugin, At<int>(c, kOffPlotsWide), At<int>(c, kOffPlotsHigh), l.tiles, Ms(Qpc() - t0));
    g_origTilePlots(self);
    Say("%s: unusual map data or no memory, original used / 数据特殊或内存不足，用原版", kPlugin);
}

// ---- start ----
static std::wstring PluginDir() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&PluginDir), &self);
    wchar_t path[1024] = {};
    GetModuleFileNameW(self, path, 1023);
    const std::wstring p(path);
    const size_t slash = p.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : p.substr(0, slash);
}
static std::wstring DefaultLogPath() {
    wchar_t base[MAX_PATH] = {};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (!n || n >= MAX_PATH) return std::wstring();
    return std::wstring(base) + L"\\Firaxis Games\\Sid Meier's Civilization VI\\Logs\\Civ6Perf_Terrain.log";
}
static uint64_t Fnv1a64(const unsigned char* p, size_t n) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x100000001b3ull;
    return h;
}
static bool VerifyCode(const tt::ExeTargets& tg, uintptr_t base, size_t imageSize, std::string* failed) {
    for (const tt::RangeRef& r : tg.r)
        if (static_cast<size_t>(r.rva) + r.len > imageSize || Fnv1a64(reinterpret_cast<const unsigned char*>(base + r.rva), r.len) != r.fnv)
            *failed += (failed->empty() ? "" : ", ") + std::string(r.name);
    return failed->empty();
}

extern "C" __declspec(dllexport) int OnLoad(HookContext* ctx) {
    if (!HookContext_IsCompatible(ctx)) return 0;
    if (g_installed) return 1;   // Global plugins stay loaded; never hook twice
    g_api = HookAPI_Resolve(ctx);
    if (!HookAPI_RequireAll(g_api, &HookAPI::Log, &HookAPI::InstallHook, &HookAPI::GetImageInfo)) return 0;
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    g_qpcFreq = freq.QuadPart > 0 ? freq.QuadPart : 1;
    g_logPath = g_logPathOverride.empty() ? DefaultLogPath() : g_logPathOverride;
    const std::wstring ini = g_iniPathOverride.empty() ? PluginDir() + L"\\Civ6Perf_Terrain.ini" : g_iniPathOverride;
    const bool enable = GetPrivateProfileIntW(kPluginW, L"TilePlots", 1, ini.c_str()) != 0;
    const int verify = static_cast<int>(GetPrivateProfileIntW(kPluginW, L"VerifyTilePlots", 0, ini.c_str()));
    Say("%s %s: TilePlots=%d VerifyTilePlots=%d", kPlugin, kVersion, enable ? 1 : 0, verify);
    if (!enable) {
        g_installed = true;
        Say("%s: TilePlots=0 - nothing hooked / 未挂钩", kPlugin);
        return 1;
    }
    const HookImageId image = HookCurrentExeImage(g_api);
    const tt::ExeTargets* tg = image == kHookImageExeDx12 ? &tt::kTargetsDX12 : image == kHookImageExeDx11 ? &tt::kTargetsDX11 : nullptr;
    HookImageInfo info{};
    info.structSize = sizeof(HookImageInfo);
    if (!tg || !g_api->GetImageInfo(image, &info) || !info.base) {
        Say("%s: unknown game executable - nothing hooked / 未识别的游戏程序，未挂钩", kPlugin);
        return 0;
    }
    std::string failed;
    if (!VerifyCode(*tg, info.base, info.imageSize, &failed)) {
        Say("%s: 未生效，游戏版本不同或其他插件改了这些函数，游戏按原样运行 / NOT active, %s differs from the analysed build: %s", kPlugin,
            tg->exe, failed.c_str());
        return 0;
    }
    g_hexCorners = reinterpret_cast<FnHexCorners>(info.base + tg->r[tt::kR_HexCorners].rva);
    g_pointBounds = reinterpret_cast<FnPointBounds>(info.base + tg->r[tt::kR_PointBounds].rva);
    g_alloc = reinterpret_cast<FnAlloc>(info.base + tg->r[tt::kR_Alloc].rva);
    g_release = reinterpret_cast<FnRelease>(info.base + tg->r[tt::kR_Release].rva);
    g_verifyLeft = verify > 0 ? verify : 0;
    if (!g_api->InstallHook(reinterpret_cast<void*>(info.base + tg->r[tt::kR_TilePlots].rva), reinterpret_cast<void*>(&Detour_TilePlots),
                            reinterpret_cast<void**>(&g_origTilePlots)) || !g_origTilePlots) {
        Say("%s: 未生效，加载器拒绝挂钩 / NOT active, the loader refused to hook TilePlots", kPlugin);
        return 0;
    }
    g_installed = true;
    InterlockedExchange(&g_fast, 1);
    Say("%s: active on %s, %d functions verified / 已生效", kPlugin, tg->exe, static_cast<int>(tt::kRangeCount));
    return 1;
}

extern "C" __declspec(dllexport) void OnUnload() {}
