"""Build Civ6Performance/UI/FrontEnd/LoadSaveMenu_Shared.lua (the Load/Save screen part of the mod).

Reads the game's own Base/Assets/UI/FrontEnd/LoadSaveMenu_Shared.lua (read-only), applies anchored
patches and writes the replacement into the mod folder.  Every anchor must match exactly once, so a
game patch that changes the original makes this script fail instead of producing a stale file.

Usage: python build_loadscreen_mod.py [--game GAME_DIR] [--out OUT_FILE] [--check]
  --check   only verify that the mod file is up to date (exit 1 if not)
"""
import argparse, os, sys

GAME = os.environ.get("CIV6_GAME_DIR", r"C:\Program Files (x86)\Steam\steamapps\common\Sid Meier's Civilization VI")
SRC_REL = r"Base\Assets\UI\FrontEnd\LoadSaveMenu_Shared.lua"
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Civ6Performance",
                   "UI", "FrontEnd", "LoadSaveMenu_Shared.lua")

# ---------------------------------------------------------------------------------------------
# Lua block inserted after the original globals.  Plain Lua 5.1 (no type annotations needed).
# ---------------------------------------------------------------------------------------------
ACP_BLOCK = r'''
-- ===========================================================================
-- AutoCivPerf_LoadScreen v1 (AutoCiv MVP5/C). Everything below up to
-- "END AutoCivPerf" is new; the rest of this file is the game's original
-- LoadSaveMenu_Shared.lua with small call-site changes, each marked "AutoCivPerf".
--
-- Why: with ~160 mods every selected save ran Modding.GetModHandle +
-- Modding.GetModInfo once per mod (plus CheckRequirements and a Locale.Compare
-- sort) on every click.  Measured in Profile.csv: 1.3-1.5 s per click, 1.26 s
-- to open the in-game Save menu.  Here the mod names come from ONE
-- Modding.GetInstalledMods() call, CheckRequirements is
-- memoized per opening by the exact mod list, and the title sort is memoized.
-- (The GetInstalledMods() result is kept for the session; ACP_SESSION_MAP = false
-- rebuilds it on every opening.)
-- Output (list, sort, red mod names, disabled Load button) is unchanged.
-- ===========================================================================
local ACP_LOG             = true;   -- timing lines in Lua.log, prefix [AutoCivPerf_LoadScreen]
local ACP_VERIFY_TITLES   = true;   -- once per session: recheck fast-path names with the original calls, one mod per frame
local ACP_FAST_TITLES     = true;   -- false = original per-mod GetModHandle/GetModInfo (caching still applies)
local ACP_SESSION_MAP     = true;   -- keep the GetInstalledMods() name map for the whole session
local ACP_PREFIX          = "[AutoCivPerf_LoadScreen] ";

-- Clock: os.clock (MSVC: wall time since process start) if the UI VM has it.
local ACP_ClockFn, ACP_ClockName = nil, "none";
do
	local function try(name, fn)
		if ACP_ClockFn == nil and type(fn) == "function" then
			local ok, v = pcall(fn);
			if ok and type(v) == "number" then ACP_ClockFn = fn; ACP_ClockName = name; end
		end
	end
	if os ~= nil then try("os.clock", os.clock); end
	if Automation ~= nil then try("Automation.GetTime", Automation.GetTime); end
	if UI ~= nil then try("UI.GetElapsedTime", UI.GetElapsedTime); end
end

local function ACP_Now()
	if ACP_ClockFn ~= nil then
		local ok, v = pcall(ACP_ClockFn);
		if ok and type(v) == "number" then return v; end
	end
	return nil;
end

-- Milliseconds for os.clock; raw delta (unit of that clock) otherwise.
local function ACP_Ms(t0)
	local t1 = ACP_Now();
	if t0 == nil or t1 == nil then return "?"; end
	if ACP_ClockName == "os.clock" then
		return string.format("%.1fms", (t1 - t0) * 1000);
	end
	return string.format("%.4f(%s)", t1 - t0, ACP_ClockName);
end

local function ACP_Log(msg)
	if ACP_LOG then print(ACP_PREFIX .. msg); end
end

-- Calls we make into Modding.*, per user action.
local ACP_Calls = { GetModHandle = 0, GetModInfo = 0, GetInstalledMods = 0, CheckRequirements = 0 };
local function ACP_ResetCalls()
	for k, _ in pairs(ACP_Calls) do ACP_Calls[k] = 0; end
end
local function ACP_CallsStr()
	return string.format("calls GetModHandle=%d GetModInfo=%d GetInstalledMods=%d CheckRequirements=%d",
		ACP_Calls.GetModHandle, ACP_Calls.GetModInfo, ACP_Calls.GetInstalledMods, ACP_Calls.CheckRequirements);
end

-- Session flags shared by every load/save menu context of this UI state.
local ACP_Session = nil;
local function ACP_GetSession()
	if ACP_Session == nil then
		local ok = pcall(function()
			if ExposedMembers ~= nil then
				if ExposedMembers.AutoCivPerf_LoadScreen == nil then
					ExposedMembers.AutoCivPerf_LoadScreen = { verified = false, fastDisabled = false };
				end
				ACP_Session = ExposedMembers.AutoCivPerf_LoadScreen;
			end
		end);
		if not ok or ACP_Session == nil then
			ACP_Session = { verified = false, fastDisabled = false };
		end
	end
	return ACP_Session;
end

-- Per-opening state (reset in LoadSaveMenu_OnShow / LoadSaveMenu_OnHide).
local s_open        = false;
local s_installed   = nil;   -- [ModId] = { Name = ..., Handle = ... } from one GetInstalledMods() per session
local s_handles     = {};    -- [ModId] = handle or false (GetModHandle results)
local s_titles      = {};    -- [ModId] = display title of an installed mod
local s_missing     = {};    -- [ModId .. "\0" .. Title] = title of a mod that is not installed
local s_req         = {};    -- [gameType .. mod list] = { r = copy of CheckRequirements result }
local s_queryIssued = {};    -- [query id] = clock when UI.QuerySaveGameList was called
local s_prewarm     = nil;   -- background work after the list is shown
local s_openT0      = nil;   -- clock when the menu was shown
local s_sortMemo, s_sortMemoCount = {}, 0;   -- [joined titles] = sorted copy (pure, kept per context)

function ACP_ResetOpenState()
	s_installed = nil;
	s_handles = {};
	s_titles = {};
	s_missing = {};
	s_req = {};
	s_queryIssued = {};
	s_prewarm = nil;
end

local function ACP_GetModHandle(id)
	local h = s_handles[id];
	if h == nil then
		ACP_Calls.GetModHandle = ACP_Calls.GetModHandle + 1;
		h = Modding.GetModHandle(id);
		s_handles[id] = h or false;
		return h;
	end
	if h == false then return nil; end
	return h;
end

-- The original per-mod title code, unchanged.
local function ACP_TitleOriginal(v)
	local title;
	local mod_handle;
	if v.Id ~= nil then
		mod_handle = ACP_GetModHandle(v.Id);
	else
		ACP_Calls.GetModHandle = ACP_Calls.GetModHandle + 1;
		mod_handle = Modding.GetModHandle(v.Id);
	end
	if(mod_handle) then
		ACP_Calls.GetModInfo = ACP_Calls.GetModInfo + 1;
		local mod_info = Modding.GetModInfo(mod_handle);
		title = Locale.Lookup(mod_info.Name);
		return title, true;
	else
		title = Locale.LookupBundle(v.Title);
		if(title == nil or #title == 0) then
			title = Locale.Lookup(v.Title);
		end
		return title, false;
	end
end

local function ACP_InstalledMap()
	if s_installed == nil then
		local session = ACP_GetSession();
		if ACP_SESSION_MAP and session.installed ~= nil then
			s_installed = session.installed;
			return s_installed;
		end
		local t0 = ACP_Now();
		local map = {};
		local n = 0;
		ACP_Calls.GetInstalledMods = ACP_Calls.GetInstalledMods + 1;
		local mods = Modding.GetInstalledMods();
		if mods ~= nil then
			for _, m in ipairs(mods) do
				local id = m.Id;
				if id ~= nil and m.Name ~= nil then
					local old = map[id];
					-- GetModHandle(id) takes the lowest ModRowId; do the same if an id is listed twice.
					if old == nil or (type(m.Handle) == "number" and type(old.Handle) == "number" and m.Handle < old.Handle) then
						if old == nil then n = n + 1; end
						map[id] = { Name = m.Name, Handle = m.Handle };
					end
				end
			end
		end
		s_installed = map;
		session.installed = map;   -- kept for the session: mod names do not change while the game runs
		ACP_Log("installed map: " .. n .. " mods from one GetInstalledMods() in " .. ACP_Ms(t0));
	end
	return s_installed;
end

local ACP_TitleStats = { fast = 0, exact = 0, cached = 0, missing = 0 };
local ACP_T = { req = 0, titles = 0, sort = 0 };   -- seconds of the os.clock (or other) clock, per action
local function ACP_Add(field, t0)
	if t0 ~= nil then
		local t1 = ACP_Now();
		if t1 ~= nil then ACP_T[field] = ACP_T[field] + (t1 - t0); end
	end
end
local function ACP_Fmt(sec)
	if ACP_ClockFn == nil then return "?"; end
	if ACP_ClockName == "os.clock" then return string.format("%.1fms", sec * 1000); end
	return string.format("%.4f(%s)", sec, ACP_ClockName);
end

-- Same result as the original loop body for one entry of RequiredMods/EnabledMods.
function ACP_ModTitle(v)
	local id = v.Id;
	if id == nil then
		ACP_TitleStats.exact = ACP_TitleStats.exact + 1;
		return (ACP_TitleOriginal(v));
	end
	local t = s_titles[id];
	if t ~= nil then
		ACP_TitleStats.cached = ACP_TitleStats.cached + 1;
		return t;
	end
	local mkey = id .. "\0" .. tostring(v.Title);
	t = s_missing[mkey];
	if t ~= nil then
		ACP_TitleStats.cached = ACP_TitleStats.cached + 1;
		return t;
	end
	if ACP_FAST_TITLES and not ACP_GetSession().fastDisabled then
		local entry = ACP_InstalledMap()[id];
		if entry ~= nil then
			local tt = ACP_Now();
			t = Locale.Lookup(entry.Name);
			ACP_Add("titles", tt);
			s_titles[id] = t;
			ACP_TitleStats.fast = ACP_TitleStats.fast + 1;
			return t;
		end
	end
	local installed;
	local tt = ACP_Now();
	t, installed = ACP_TitleOriginal(v);
	ACP_Add("titles", tt);
	if installed then
		s_titles[id] = t;
		ACP_TitleStats.exact = ACP_TitleStats.exact + 1;
	else
		s_missing[mkey] = t;
		ACP_TitleStats.missing = ACP_TitleStats.missing + 1;
	end
	return t;
end

local function ACP_ShallowCopy(t)
	local c = {};
	for k, v in pairs(t) do c[k] = v; end
	return c;
end

-- Exact key of a mod list: every scalar field of every entry, in list order.
-- nil (no memo) if anything is not a plain table of scalars.
local function ACP_ModsKey(mods)
	if type(mods) ~= "table" then return nil; end
	local count = 0;
	for _ in pairs(mods) do count = count + 1; end
	if count ~= #mods then return nil; end
	local parts = {};
	for i, v in ipairs(mods) do
		if type(v) ~= "table" then return nil; end
		local keys = {};
		for k, _ in pairs(v) do
			if type(k) ~= "string" and type(k) ~= "number" then return nil; end
			keys[#keys + 1] = k;
		end
		table.sort(keys, function(a, b) return tostring(a) < tostring(b); end);
		local p = {};
		for _, k in ipairs(keys) do
			local val = v[k];
			local tv = type(val);
			if tv ~= "string" and tv ~= "number" and tv ~= "boolean" then return nil; end
			p[#p + 1] = tostring(k) .. "=" .. tv .. ":" .. tostring(val);
		end
		parts[#parts + 1] = table.concat(p, "\1");
	end
	return table.concat(parts, "\2");
end

local ACP_LastReqHit = false;

-- Modding.CheckRequirements, memoized for this menu opening by the exact mod list.
-- The caller may edit the returned table (challenge saves do), so it always gets a copy.
function ACP_CheckRequirements(mods, gameType)
	local key = ACP_ModsKey(mods);
	if key ~= nil then
		key = tostring(gameType) .. "\3" .. key;
		local hit = s_req[key];
		if hit ~= nil then
			ACP_LastReqHit = true;
			if hit.r == nil then return nil; end
			return ACP_ShallowCopy(hit.r);
		end
	end
	ACP_LastReqHit = false;
	ACP_Calls.CheckRequirements = ACP_Calls.CheckRequirements + 1;
	local tr = ACP_Now();
	local r = Modding.CheckRequirements(mods, gameType);
	ACP_Add("req", tr);
	if key ~= nil and (r == nil or type(r) == "table") then
		s_req[key] = { r = (r ~= nil) and ACP_ShallowCopy(r) or nil };
	end
	return r;
end

local function ACP_TitleLess(a, b) return Locale.Compare(a, b) == -1; end
local ACP_LastSortHit = false;

-- table.sort(mod_titles, Locale.Compare) memoized by the exact input sequence.
function ACP_SortTitles(mod_titles)
	local key = table.concat(mod_titles, "\n");
	local hit = s_sortMemo[key];
	if hit ~= nil then
		ACP_LastSortHit = true;
		local c = {};
		for i = 1, #hit do c[i] = hit[i]; end
		return c;
	end
	ACP_LastSortHit = false;
	local ts = ACP_Now();
	table.sort(mod_titles, ACP_TitleLess);
	ACP_Add("sort", ts);
	if s_sortMemoCount >= 64 then s_sortMemo = {}; s_sortMemoCount = 0; end
	local c = {};
	for i = 1, #mod_titles do c[i] = mod_titles[i]; end
	s_sortMemo[key] = c;
	s_sortMemoCount = s_sortMemoCount + 1;
	return mod_titles;
end

-- Loading a save that lists a mod which is no longer installed: the original
-- OnLoadConfirmModCompatibility calls Modding.IsModCompatible(nil) and dies
-- ("bad argument #1 to 'lIsModCompatible'", Lua.log), so the Load button does
-- nothing.  Such a mod could never be added to its warning list anyway
-- (enabledModsByHandle[nil] is never false), so nil is answered "compatible".
-- Only this context sees the wrapper; every other Modding function is the original.
if Modding ~= nil and not ACP_ModdingWrapped then
	local RealModding = Modding;
	local wrapped = {
		IsModCompatible = function(handle, ...)
			if handle == nil then return true; end
			return RealModding.IsModCompatible(handle, ...);
		end,
	};
	setmetatable(wrapped, { __index = RealModding });
	Modding = wrapped;
	ACP_ModdingWrapped = true;
end

-- Background work once the list is on screen: build the installed map (one
-- engine call), then (once per session) recheck each fast-path name against
-- the original GetModHandle/GetModInfo, one mod per frame.
local function ACP_PrewarmTick()
	local p = s_prewarm;
	if p == nil or not s_open or ContextPtr:IsHidden() then
		s_prewarm = nil;
		ContextPtr:ClearUpdate();
		return;
	end
	if p.stage == 1 then
		ACP_InstalledMap();
		p.stage = 2;
		local session = ACP_GetSession();
		if ACP_VERIFY_TITLES and ACP_FAST_TITLES and not session.verified and not session.fastDisabled then
			local seen, list = {}, {};
			for _, f in ipairs(g_FileList or {}) do
				local mods = (g_FileType == SaveFileTypes.GAME_CONFIGURATION) and f.EnabledMods or f.RequiredMods;
				for _, v in ipairs(mods or {}) do
					if v.Id ~= nil and not seen[v.Id] and s_installed[v.Id] ~= nil then
						seen[v.Id] = true;
						list[#list + 1] = v;
					end
				end
			end
			p.verify = list; p.i = 0; p.mismatch = 0; p.t0 = ACP_Now();
			ACP_Log("verify: " .. #list .. " distinct installed mods queued (one per frame)");
		end
		return;
	end
	if p.verify ~= nil and p.i < #p.verify then
		p.i = p.i + 1;
		local v = p.verify[p.i];
		local tv = ACP_Now();
		local exact = ACP_TitleOriginal(v);
		if tv ~= nil then local t1 = ACP_Now(); if t1 ~= nil then p.engine = (p.engine or 0) + (t1 - tv); end end
		local fast = Locale.Lookup(s_installed[v.Id].Name);
		if exact ~= fast then
			p.mismatch = p.mismatch + 1;
			s_titles[v.Id] = exact;
			if p.mismatch <= 5 then
				ACP_Log("verify MISMATCH " .. tostring(v.Id) .. " fast='" .. tostring(fast) .. "' original='" .. tostring(exact) .. "'");
			end
		end
		if p.i >= #p.verify then
			ACP_GetSession().verified = true;
			ACP_Log(string.format("verify done: %d mods, %d mismatches; original GetModHandle+GetModInfo+Lookup took %s in total (%s per mod), %s since start",
				#p.verify, p.mismatch, ACP_Fmt(p.engine or 0), ACP_Fmt((p.engine or 0) / #p.verify), ACP_Ms(p.t0)));
			if p.mismatch > 0 then
				ACP_GetSession().fastDisabled = true;
				s_titles = {};
				ACP_Log("fast titles disabled for this session (mismatch found); original lookups are used, still cached per opening");
			end
		else
			return;
		end
	end
	s_prewarm = nil;
	ContextPtr:ClearUpdate();
end

-- Called where RebuildFileList used to ClearUpdate. Returns true if it took over the update.
function ACP_StartPrewarm()
	if not s_open or g_FileType ~= SaveFileTypes.GAME_STATE or g_FileList == nil or #g_FileList == 0 then
		return false;
	end
	local session = ACP_GetSession();
	if not ACP_FAST_TITLES or session.fastDisabled then return false; end
	if s_prewarm == nil then
		local needVerify = ACP_VERIFY_TITLES and not session.verified;
		if s_installed ~= nil and not needVerify then return false; end
		s_prewarm = { stage = 1 };
	end
	ContextPtr:SetUpdate(ACP_PrewarmTick);
	return true;
end

function ACP_OnQueryIssued(id)
	if id ~= nil then s_queryIssued[id] = ACP_Now(); end
end

function ACP_LogQueryResults(fileList, id, t0)
	local n = (fileList ~= nil) and #fileList or 0;
	local issued = (id ~= nil) and s_queryIssued[id] or nil;
	ACP_Log(string.format("file list results: %d files, query id %s; wait since query %s; since menu shown %s; Lua handler %s",
		n, tostring(id), ACP_Ms(issued), ACP_Ms(s_openT0), ACP_Ms(t0)));
end

local function ACP_ResetTitleStats()
	ACP_TitleStats.fast = 0; ACP_TitleStats.exact = 0; ACP_TitleStats.cached = 0; ACP_TitleStats.missing = 0;
end

function ACP_BeginAction()
	ACP_ResetCalls();
	ACP_ResetTitleStats();
	ACP_LastReqHit = false;
	ACP_LastSortHit = false;
	ACP_T.req = 0; ACP_T.titles = 0; ACP_T.sort = 0;
	return ACP_Now();
end

function ACP_EndAction(what, t0)
	ACP_Log(string.format("%s: total %s (CheckRequirements %s %s, titles %s, sort %s %s); titles fast=%d cached=%d original=%d missing=%d; %s",
		what, ACP_Ms(t0), ACP_LastReqHit and "memo" or "engine", ACP_Fmt(ACP_T.req), ACP_Fmt(ACP_T.titles),
		ACP_LastSortHit and "memo" or "sorted", ACP_Fmt(ACP_T.sort),
		ACP_TitleStats.fast, ACP_TitleStats.cached, ACP_TitleStats.exact, ACP_TitleStats.missing, ACP_CallsStr()));
end

-- Timing only, around LoadGameMenu's OnLoadConfirmModCompatibility (defined after include).
local function ACP_WrapLoadConfirm()
	if type(OnLoadConfirmModCompatibility) == "function" and not ACP_LoadConfirmWrapped then
		local orig = OnLoadConfirmModCompatibility;
		OnLoadConfirmModCompatibility = function(...)
			local t0 = ACP_Now();
			local r = orig(...);
			ACP_Log("load button compatibility check: " .. ACP_Ms(t0));
			return r;
		end
		ACP_LoadConfirmWrapped = true;
	end
end

function ACP_OnShow()
	ACP_ResetOpenState();
	s_open = true;
	ACP_WrapLoadConfirm();
	s_openT0 = ACP_Now();
end

function ACP_OnHide()
	s_open = false;
	s_prewarm = nil;
end

ACP_Log("loaded (clock " .. ACP_ClockName .. ")");
-- ===========================================================================
-- END AutoCivPerf
-- ===========================================================================
'''

