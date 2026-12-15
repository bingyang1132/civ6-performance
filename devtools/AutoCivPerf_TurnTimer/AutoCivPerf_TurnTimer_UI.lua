-- ===========================================================================
-- AutoCivPerf_TurnTimer_UI.lua  (UI context "InGame")
-- Measurement only.  Lines in Lua.log: "ACPERF|v=1|ctx=ui|ev=<event>|t=<seconds, os.clock>|turn=<n>|p=<player>|...".
--   local_end    the local player pressed End Turn (Events.LocalPlayerTurnEnd)          -> start of the wait
--   local_begin  the local player's next turn began in the UI (Events.LocalPlayerTurnBegin) -> end of the wait
--   counts       per-turn counts of busy UI events since the previous local_begin (written at local_begin)
-- Optional autoplay: the top-bar button "TT" starts AUTOPLAY_TURNS turns of AutoplayManager (left click) or stops it.
-- AutoplayManager calls copied from the shipped Base\Assets\UI\Automation\Automation_StandardTests.lua:330-334 and the
-- Workshop mod 1670906686 CSC_UI.lua:63-78,313-317 (an InGame UI context).  During autoplay the AI plays the local civ:
-- use a throw-away copy of the save.  Nothing else here changes the game.
-- ===========================================================================

local VERSION = 1
local AUTOPLAY_TURNS = 10          -- edit to change the number of autoplay turns
local clock = (os ~= nil and os.clock) or nil

local function Now()
  if clock == nil then return -1 end
  local ok, v = pcall(clock)
  if ok and type(v) == "number" then return v end
  return -1
end

local function Turn()
  if Game == nil or Game.GetCurrentGameTurn == nil then return -1 end
  local ok, v = pcall(Game.GetCurrentGameTurn)
  if ok and type(v) == "number" then return v end
  return -1
end

local function LocalPlayer()
  if Game == nil or Game.GetLocalPlayer == nil then return -1 end
  local ok, v = pcall(Game.GetLocalPlayer)
  if ok and type(v) == "number" then return v end
  return -1
end

local function Log(ev, p, extra)
  print(string.format("ACPERF|v=%d|ctx=ui|ev=%s|t=%.3f|turn=%d|p=%s%s", VERSION, ev, Now(), Turn(),
    tostring(p == nil and -1 or p), extra or ""))
end

-- ---------------------------------------------------------------------------
-- per-turn event counters (a single integer increment per event)
-- ---------------------------------------------------------------------------
local COUNTED = { "UnitMoved", "UnitMoveComplete", "UnitAddedToMap", "UnitRemovedFromMap", "Combat",
  "GameCoreEventPublishComplete", "GreatPeoplePointsChanged", "PlotVisibilityChanged", "ResourceVisibilityChanged",
  "PlotYieldChanged", "CityProductionChanged", "PlayerResourceChanged", "ImprovementAddedToMap",
  "PlayerTurnActivated", "UnitSelectionChanged" }
local m_counts = {}

local function FlushCounts()
  local parts = {}
  for _, name in ipairs(COUNTED) do parts[#parts + 1] = name .. "=" .. tostring(m_counts[name] or 0) end
  Log("counts", LocalPlayer(), "|" .. table.concat(parts, "|"))
  m_counts = {}
end

local function AddEvent(name, fn)
  if Events == nil or Events[name] == nil then
    print("ACPERF|v=" .. VERSION .. "|ctx=ui|ev=missing|name=Events." .. name)
    return
  end
  local ok, err = pcall(function() Events[name].Add(fn) end)
  if not ok then print("ACPERF|v=" .. VERSION .. "|ctx=ui|ev=missing|name=Events." .. name .. "|err=" .. tostring(err)) end
end

-- ---------------------------------------------------------------------------
-- autoplay (optional)
-- ---------------------------------------------------------------------------
local m_autoplay = false

local function APCall(fname, ...)
  if AutoplayManager == nil or AutoplayManager[fname] == nil then
    print("ACPERF|v=" .. VERSION .. "|ctx=ui|ev=missing|name=AutoplayManager." .. fname)
    return false
  end
  local ok, err = pcall(AutoplayManager[fname], ...)
  if not ok then print("ACPERF|v=" .. VERSION .. "|ctx=ui|ev=error|name=AutoplayManager." .. fname .. "|err=" .. tostring(err)) end
  return ok
end

local function StartAutoplay()
  local lp = LocalPlayer()
  if lp < 0 then Log("autoplay_refused", lp, "|why=no_local_player") return end
  Log("autoplay_start", lp, "|turns=" .. AUTOPLAY_TURNS)
  APCall("SetTurns", AUTOPLAY_TURNS)
  APCall("SetReturnAsPlayer", lp)
  APCall("SetObserveAsPlayer", lp)
  if APCall("SetActive", true) then m_autoplay = true end
end

local function StopAutoplay()
  Log("autoplay_stop", LocalPlayer())
  APCall("SetTurns", 0)
  APCall("SetActive", false)
  m_autoplay = false
end

local function OnButton()
  local active = m_autoplay
  if AutoplayManager ~= nil and AutoplayManager.IsActive ~= nil then
    local ok, v = pcall(AutoplayManager.IsActive)
    if ok and type(v) == "boolean" then active = v end
  end
  if active then StopAutoplay() else StartAutoplay() end
end

local m_attached = nil
local function AttachButton()
  if m_attached ~= nil then return end
  local btn = Controls and Controls.TTButton
  if btn == nil then return end
  local ok = pcall(function()
    local parent = ContextPtr:LookUpControl("/InGame/TopPanel/RightContents")
    if parent == nil then error("no TopPanel/RightContents") end
    btn:ChangeParent(parent)
    parent:CalculateSize()
    parent:ReprocessAnchoring()
  end)
  if ok then
    m_attached = "toppanel"
  else
    m_attached = "floating"
    pcall(function() btn:SetAnchor("C,T"); btn:SetOffsetVal(380, 32) end)
  end
  pcall(function()
    btn:SetToolTipString("AutoCivPerf TurnTimer: click = autoplay " .. AUTOPLAY_TURNS ..
      " turns (AI plays your civ; use a copy of the save) / click again = stop")
  end)
  pcall(function() btn:RegisterCallback(Mouse.eLClick, OnButton) end)
end

-- ---------------------------------------------------------------------------
-- events
-- ---------------------------------------------------------------------------
local function Initialize()
  pcall(function() ContextPtr:SetHide(false) end)
  for _, name in ipairs(COUNTED) do
    local n = name
    AddEvent(n, function() m_counts[n] = (m_counts[n] or 0) + 1 end)
  end
  AddEvent("LocalPlayerTurnEnd", function() Log("local_end", LocalPlayer()) end)
  AddEvent("LocalPlayerTurnBegin", function() Log("local_begin", LocalPlayer()); FlushCounts() end)
  AddEvent("TurnBegin", function(turn) Log("turn_begin", -1, "|arg=" .. tostring(turn)) end)
  AddEvent("TurnEnd", function() Log("turn_end", -1) end)
  AddEvent("PlayerTurnActivated", function(p, first)
    if p == LocalPlayer() then Log("local_activated", p, "|first=" .. tostring(first)) end
  end)
  AddEvent("LoadScreenClose", function()
    AttachButton()
    local okT, unix = pcall(function() return os.time() end)
    Log("loadscreen_close", LocalPlayer(), "|unix=" .. tostring(okT and unix or "na") .. "|button=" .. tostring(m_attached))
  end)
  Log("ui_loaded", LocalPlayer(), "|clock=" .. tostring(clock ~= nil))
end

Initialize()
