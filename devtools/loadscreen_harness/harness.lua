-- Offline harness for the Load/Save game menus (AutoCiv MVP5/C).
-- Runs the game's LoadGameMenu.lua / SaveGameMenu.lua (vanilla or the SyncPresetMods copy) on top of
-- either the original LoadSaveMenu_Shared.lua or the AutoCivPerf replacement, with stubbed engine
-- APIs and synthetic data (50 saves x ~160 mods). Records every UI-visible call and every Modding.*
-- call so the driver (run_harness.py) can compare original vs replacement.
--
-- Globals expected from the driver before this file runs:
--   H_INCLUDER (path), H_SHARED (path), H_MODE ("load" | "save"), __read(path) -> source

----------------------------------------------------------------------------------------------------
-- recorder
----------------------------------------------------------------------------------------------------
H = { rec = {}, prints = {}, calls = {}, errors = {}, steps = {}, netload = {} }
local function rec(s) H.rec[#H.rec + 1] = s end
local function count(name) H.calls[name] = (H.calls[name] or 0) + 1 end
print = function(...)
	local t = {}
	for i = 1, select("#", ...) do t[#t + 1] = tostring((select(i, ...))) end
	H.prints[#H.prints + 1] = table.concat(t, "\t")
end

local function ser(v, depth)
	depth = depth or 0
	local tv = type(v)
	if tv == "string" then return string.format("%q", v)
	elseif tv == "number" or tv == "boolean" or tv == "nil" then return tostring(v)
	elseif tv == "table" and depth < 1 and v._name then return "<" .. v._name .. ">"
	elseif tv == "table" then return "<table>"
	else return "<" .. tv .. ">" end
end
local function serargs(...)
	local n = select("#", ...)
	local t = {}
	for i = 1, n do t[i] = ser((select(i, ...))) end
	return table.concat(t, ",")
end

----------------------------------------------------------------------------------------------------
-- controls / instances
----------------------------------------------------------------------------------------------------
local RECORDED = { SetText = 1, LocalizeAndSetText = 1, SetDisabled = 1, SetHide = 1, SetShow = 1,
	SetToolTipString = 1, LocalizeAndSetToolTip = 1, SetIcon = 1, SetColor = 1, SetColorByName = 1,
	SetSelected = 1, SetVoid1 = 1, SetSizeY = 1, SetScrollValue = 1 }

local MakeControl
MakeControl = function(name)
	local c = { _name = name, _hidden = false, _disabled = false, _text = nil, _cb = {} }
	c._button = nil
	setmetatable(c, { __index = function(t, k)
		local f = function(self, ...)
			local a1, a2 = ...
			if RECORDED[k] then rec(name .. ":" .. k .. "(" .. serargs(...) .. ")") end
			if k == "SetHide" then self._hidden = a1 and true or false
			elseif k == "SetShow" then self._hidden = not a1
			elseif k == "SetDisabled" then self._disabled = a1 and true or false
			elseif k == "SetText" then self._text = a1
			elseif k == "LocalizeAndSetText" then self._text = a1
			elseif k == "IsHidden" then return self._hidden
			elseif k == "IsVisible" then return not self._hidden
			elseif k == "IsDisabled" then return self._disabled
			elseif k == "IsSelected" then return false
			elseif k == "GetText" then return rawget(self, "_text") or ""
			elseif k == "GetScreenSizeVal" then return 1920, 1080
			elseif string.find(k, "^Get.*Size") or string.find(k, "^GetOffset") then return 100
			elseif k == "GetButton" then
				if rawget(self, "_button") == nil then rawset(self, "_button", MakeControl(name .. ".Button")) end
				return rawget(self, "_button")
			elseif k == "BuildEntry" then a2.Button = MakeControl(name .. ".Entry.Button"); return
			elseif k == "RegisterCallback" then self._cb[a1] = a2; return
			elseif k == "SetIcon" then return true
			elseif k == "IsOpen" then return false
			elseif k == "GetPopupParameters" then return nil
			end
			return nil
		end
		rawset(t, k, f)
		return f
	end })
	return c
end

Controls = setmetatable({}, { __index = function(t, k) local c = MakeControl(k); rawset(t, k, c); return c end })

local function MakeInstance(prefix)
	return setmetatable({ _name = prefix }, { __index = function(t, k)
		local c = MakeControl(prefix .. "." .. k); rawset(t, k, c); return c end })
end

InstanceManager = {}
function InstanceManager:new(instName, rootName, parent)
	local im = { name = instName, used = 0, pool = {} }
	function im:GetInstance(p)
		self.used = self.used + 1
		local inst = self.pool[self.used]
		if not inst then inst = MakeInstance(instName .. "#" .. self.used); self.pool[self.used] = inst end
		rec(instName .. ":GetInstance#" .. self.used)
		return inst
	end
	function im:ResetInstances() self.used = 0; rec(instName .. ":Reset") end
	function im:DestroyInstances() self.used = 0; self.pool = {}; rec(instName .. ":Destroy") end
	return im
end

function TruncateString(control, width, text) control:SetText(text) end
function AutoSizeGridButton() end

local CTX = { update = nil, hidden = true, show = nil, hide = nil, refresh = nil, setUpdates = 0, clears = 0 }
ContextPtr = MakeControl("ContextPtr")
function ContextPtr:SetUpdate(f) CTX.update = f; CTX.setUpdates = CTX.setUpdates + 1 end
function ContextPtr:ClearUpdate() CTX.update = nil; CTX.clears = CTX.clears + 1 end
function ContextPtr:IsHidden() return CTX.hidden end
function ContextPtr:IsVisible() return not CTX.hidden end
function ContextPtr:SetShowHandler(f) CTX.show = f end
function ContextPtr:SetHideHandler(f) CTX.hide = f end
function ContextPtr:SetRefreshHandler(f) CTX.refresh = f end
function ContextPtr:RequestRefresh() if CTX.refresh then CTX.refresh() end end
function ContextPtr:GetPopupParameters() return nil end

UIManager = MakeControl("UIManager")
UITutorialManager = MakeControl("UITutorialManager")

PopupDialog = {}
function PopupDialog:new(name)
	local p = { buttons = {}, open = false, _name = "Popup" }
	function p:AddText(s) rec("Popup:AddText(" .. ser(s) .. ")") end
	function p:AddTitle(s) rec("Popup:AddTitle(" .. ser(s) .. ")") end
	function p:AddButton(s, fn) rec("Popup:AddButton(" .. ser(s) .. ")"); self.buttons[#self.buttons + 1] = { s, fn } end
	function p:AddCheckBox(s) rec("Popup:AddCheckBox(" .. ser(s) .. ")") end
	function p:Open() self.open = true; rec("Popup:Open") end
	function p:Close() self.open = false; self.buttons = {}; rec("Popup:Close") end
	function p:IsOpen() return self.open end
	H.popup = p
	return p
end

----------------------------------------------------------------------------------------------------
-- events
----------------------------------------------------------------------------------------------------
local function MakeBus(busname)
	return setmetatable({}, { __index = function(t, k)
		local ev = { handlers = {} }
		ev.Add = function(f) table.insert(ev.handlers, f) end
		ev.Remove = function(f)
			for i = #ev.handlers, 1, -1 do if ev.handlers[i] == f then table.remove(ev.handlers, i) end end
		end
		setmetatable(ev, { __call = function(self, ...)
			local hs = {}
			for i, h in ipairs(self.handlers) do hs[i] = h end
			for _, h in ipairs(hs) do h(...) end
		end })
		rawset(t, k, ev)
		return ev
	end })
end
LuaEvents = MakeBus("LuaEvents")
Events = MakeBus("Events")
ExposedMembers = {}

----------------------------------------------------------------------------------------------------
-- enums
----------------------------------------------------------------------------------------------------
Mouse = { eLClick = 1, eMouseEnter = 2, eLDblClick = 3, eRClick = 4 }
Keys = { VK_ESCAPE = 27, VK_RETURN = 13 }
KeyEvents = { KeyUp = 1, KeyDown = 2 }
PopupPriority = { Current = 1 }
SaveTypes = { SINGLE_PLAYER = 0, NETWORK_MULTIPLAYER = 1, WORLDBUILDER_MAP = 4, TILED_MAP = 5 }
SaveFileTypes = { GAME_STATE = 0, GAME_CONFIGURATION = 1 }
SaveLocations = { LOCAL_STORAGE = 0, FIRAXIS_CLOUD = 1 }
SaveLocationOptions = { NO_OPTIONS = 0, NORMAL = 1, AUTOSAVE = 2, QUICKSAVE = 4, DIRECTORIES = 8, LOAD_METADATA = 16, MOST_RECENT_ONLY = 32 }
ServerType = { SERVER_TYPE_NONE = 0 }
GameStateTypes = { GAMESTATE_PREGAME = 0, GAMESTATE_NORMAL = 1 }
SystemUpdateUI = { ScreenResize = 1 }
WorldRenderView = { VIEW_2D = 1 }
PlayerTypes = { NONE = -1, OBSERVER = -2 }

----------------------------------------------------------------------------------------------------
-- engine stubs
----------------------------------------------------------------------------------------------------
Locale = {}
function Locale.Lookup(s, ...)
	count("Locale.Lookup")
	if type(s) ~= "string" then return s end
	local name = string.match(s, "^LOC_MOD_(%d+)_NAME$")
	if name then return "模组 " .. name .. " Name" end
	if string.find(s, "^LOC_") then return "T(" .. s .. ")" end
	return s
end
function Locale.LookupBundle(s)
	count("Locale.LookupBundle")
	if type(s) ~= "string" or string.sub(s, 1, 1) ~= "{" then return nil end
	return string.match(s, '"text":"([^"]*)"')
end
function Locale.Compare(a, b)
	count("Locale.Compare")
	-- case-insensitive first, then raw, like a collator would roughly do
	local la, lb = string.lower(a), string.lower(b)
	if la < lb then return -1 elseif la > lb then return 1 end
	if a < b then return -1 elseif a > b then return 1 end
	return 0
end
function Locale.ToUpper(s) return string.upper(tostring(s)) end
function Locale.Length(s) return #tostring(s) end

DB = { MakeHash = function(s) return #tostring(s) end }
Options = {
	GetUserOption = function(a, b) return H_SORT or 1 end,
	GetAppOption = function() return 1 end,
	SetAppOption = function() end, SetUserOption = function() end, SaveOptions = function() end,
}
Input = { GetActionId = function() return 1 end }
Path = { GetFileNameWithoutExtension = function(n) return (string.gsub(tostring(n), "%.[^%.]*$", "")) end }
Challenges = { IsNullChallengeUuid = function(u) return u == nil or u == "" end }
GameConfiguration = {
	IsWorldBuilderEditor = function() return false end,
	GetGameState = function() return H_INGAME and GameStateTypes.GAMESTATE_NORMAL or GameStateTypes.GAMESTATE_PREGAME end,
	IsAnyMultiplayer = function() return false end,
	SetToPreGame = function() end,
}
MapConfiguration = { GetScript = function() return "Continents.lua" end }
GameCapabilities = { HasCapability = function() return false end }
Game = { GetCurrentGameTurn = function() return 54 end, GetLocalPlayer = function() return 0 end }

local QUERY_ID = 0
UI = {}
function UI.QuerySaveGameList(loc, gtype, opts, ftype, dir)
	count("UI.QuerySaveGameList")
	QUERY_ID = QUERY_ID + 1
	H.lastQuery = { id = QUERY_ID, opts = opts }
	rec("UI.QuerySaveGameList(" .. serargs(loc, gtype, opts, ftype, dir) .. ")")
	return QUERY_ID
end
function UI.CloseFileListQuery() end
function UI.CloseAllFileListQueries() end
function UI.IsFileListQueryComplete() return true end
function UI.GetSaveGameModificationTimeRaw(v) count("UI.GetSaveGameModificationTimeRaw"); return v._mtime end
function UI.ApplyFileQueryPreviewImage(id, fid, c) rec("UI.ApplyFileQueryPreviewImage(" .. ser(fid) .. ")"); return true end
function UI.ApplyFileQueryLeaderImage() return false end
function UI.ApplyFileQueryCivImage() return false end
function UI.AreCloudSavesEnabled() return false, nil end
function UI.Is2KCloudAvailable() return false end
function UI.GetDefaultCloudSaveLocation() return 1 end
function UI.IsAtMaxSaveCount() return false end
function UI.DeleteSavedGame(f) rec("UI.DeleteSavedGame(" .. ser(f.Name) .. ")") end
function UI.PlaySound() end
function UI.DataError(s) rec("UI.DataError") end
function UI.SetWorldRenderView() end
function UI.GetLastSaveName() return "last" end
function UI.MakeSaveGameMetaData() count("UI.MakeSaveGameMetaData"); return { H_CURRENT_META } end
function UI.TruncatePathLevels() return "" end
function UI.GetPathLevels() return {} end
function UI.GetSaveLocationPath() return "" end
function UI.GetVolumes() return {} end
function UI.IsInGame() return H_INGAME and true or false end

Network = {
	GetGameConfigurationSaveType = function() return SaveTypes.SINGLE_PLAYER end,
	LoadGame = function(f, st) rec("Network.LoadGame(" .. ser(f and f.Name) .. ")"); H.netload[#H.netload + 1] = f and f.Name end,
	LeaveGame = function() rec("Network.LeaveGame") end,
	SaveGame = function(f) rec("Network.SaveGame(" .. ser(f and f.Name) .. ")") end,
	HostGame = function() end,
}
Calendar = { MakeYearStr = function(t) return "Y" .. t end }
Players = setmetatable({}, { __index = function(t, k) return { GetID = function() return k end } end })
PlayerConfigurations = setmetatable({}, { __index = function(t, k) return { GetLeaderName = function() return "LOC_LEADER_TRAJAN_NAME" end } end })

----------------------------------------------------------------------------------------------------
-- synthetic mod database (deterministic)
----------------------------------------------------------------------------------------------------
local function gid(k) return string.format("%08x-0000-4000-8000-%012d", k * 2654435761 % 4294967296, k) end

local MODS = { byId = {}, byHandle = {}, installedList = {} }
H_MODDB = MODS
do
	-- 209 installed rows; ids 1..204, 5 of them installed twice (same id, two rows)
	local handle = 0
	for k = 1, 204 do
		handle = handle + 1
		local name
		if k % 3 == 0 then name = "LOC_MOD_" .. k .. "_NAME"
		elseif k % 3 == 1 then name = "Mod " .. string.char(65 + (k * 7) % 26) .. " #" .. k
		else name = "[COLOR_Grey]Author[ENDCOLOR] mod " .. k end
		local row = { Id = gid(k), Handle = handle, Name = name, Enabled = (k % 7 ~= 0) }
		MODS.byHandle[handle] = row
		MODS.byId[row.Id] = MODS.byId[row.Id] or {}
		table.insert(MODS.byId[row.Id], row)
	end
	for _, k in ipairs({ 11, 33, 55, 77, 99 }) do
		handle = handle + 1
		local first = MODS.byId[gid(k)][1]
		local row = { Id = first.Id, Handle = handle, Name = (H_DUP_DIFFERENT_NAME and (first.Name .. " (copy)") or first.Name), Enabled = first.Enabled }
		MODS.byHandle[handle] = row
		table.insert(MODS.byId[row.Id], row)
	end
end

Modding = {}
function Modding.GetModHandle(id)
	count("Modding.GetModHandle")
	if id == nil then error("bad argument #1 to 'lGetModHandle' (string expected, got nil)") end
	local rows = MODS.byId[id]
	if rows == nil then return nil end
	local best = nil
	for _, r in ipairs(rows) do if best == nil or r.Handle < best.Handle then best = r end end
	return best.Handle
end
function Modding.GetModInfo(h)
	count("Modding.GetModInfo")
	local r = MODS.byHandle[h]
	if r == nil then return nil end
	return { Name = r.Name, Id = r.Id, Handle = r.Handle, Enabled = r.Enabled }
end
function Modding.GetInstalledMods()
	count("Modding.GetInstalledMods")
	-- one entry per id; for duplicated ids return the HIGHER row (worst case for the replacement)
	local out = {}
	local seen = {}
	for h = #MODS.byHandle, 1, -1 do
		local r = MODS.byHandle[h]
		if not seen[r.Id] or H_INSTALLED_BOTH_ROWS then
			seen[r.Id] = true
			out[#out + 1] = { Id = r.Id, Handle = r.Handle, Name = r.Name, Enabled = r.Enabled, Teaser = "" }
		end
	end
	return out
end
function Modding.IsModCompatible(h)
	count("Modding.IsModCompatible")
	if h == nil then error("bad argument #1 to 'lIsModCompatible' (integer expected, got nil)") end
	return h % 11 ~= 0
end
function Modding.ShouldShowCompatibilityWarnings() return true end
function Modding.SetIgnoreCompatibilityWarnings() end
function Modding.GetGameModesFromConfigurationString() return {} end
function Modding.CanEnableMod() return true end
function Modding.CanDisableMod() return true end

-- Requirement check: mods with id flagged H_REQ_MISSING are "missing"; challenge-only ones "NotAllowed".
function Modding.CheckRequirements(mods, gtype)
	count("Modding.CheckRequirements")
	if mods == nil or #mods == 0 then return nil end
	local errors = { Success = true }
	for _, v in ipairs(mods) do
		if v._reqMissing then errors[v.Id] = "MissingMod"; errors.Success = false end
		if v._notAllowed then errors[v.Id] = "NotAllowed"; errors.Success = false end
	end
	if errors.Success == false then errors[#errors + 1] = "ModError" end
	return errors
end

----------------------------------------------------------------------------------------------------
-- synthetic saves
----------------------------------------------------------------------------------------------------
local function bundle(text) return '{"LOC_X_NAME":[{"locale":"en_US","text":"' .. text .. '"}]}' end

local function modEntry(k, opts)
	local e = { Id = gid(k), Title = bundle("Saved title " .. k), SubscriptionId = tostring(1000 + k), Version = "1" }
	if opts then for a, b in pairs(opts) do e[a] = b end end
	return e
end

local BASE = {}
for k = 1, 157 do BASE[#BASE + 1] = k end

local function makeList(kind)
	local list = {}
	if kind == "vanilla" or kind == "missing_small" then
		for k = 1, 24 do list[#list + 1] = modEntry(k) end
		if kind == "missing_small" then
			table.insert(list, 5, modEntry(9001, { Title = bundle("Fix Great Works Turn lag") }))
			table.insert(list, 17, modEntry(9002, { Title = bundle("Policy Obsolescence Tweaks") }))
		end
		return list
	end
	for _, k in ipairs(BASE) do list[#list + 1] = modEntry(k) end
	if kind == "missing" then
		table.insert(list, 5, modEntry(9001, { Title = bundle("Fix Great Works Turn lag") }))
		table.insert(list, 25, modEntry(9002, { Title = bundle("Policy Obsolescence Tweaks") }))
	elseif kind == "reqmissing" then
		table.insert(list, 10, modEntry(9003, { Title = bundle("Required but gone"), _reqMissing = true }))
	elseif kind == "challenge" then
		list[40] = modEntry(BASE[40], { _notAllowed = true })
	end
	return list
end

function H_MakeFiles(n, auto)
	local files = {}
	for i = 1, n do
		local kind = "base"
		if i >= 3 and i <= 12 then kind = "missing" end
		if i == 13 or i == 14 then kind = "missing_small" end
		if i >= 15 and i <= 20 then kind = "vanilla" end
		if i == 21 then kind = "reqmissing" end
		if i == 22 or i == 23 then kind = "challenge" end
		local f = {
			Name = (auto and "AutoSave_" or "Save ") .. string.format("%04d", i) .. ".Civ6Save",
			Id = i, Location = SaveLocations.LOCAL_STORAGE, Type = SaveTypes.SINGLE_PLAYER,
			DisplayName = (i % 4 == 0) and nil or ((auto and "AutoSave_" or "图拉真 ") .. i),
			_mtime = (i == 30) and 5000 or (10000 - i * 7),   -- save 30 ties with nobody; 31/32 tie below
			RequiredMods = makeList(kind), EnabledMods = makeList(kind),
			HostCivilization = "CIVILIZATION_ROME", HostLeader = "LEADER_TRAJAN",
			HostCivilizationName = bundle("Rome"), HostLeaderName = "LOC_LEADER_TRAJAN_NAME",
			HostDifficulty = "DIFFICULTY_DEITY", HostDifficultyName = "LOC_DIFFICULTY_DEITY_NAME",
			GameSpeed = "GAMESPEED_STANDARD", GameSpeedName = "LOC_GAMESPEED_STANDARD_NAME",
			CurrentTurn = i, DisplaySaveTime = "2026-12-" .. i, HostEraName = "LOC_ERA_MEDIEVAL_NAME",
			MapScriptName = "LOC_MAP_RIVERS", MapSizeName = "LOC_MAPSIZE_HUGE_NAME", SavedByVersion = "1.0.12.74",
			HostBackgroundColorValue = 1, HostForegroundColorValue = 2,
		}
		if i == 31 or i == 32 then f._mtime = 7777 end
		if i == 1 then f.IsQuicksave = true end
		if i == 22 then f.GameChallengeUuid = "challenge-uuid" end
		files[#files + 1] = f
	end
	return files
end

H_CURRENT_META = { DisplayName = nil, RequiredMods = makeList("missing"), EnabledMods = makeList("missing"),
	HostLeader = "LEADER_TRAJAN", HostCivilization = "CIVILIZATION_ROME", CurrentTurn = 54 }

----------------------------------------------------------------------------------------------------
-- include
----------------------------------------------------------------------------------------------------
local STUB_INCLUDES = { InstanceManager = 1, SupportFunctions = 1, Civ6Common = 1, PopupDialog = 1,
	LocalPlayerActionSupport = 1, Colors = 1 }
function include(name)
	if STUB_INCLUDES[name] then return true end
	if name == "LoadSaveMenu_Shared" then
		local src = __read(H_SHARED)
		if string.sub(src, 1, 3) == "\239\187\191" then src = string.sub(src, 4) end
		local f, err = loadstring(src, "@LoadSaveMenu_Shared.lua")
		if not f then error(err) end
		f()
		return true
	end
	print("include: unknown " .. tostring(name))
	return false
end

----------------------------------------------------------------------------------------------------
-- scenario driver
----------------------------------------------------------------------------------------------------
local function snapshotCalls()
	local c = {}
	for k, v in pairs(H.calls) do c[k] = v end
	return c
end
local function diffCalls(a, b)
	local d = {}
	for k, v in pairs(b) do local x = v - (a[k] or 0); if x ~= 0 then d[k] = x end end
	return d
end

local function step(name, fn)
	local c0 = snapshotCalls()
	local r0 = #H.rec
	local p0 = #H.prints
	local ok, err = pcall(fn)
	local seg = {}
	for i = r0 + 1, #H.rec do seg[#seg + 1] = H.rec[i] end
	H.steps[#H.steps + 1] = { name = name, ok = ok, err = (not ok) and tostring(err) or nil,
		calls = diffCalls(c0, snapshotCalls()), rec = seg, prints = #H.prints - p0 }
end

local function runTicks(max)
	local n = 0
	while CTX.update ~= nil and n < (max or 5000) do
		local f = CTX.update
		f()
		n = n + 1
	end
	return n
end

local function show()
	CTX.hidden = false
	CTX.show()
end
local function hide()
	CTX.hidden = true
	if CTX.hide then CTX.hide() end
end
local function deliver(files)
	LuaEvents.FileListQueryResults(files, H.lastQuery.id)
end

function H_Run()
	local src = __read(H_INCLUDER)
	if string.sub(src, 1, 3) == "\239\187\191" then src = string.sub(src, 4) end
	local f, err = loadstring(src, "@" .. H_INCLUDER_NAME)
	if not f then error(err) end
	f()

	local files = H_MakeFiles(50, false)
	if H_MODE == "load" then
		step("open", function() show() end)
		step("results", function() deliver(files) end)
		step("ticks", function() H.ticks1 = runTicks() end)
		for _, i in ipairs({ 2, 2, 5, 9, 2, 16, 18, 21, 22, 23, 22, 3, 40 }) do
			step("select " .. i, function() SetSelected(i) end)
		end
		step("sort by name", function()
			H_SORT = 2; RefreshSortPulldown(); RebuildFileList(); runTicks()
		end)
		step("select after sort 7", function() SetSelected(7) end)
		step("select after sort 8", function() SetSelected(8) end)
		step("auto toggle", function() OnAutoCheck(); deliver(H_MakeFiles(25, true)); runTicks() end)
		step("auto select 4", function() SetSelected(4) end)
		step("auto select 17", function() SetSelected(17) end)
		step("hide", function() hide() end)
		H_SORT = 1
		step("reopen", function() show(); deliver(files); runTicks() end)
		step("reopen select 1", function() SetSelected(1) end)
		step("reopen select 2", function() SetSelected(2) end)
		-- load a base save (no missing mods): popup flow
		step("load base save", function()
			SetSelected(1); SetSelected(2); OnActionButton()
		end)
		-- load a save that lists two uninstalled mods (the Lua.log error case)
		step("load missing-mod save", function()
			SetSelected(13); OnActionButton()
		end)
	else
		H_INGAME = true
		step("open", function() show() end)
		step("results", function() deliver(files) end)
		step("ticks", function() H.ticks1 = runTicks() end)
		for _, i in ipairs({ 2, 5, 16, 2 }) do
			step("select " .. i, function() SetSelected(i) end)
		end
		step("save over", function() SetSelected(-1); Controls.FileName:SetText("NewSave"); OnActionButton() end)
		step("hide", function() hide() end)
		step("reopen", function() show(); deliver(files); runTicks() end)
	end
	H.ctx = { setUpdates = CTX.setUpdates, clears = CTX.clears }
	return true
end