PATCHES = [
    # (anchor, replacement, description)
    ("g_DontUpdateFileName = false;\r\n----------------------------------------------------------------        \r\n-- File Name Handling",
     "g_DontUpdateFileName = false;\r\n" + ACP_BLOCK.replace("\n", "\r\n") +
     "----------------------------------------------------------------        \r\n-- File Name Handling",
     "insert AutoCivPerf block after the globals"),
    ("function SetSelected( index )\r\n",
     "local function ACP_SetSelectedImpl( index )\t-- AutoCivPerf: original SetSelected, wrapped below\r\n",
     "rename original SetSelected"),
    ("\t\t\tlocal mod_errors = Modding.CheckRequirements(mods, g_GameType);",
     "\t\t\tlocal mod_errors = ACP_CheckRequirements(mods, g_GameType);\t-- AutoCivPerf: memoized per opening",
     "memoize CheckRequirements"),
    ("-- ===========================================================================\r\n--\tCreate the default filename.",
     "-- AutoCivPerf: timing wrapper; same behavior as the original SetSelected.\r\n"
     "function SetSelected( index )\r\n"
     "\tif index == -1 or index == nil or g_iSelectedFileEntry == index then\r\n"
     "\t\treturn ACP_SetSelectedImpl( index );\r\n"
     "\tend\r\n"
     "\tlocal t0 = ACP_BeginAction();\r\n"
     "\tACP_SetSelectedImpl( index );\r\n"
     "\tACP_EndAction(\"select save \" .. tostring(index), t0);\r\n"
     "end\r\n\r\n"
     "-- ===========================================================================\r\n--\tCreate the default filename.",
     "add SetSelected timing wrapper"),
    ("\tfor i,v in ipairs(mods) do\r\n\t\tlocal title;\r\n\t\t\t\r\n\t\tlocal mod_handle = Modding.GetModHandle(v.Id);\r\n"
     "\t\tif(mod_handle) then\r\n\t\t\tlocal mod_info = Modding.GetModInfo(mod_handle);\r\n"
     "\t\t\ttitle = Locale.Lookup(mod_info.Name);\r\n\t\telse\r\n\t\t\ttitle = Locale.LookupBundle(v.Title);\r\n"
     "\t\t\tif(title == nil or #title == 0) then\r\n\t\t\t\ttitle = Locale.Lookup(v.Title);\r\n\t\t\tend\r\n\t\tend\r\n",
     "\tfor i,v in ipairs(mods) do\r\n\t\tlocal title = ACP_ModTitle(v);\t-- AutoCivPerf: same title, without per-mod engine calls\r\n",
     "mod title loop"),
    ("\ttable.sort(mod_titles, function(a,b) return Locale.Compare(a,b) == -1 end);",
     "\tmod_titles = ACP_SortTitles(mod_titles);\t-- AutoCivPerf: same order, memoized",
     "memoize title sort"),
    ("\tfunction post_process()\r\n\t\tContextPtr:ClearUpdate();\r\n\tend",
     "\tfunction post_process()\r\n\t\tif not ACP_StartPrewarm() then\t-- AutoCivPerf: background name lookup after the list is shown\r\n"
     "\t\t\tContextPtr:ClearUpdate();\r\n\t\tend\r\n\tend",
     "chain background prewarm"),
    ("\tg_LastFileQueryRequestID = UI.QuerySaveGameList( saveLocation, g_GameType, saveLocationOptions, g_FileType, g_CurrentDirectoryPath );\r\n",
     "\tg_LastFileQueryRequestID = UI.QuerySaveGameList( saveLocation, g_GameType, saveLocationOptions, g_FileType, g_CurrentDirectoryPath );\r\n"
     "\tACP_OnQueryIssued(g_LastFileQueryRequestID);\t-- AutoCivPerf: timing\r\n",
     "record query time"),
    ("function OnFileListQueryResults( fileList : table, id : number )\r\n\tg_FileList = fileList;\r\n\tRebuildFileList();\r\n"
     "\tLuaEvents.FileListQueryComplete( id );\r\nend",
     "function OnFileListQueryResults( fileList : table, id : number )\r\n\tlocal acp_t0 = ACP_Now();\t-- AutoCivPerf: timing\r\n"
     "\tg_FileList = fileList;\r\n\tRebuildFileList();\r\n\tLuaEvents.FileListQueryComplete( id );\r\n"
     "\tACP_LogQueryResults(fileList, id, acp_t0);\t-- AutoCivPerf: timing\r\nend",
     "time query results"),
    ("function LoadSaveMenu_OnShow()\r\n",
     "function LoadSaveMenu_OnShow()\r\n\tACP_OnShow();\t-- AutoCivPerf: per-opening caches\r\n",
     "reset caches on show"),
    ("function LoadSaveMenu_OnHide()\r\n",
     "function LoadSaveMenu_OnHide()\r\n\tACP_OnHide();\t-- AutoCivPerf\r\n",
     "stop background work on hide"),
]

