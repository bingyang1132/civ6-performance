// AutoCivPerf_Profiler - measuring-only GameCore plugin for Civ6DllLoader 1.5.5.
//
// Hooks the entry of ~90 GameCore functions (turn flow, per-player processing, AI subsystems and
// jobs, game-wide DoTurn, modifier/requirement evaluation, pathfinding, gameplay Lua event
// dispatch) with inclusive wall-time timers or call counters, and appends one block of rows per
// turn to %LOCALAPPDATA%\Firaxis Games\Sid Meier's Civilization VI\Logs\AutoCivPerf_Profile.csv.
// It never changes arguments, return values or game state. Every target is verified against the
// prologue bytes of the reference build before hooking; a mismatch or an address already hooked
// by another plugin only skips that target.
//
// Optional statistical sampler (ini Sample=1, see ProfSampler.h): samples the game thread and the
// job worker threads SampleHz times per second and appends per-turn rows to
// Logs\AutoCivPerf_Samples.csv (function of the interrupted pc, its caller, the innermost GameCore
// frame and job marker, attributed to the innermost hooked function and player).
#ifndef CIV6_PLUGIN_GAMECORE
#define CIV6_PLUGIN_GAMECORE
#endif
#include "HookAPI.h"

#include "ProfHooks.h"
#include "ProfSampler.h"
#include "ProfVerify.h"
#include "sample_markers_gen.h"
#include "targets_gen.h"

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace acp;

static const char* const kPlugin = "AutoCivPerf";
static HookAPI* g_api = nullptr;

// ---- target table (generated) ----
#define ACP_DEF_BYTES(i, label, group, rva, mode, flags, sig, bytes) static const unsigned char kPro##i[] = { ACP_UNPAREN bytes };
#define ACP_UNPAREN(...) __VA_ARGS__
ACP_TARGET_LIST(ACP_DEF_BYTES)
#define ACP_DEF_ENTRY(i, label, group, rva, mode, flags, sig, bytes) { i, label, group, rva, mode, flags, sig, kPro##i, sizeof(kPro##i) },
static const TargetDef kTargets[] = { ACP_TARGET_LIST(ACP_DEF_ENTRY) };
static_assert(sizeof(kTargets) / sizeof(kTargets[0]) == kAcpStaticTargetCount, "table size");
static_assert(kAcpStaticTargetCount <= kMaxStatic, "too many targets");

// ---- data access verified from code at load time (see ProfVerify.h) ----
static void** g_ppCurrentGame = nullptr;
static bool g_playerIdOk = false;

static Profiler g_prof;        // never destroyed (thread states are leaked on purpose)
static Profiler g_calibProf;
static Sampler g_sampler;      // tables are VirtualAlloc'ed only when Sample=1
static std::wstring g_logPath;

// ---- logging ----
static void LogV(const char* fmt, va_list ap) {
    char buf[1024];
    _vsnprintf_s(buf, _TRUNCATE, fmt, ap);
    if (g_api && g_api->Log) g_api->Log("%s", buf);
    if (!g_logPath.empty()) {
        HANDLE h = CreateFileW(g_logPath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD w = 0;
            WriteFile(h, buf, static_cast<DWORD>(strlen(buf)), &w, nullptr);
            WriteFile(h, "\r\n", 2, &w, nullptr);
            CloseHandle(h);
        }
    }
}
static void Log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    LogV(fmt, ap);
    va_end(ap);
}

