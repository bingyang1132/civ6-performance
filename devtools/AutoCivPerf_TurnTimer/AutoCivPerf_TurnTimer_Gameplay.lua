-- ===========================================================================
-- AutoCivPerf_TurnTimer_Gameplay.lua  (gameplay script context)
-- Measurement only.  One print per event: "ACPERF|v=1|ctx=gp|ev=<event>|t=<seconds, os.clock>|turn=<n>|p=<player>".
-- os.clock() is available in gameplay Lua (MapDump's nonce, which mixes os.clock into its block id, varies between
-- runs in the archived Lua.log files) and on Windows it is wall time since process start, so gameplay and UI lines
-- share one clock.  No random numbers, no properties, no game state writes.
-- ===========================================================================

local VERSION = 1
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

local function Log(ev, p, extra)
  print(string.format("ACPERF|v=%d|ctx=gp|ev=%s|t=%.3f|turn=%d|p=%s%s", VERSION, ev, Now(), Turn(),
    tostring(p == nil and -1 or p), extra or ""))
end

local function Add(tbl, tname, name, fn)
  if tbl == nil or tbl[name] == nil then
    print("ACPERF|v=" .. VERSION .. "|ctx=gp|ev=missing|name=" .. tname .. "." .. name)
    return
  end
  local ok, err = pcall(function() tbl[name].Add(fn) end)
  if not ok then print("ACPERF|v=" .. VERSION .. "|ctx=gp|ev=missing|name=" .. tname .. "." .. name .. "|err=" .. tostring(err)) end
end

-- engine events (Events.*) as seen by gameplay scripts
Add(Events, "Events", "TurnBegin", function(turn) Log("turn_begin", -1, "|arg=" .. tostring(turn)) end)
Add(Events, "Events", "TurnEnd", function() Log("turn_end", -1) end)
Add(Events, "Events", "PlayerTurnActivated", function(p, first) Log("pta", p, "|first=" .. tostring(first)) end)
Add(Events, "Events", "PlayerTurnDeactivated", function(p) Log("ptd", p) end)
-- GameEvents used by HID's per-turn handlers (ordering reference)
Add(GameEvents, "GameEvents", "PlayerTurnStarted", function(p) Log("g_pts", p) end)
Add(GameEvents, "GameEvents", "OnPlayerTurnEnded", function(p) Log("g_pte", p) end)
Add(GameEvents, "GameEvents", "OnGameTurnStarted", function(turn) Log("g_gts", -1) end)
Add(GameEvents, "GameEvents", "OnGameTurnEnded", function(turn) Log("g_gte", -1) end)

local okT, unix = pcall(function() return os.time() end)
Log("gp_loaded", -1, "|clock=" .. tostring(clock ~= nil) .. "|unix=" .. tostring(okT and unix or "na"))