# PopulateInspectorData timing (start + end), anchored separately because the end anchor is generic.
PID_START = ("function PopulateInspectorData(fileInfo, fileName, mod_errors)\r\n",
             "function PopulateInspectorData(fileInfo, fileName, mod_errors)\r\n\tlocal acp_t0 = ACP_Now();\t-- AutoCivPerf: timing\r\n")
PID_END = ("\tControls.GameInfoStack:CalculateSize();\r\n\tResizeGameInfoScrollPanel();\r\n\tControls.GameInfoScrollPanel:CalculateSize();\r\nend",
           "\tControls.GameInfoStack:CalculateSize();\r\n\tResizeGameInfoScrollPanel();\r\n\tControls.GameInfoScrollPanel:CalculateSize();\r\n"
           "\tACP_Log(\"inspector filled: \" .. tostring(#mods) .. \" mods in \" .. ACP_Ms(acp_t0));\t-- AutoCivPerf: timing\r\nend")


def build(src):
    out = src
    for anchor, repl, desc in PATCHES + [PID_START + ("PopulateInspectorData start",), PID_END + ("PopulateInspectorData end",)]:
        n = out.count(anchor)
        if n != 1:
            raise SystemExit("anchor for '%s' found %d times (expected 1); original file changed?" % (desc, n))
        out = out.replace(anchor, repl)
    header = ("-- AutoCivPerf_LoadScreen: generated by devtools\\build_loadscreen_mod.py from the game's\r\n"
              "-- Base\\Assets\\UI\\FrontEnd\\LoadSaveMenu_Shared.lua (game 1.0.12.74). Do not edit by hand.\r\n")
    return header + out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--game", default=GAME)
    ap.add_argument("--out", default=OUT)
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    with open(os.path.join(a.game, SRC_REL), "rb") as f:
        src = f.read().decode("utf-8")
    out = build(src)
    if a.check:
        cur = open(a.out, "rb").read().decode("utf-8") if os.path.exists(a.out) else None
        print("up to date" if cur == out else "OUT OF DATE")
        sys.exit(0 if cur == out else 1)
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    with open(a.out, "wb") as f:
        f.write(out.encode("utf-8"))
    print("wrote", os.path.abspath(a.out), len(out), "chars")


if __name__ == "__main__":
    main()