// ---- SEH-protected reads (no C++ objects in these functions) ----
static int ReadTurn() {
    if (!g_ppCurrentGame) return -1;
    __try {
        const char* game = static_cast<const char*>(*g_ppCurrentGame);
        if (!game) return -1;
        return *reinterpret_cast<const int*>(game + kOffGameTurn);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
static int ReadPlayerId(void* player) {
    if (!g_playerIdOk || !player) return -1;
    __try {
        const int id = *reinterpret_cast<const int*>(static_cast<const char*>(player) + kOffPlayerId);
        return (id >= 0 && id < 64) ? id : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
static int CopyName(const void* src, char* dst, int cap) {
    __try {
        const char* s = static_cast<const char*>(src);
        int i = 0;
        for (; i < cap - 1 && s[i]; ++i) {
            const char c = s[i];
            dst[i] = (c >= 32 && c < 127 && c != ',' && c != '"') ? c : '_';
        }
        dst[i] = 0;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        strcpy_s(dst, cap, "<bad>");
        return 0;
    }
}
static bool BytesEqual(const void* p, const unsigned char* want, size_t n) {
    __try {
        return memcmp(p, want, n) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- HookEnv binding ----
static void* EnvResolveRaw(uintptr_t rva, size_t) { return g_api->ResolveByRvaEx(kHookImageGameCoreXP2, rva, kSectionImage); }
static void* EnvResolveMapped(uintptr_t rva, size_t) { return g_api->ResolveByRva(kHookImageGameCoreXP2, rva); }
static bool EnvInstall(void* target, void* detour, void** original) { return g_api->InstallHook(target, detour, original); }

// ---- configuration: <plugin dir>\AutoCivPerf_Profiler.ini (optional) ----
struct Config {
    bool enabled = true;
    bool workerHint = true;
    std::string groups = "turn,player,ai,aijob,game,effects,path,lua";
    std::string disableRva;
    bool sample = false;
    SmpConfig smp;
    std::string sampleThreads = "game,workers";
    std::string sampleMarkers;
};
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
static Config ReadConfig() {
    Config c;
    const std::wstring ini = PluginDir() + L"\\AutoCivPerf_Profiler.ini";
    c.enabled = GetPrivateProfileIntW(L"Profiler", L"Enabled", 1, ini.c_str()) != 0;
    c.workerHint = GetPrivateProfileIntW(L"Profiler", L"WorkerPlayerHint", 1, ini.c_str()) != 0;
    wchar_t buf[1024] = {};
    GetPrivateProfileStringW(L"Profiler", L"Groups", L"turn,player,ai,aijob,game,effects,path,lua", buf, 1024, ini.c_str());
    char nb[1024] = {};
    WideCharToMultiByte(CP_UTF8, 0, buf, -1, nb, sizeof nb, nullptr, nullptr);
    c.groups = nb;
    GetPrivateProfileStringW(L"Profiler", L"DisableRva", L"", buf, 1024, ini.c_str());
    WideCharToMultiByte(CP_UTF8, 0, buf, -1, nb, sizeof nb, nullptr, nullptr);
    c.disableRva = nb;
    c.sample = GetPrivateProfileIntW(L"Profiler", L"Sample", 0, ini.c_str()) != 0;
    c.smp.hz = static_cast<int>(GetPrivateProfileIntW(L"Profiler", L"SampleHz", 1000, ini.c_str()));
    c.smp.stackBytes = static_cast<int>(GetPrivateProfileIntW(L"Profiler", L"SampleStackBytes", 16384, ini.c_str()));
    c.smp.frames = static_cast<int>(GetPrivateProfileIntW(L"Profiler", L"SampleFrames", 16, ini.c_str()));
    c.smp.maxThreads = static_cast<int>(GetPrivateProfileIntW(L"Profiler", L"SampleMaxThreads", 64, ini.c_str()));
    GetPrivateProfileStringW(L"Profiler", L"SampleBudgetPct", L"1.0", buf, 1024, ini.c_str());
    c.smp.budgetPct = _wtof(buf);   // 0 = sample every thread on every tick
    if (c.smp.budgetPct < 0) c.smp.budgetPct = 0;
    GetPrivateProfileStringW(L"Profiler", L"SampleThreads", L"game,workers", buf, 1024, ini.c_str());
    WideCharToMultiByte(CP_UTF8, 0, buf, -1, nb, sizeof nb, nullptr, nullptr);
    c.sampleThreads = nb;
    GetPrivateProfileStringW(L"Profiler", L"SampleMarkers", L"", buf, 1024, ini.c_str());
    WideCharToMultiByte(CP_UTF8, 0, buf, -1, nb, sizeof nb, nullptr, nullptr);
    c.sampleMarkers = nb;
    return c;
}
static bool ListHas(const std::string& list, const char* item) {
    const std::string l = "," + list + ",";
    std::string s;
    for (char ch : l) if (ch != ' ' && ch != '\t') s += ch;
    return s.find("," + std::string(item) + ",") != std::string::npos;
}
static bool RvaDisabled(const std::string& list, uintptr_t rva) {
    size_t i = 0;
    while (i < list.size()) {
        size_t j = list.find(',', i);
        if (j == std::string::npos) j = list.size();
        const std::string tok = list.substr(i, j - i);
        if (!tok.empty() && strtoull(tok.c_str(), nullptr, 16) == rva) return true;
        i = j + 1;
    }
    return false;
}

static std::wstring LogsDir() {
    wchar_t base[MAX_PATH] = {};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH)) return std::wstring();
    std::wstring d = std::wstring(base) + L"\\Firaxis Games\\Sid Meier's Civilization VI\\Logs";
    CreateDirectoryW(d.c_str(), nullptr);   // normally exists
    return d;
}

static const TargetDef* FindTarget(uintptr_t rva) {
    for (const TargetDef& t : kTargets) if (t.rva == rva) return &t;
    return nullptr;
}

// ---- verify the two data reads against the code that uses them ----
static void VerifyDataAccess(uintptr_t imageBase) {
    const TargetDef* tEnd = FindTarget(kRvaEndTurn);
    const TargetDef* tUpd = FindTarget(kRvaPlayerUpdate);
    const unsigned char* endTurn = static_cast<const unsigned char*>(EnvResolveRaw(kRvaEndTurn, 0));
    const unsigned char* upd = static_cast<const unsigned char*>(EnvResolveRaw(kRvaPlayerUpdate, 0));
    // Only on the reference build: both functions must match their prologue at the raw RVA.
    if (tEnd && endTurn && BytesEqual(endTurn, tEnd->prologue, tEnd->prologueLen))
        g_ppCurrentGame = reinterpret_cast<void**>(VerifyTurnRead(endTurn, imageBase));
    g_playerIdOk = tUpd && upd && BytesEqual(upd, tUpd->prologue, tUpd->prologueLen) && VerifyPlayerIdRead(upd);
}

// ---- sampler ----
static void StartSampler(const Config& cfg, const HookImageInfo& info, const std::wstring& logs) {
    SmpConfig sc = cfg.smp;
    sc.game = ListHas(cfg.sampleThreads, "game") || ListHas(cfg.sampleThreads, "all");
    sc.workers = ListHas(cfg.sampleThreads, "workers") || ListHas(cfg.sampleThreads, "all");
    sc.other = ListHas(cfg.sampleThreads, "other") || ListHas(cfg.sampleThreads, "all");
    sc.all = ListHas(cfg.sampleThreads, "all");
    static uint8_t flags[kMaxFuncs];
    for (int i = 0; i < kAcpStaticTargetCount; ++i) {
        flags[i] = 0;
        if (kTargets[i].flags & kFlagPlayerArg0) flags[i] |= kSmpFlagPlayer;
        if (strcmp(kTargets[i].group, "aijob") == 0) flags[i] |= kSmpFlagJob;
    }
    const std::wstring csv = logs.empty() ? std::wstring() : logs + L"\\AutoCivPerf_Samples.csv";
    if (!g_sampler.Init(&g_prof, sc, info.base, info.imageSize, flags, &Log, csv)) {
        Log("[%s] sampler: initialisation failed (memory) - sampler off", kPlugin);
        return;
    }
    int added = 0, rejected = 0;
#define ACP_ADD_MARKER(rva, name) (g_sampler.AddMarker(rva) ? ++added : (Log("[%s] sampler: marker 0x%x %s is not a .pdata function start - dropped", kPlugin, rva, name), ++rejected));
    ACP_SAMPLE_MARKERS(ACP_ADD_MARKER)
#undef ACP_ADD_MARKER
    size_t i = 0;
    const std::string& m = cfg.sampleMarkers;
    while (i < m.size()) {
        size_t j = m.find(',', i);
        if (j == std::string::npos) j = m.size();
        const std::string tok = m.substr(i, j - i);
        if (tok.find_first_not_of(" \t") != std::string::npos) {
            const uint32_t rva = static_cast<uint32_t>(strtoull(tok.c_str(), nullptr, 16));
            if (g_sampler.AddMarker(rva)) ++added;
            else { ++rejected; Log("[%s] sampler: ini marker %s is not a .pdata function start - dropped", kPlugin, tok.c_str()); }
        }
        i = j + 1;
    }
    for (int k = 0; k < kAcpStaticTargetCount; ++k)   // hooked job Execute functions are markers too
        if (strcmp(kTargets[k].group, "aijob") == 0) g_sampler.AddMarker(static_cast<uint32_t>(kTargets[k].rva));
    // phases: recorded per sample when the function is anywhere on the game thread's hook stack
    static const char* const kPhases[] = { "Player::Processor::DoTurnActivate", "AI::GlobalAi::WaitForJobs",
                                           "AI::Control::Manager::DoTurnActivate", "Player::Processor::DoTurn",
                                           "Game::Processor::ActivatePlayersAtTurnStart", "Game::Processor::BeginTurn",
                                           "Game::Processor::EndTurn" };
    for (const char* ph : kPhases)
        for (int k = 0; k < kAcpStaticTargetCount; ++k)
            if (strcmp(kTargets[k].label, ph) == 0) g_sampler.SetPhase(static_cast<uint16_t>(k));
    g_prof.SetFlushListener(&Sampler::FlushThunk, &g_sampler);
    const bool started = g_sampler.Start();
    Log("[%s] sampler %s: %d Hz, threads %s, stack copy %d bytes, %d frames, max %d threads, %d job markers "
        "(+ the hooked targets), %d rejected; output AutoCivPerf_Samples.csv at each flush",
        kPlugin, started ? "started" : "FAILED to start", sc.hz, cfg.sampleThreads.c_str(), sc.stackBytes, sc.frames,
        sc.maxThreads, added, rejected);
}

extern "C" __declspec(dllexport) int OnLoad(HookContext* ctx) {
    if (!HookContext_IsCompatible(ctx)) return 0;
    g_api = HookAPI_Resolve(ctx);
    if (!HookAPI_RequireAll(g_api, &HookAPI::Log, &HookAPI::InstallHook, &HookAPI::ResolveByRva,
                            &HookAPI::ResolveByRvaEx, &HookAPI::IsImageLoaded, &HookAPI::GetImageInfo))
        return 0;
    if (!g_api->IsImageLoaded(kHookImageGameCoreXP2)) {
        g_api->Log("[%s] GameCore XP2 is not the loaded ruleset - profiler inactive", kPlugin);
        return 0;
    }
    const std::wstring logs = LogsDir();
    if (!logs.empty()) g_logPath = logs + L"\\AutoCivPerf_Profiler.log";

    SYSTEMTIME st;
    GetLocalTime(&st);
    static int s_loadCount = 0;
    char session[64];
    _snprintf_s(session, _TRUNCATE, "%04u%02u%02u-%02u%02u%02u-p%lu-%d", st.wYear, st.wMonth, st.wDay, st.wHour,
                st.wMinute, st.wSecond, GetCurrentProcessId(), ++s_loadCount);
    Log("[%s] ==== session %s ====", kPlugin, session);

    const Config cfg = ReadConfig();
    if (!cfg.enabled) {
        Log("[%s] disabled by AutoCivPerf_Profiler.ini (Enabled=0)", kPlugin);
        return 1;
    }

    HookImageInfo info{};
    info.structSize = sizeof(info);
    if (!g_api->GetImageInfo(kHookImageGameCoreXP2, &info) || !info.base) {
        Log("[%s] GetImageInfo failed - profiler inactive", kPlugin);
        return 0;
    }
    VerifyDataAccess(info.base);
    Log("[%s] image base %p; turn number %s; player id %s", kPlugin, reinterpret_cast<void*>(info.base),
        g_ppCurrentGame ? "verified ([ms_pkCurrentGame]+0xc0)" : "UNVERIFIED (turn=-1)",
        g_playerIdOk ? "verified ([player]+0xd8)" : "UNVERIFIED (player=-1)");

    // Calibrate before any hook is live.
    const Calibration cal = Calibrate(&g_calibProf, 200000);
    g_prof.SetCalibration(cal);
    Log("[%s] wrapper cost (this machine, now): timed %.1f ns/call, count %.1f ns/call, QPC %.1f ns", kPlugin,
        cal.timedNs, cal.countNs, cal.qpcNs);

    g_prof.SetWorkerPlayerHint(cfg.workerHint);
    if (!logs.empty()) g_prof.SetOutput(logs + L"\\AutoCivPerf_Profile.csv", session);

    g_hs.prof = &g_prof;
    g_hs.defs = kTargets;
    g_hs.defCount = kAcpStaticTargetCount;
    g_hs.readTurn = &ReadTurn;
    g_hs.readPlayerId = &ReadPlayerId;
    g_hs.copyName = &CopyName;
    g_hs.active.store(true);
    for (int i = 0; i < kAcpStaticTargetCount; ++i)
        g_hs.enabled[i] = ListHas(cfg.groups, kTargets[i].group) && !RvaDisabled(cfg.disableRva, kTargets[i].rva);

    HookEnv env{ &EnvResolveRaw, &EnvResolveMapped, &EnvInstall, &Log };
    const InstallResult r = InstallAll(env);
    for (int i = 0; i < kAcpStaticTargetCount; ++i)
        if (g_hs.installed[i])
            Log("[%s] hooked %-58s rva 0x%06llx %s", kPlugin, kTargets[i].label,
                static_cast<unsigned long long>(kTargets[i].rva), kTargets[i].mode == kModeCount ? "count" : "timed");
    Log("[%s] loaded: %d hooked, %d deferred (installed at the first Game::Processor::Update if no other plugin "
        "hooks them), %d prologue mismatch, %d install failed, %d disabled; flush %s; "
        "accounting: calls count every call, incl_ms counts only the outermost frame per function and thread",
        kPlugin, r.installed, r.deferred, r.mismatched, r.failed, r.disabled,
        r.flushPoint ? "after Game::Processor::Update that ended a turn"
                     : (r.turnEnd ? "after Game::Processor::EndTurn (fallback)" : "only at unload"));
    if (cfg.sample) StartSampler(cfg, info, logs);
    else Log("[%s] sampler off (Sample=0)", kPlugin);
    return 1;
}

extern "C" __declspec(dllexport) void OnUnload() {
    if (g_hs.prof && g_hs.active.load()) {
        g_hs.active.store(false);     // detours still running only forward from here on
        g_sampler.Stop();             // resumes everything, joins the sampler thread (no loader lock held here)
        g_prof.Flush(g_hs.lastTurn.load(), "unload");
        Log("[%s] unloaded after %d interval(s)", kPlugin, g_prof.Interval());
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(module);
    return TRUE;
}
