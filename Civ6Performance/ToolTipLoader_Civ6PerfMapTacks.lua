-- ===========================================================================
-- ToolTipLoader_Civ6PerfMapTacks.lua  (UI; the game's ToolTipHelper includes every "ToolTipLoader_" file, so this one
-- also runs inside the context of the Workshop mod Detailed Map Tacks, 2428969051. In every other context, and when
-- that mod is not there, it returns at once.)
--
-- When a save is loaded and at the start of every turn that mod walks through all modifiers in the game. For each one
-- it asks for the owner, the state of the owner's requirements (0.4-0.7 ms per call, nearly all of the time), the
-- definition and the subjects, and only then looks whether it is one of the few adjacency modifiers it needs. This file finds those few first and lets the mod's own, unchanged
-- function run on them alone. Nothing of the mod is copied or replaced: which modifiers it needs is asked of the
-- mod's own GetModifierSubjectById.
-- ===========================================================================
if ContextPtr == nil or ContextPtr:GetID() ~= "dmt_yieldcalculator" then return; end

local function Log(s) print("CIV6PERF_MAPTACKS|" .. s); end

local m_original = nil;			-- the mod's CacheEffectiveModifiers
local m_usable = nil;			-- nil = not checked yet, false = always run the original on everything
local m_needed = {};			-- ModifierId => could the mod need it (for some owner)? Database facts, fixed during a game.

-- The mod reads the global GameEffects of this context each time. Run func with another table in its place.
local function With(effects, func, ...)
	local real = GameEffects;
	GameEffects = effects;
	local ok, a = pcall(func, ...);
	GameEffects = real;
	return ok, a;
end

-- ---------------------------------------------------------------------------
-- Leaving modifiers out is right only while the mod's function works as described above. Show it three made-up
-- modifiers and write down what it does with them: one inactive, one whose owner requirements are not met, and one for
-- which GetModifierSubjectById has no answer. It must ask exactly the known questions and use nothing but the
-- definition's Id. After an update that changes this, the mod runs as its author wrote it, at its own speed.
-- ---------------------------------------------------------------------------
local EXPECTED = "GetModifiers();GetModifierActive(-11);GetModifierOwner(-11);"
	.. "GetModifierActive(-12);GetModifierOwner(-12);GetModifierOwnerRequirementSet(-12);GetRequirementSetState(-22);"
	.. "GetModifierActive(-13);GetModifierOwner(-13);GetModifierOwnerRequirementSet(-13);GetRequirementSetState(-23);"
	.. "GetModifierDefinition(-13);GetModifierSubjects(-13);read Id;GetModifierSubjectById(CIV6PERF_NONE,-33);";

local function WorksAsKnown(playerID)
	local trace = {};
	local function Note(s) trace[#trace + 1] = s .. ";"; end
	local answers = {
		GetModifiers = function() return { -11, -12, -13 }; end,
		GetModifierActive = function(id) return id ~= -11; end,
		GetModifierOwner = function(id) return id - 20; end,
		GetModifierOwnerRequirementSet = function(id) return id - 10; end,
		GetRequirementSetState = function(id) return id == -23 and "Met" or "NotMet"; end,
		GetModifierDefinition = function() return setmetatable({}, { __index = function(_, key)
			Note("read " .. tostring(key));
			return key == "Id" and "CIV6PERF_NONE" or nil;
		end }); end,
		GetModifierSubjects = function() return {}; end,
	};
	local effects = setmetatable({}, { __index = function(_, name) return function(id, ...)
		Note(name .. "(" .. (id == nil and "" or tostring(id)) .. ")");
		return answers[name](id, ...);				-- an unknown name is an error: not as known
	end; end });
	local realById = GetModifierSubjectById;
	GetModifierSubjectById = function(id, player, owner)
		if player ~= playerID then Note("other player"); end
		Note("GetModifierSubjectById(" .. tostring(id) .. "," .. tostring(owner) .. ")");
		return nil;
	end;
	local ok, message = With(effects, m_original, playerID);
	GetModifierSubjectById = realById;
	local seen = table.concat(trace);
	if ok and seen == EXPECTED then return true; end
	Log("ev=unknown_version|" .. string.sub(tostring(message) .. "|" .. seen, 1, 200));
	return false;
end

-- Could the mod need this modifier for some owner? Asked once per ModifierId, as if every owner were the player's.
-- true also when in doubt.
local function IsNeeded(modifierId, playerID)
	local needed = m_needed[modifierId];
	if needed == nil then
		local ok, subject = With({ GetObjectsPlayerId = function() return playerID; end }, GetModifierSubjectById, modifierId, playerID, 0);
		needed = not ok or subject ~= nil;
		m_needed[modifierId] = needed;
	end
	return needed;
end

local function NeededModifiers(playerID)
	local GetModifierActive, GetModifierDefinition, GetModifierOwner = GameEffects.GetModifierActive, GameEffects.GetModifierDefinition, GameEffects.GetModifierOwner;
	local list = {};
	for _, id in ipairs(GameEffects.GetModifiers()) do
		if GetModifierActive(id) then
			local definition = GetModifierDefinition(id);
			local modifierId = definition and definition.Id;
			if modifierId == nil then
				list[#list + 1] = id;
			elseif IsNeeded(modifierId, playerID) then
				-- the same question again with the real owner leaves out the other players' ones
				local ok, subject = pcall(GetModifierSubjectById, modifierId, playerID, GetModifierOwner(id));
				if not ok or subject ~= nil then list[#list + 1] = id; end
			end
		end
	end
	return list;
end

local function Fast(playerID)
	local list = NeededModifiers(playerID);
	local ok, message = With(setmetatable({ GetModifiers = function() return list; end }, { __index = GameEffects }), m_original, playerID);
	if not ok then error(message, 0); end
end

local function CacheEffectiveModifiers_Civ6Perf(playerID, ...)
	if m_usable ~= false and playerID == Game.GetLocalPlayer() then
		if m_usable == nil then
			local ok, known = pcall(WorksAsKnown, playerID);
			m_usable = ok and known;
		end
		if m_usable then
			local ok, message = pcall(Fast, playerID);
			if ok then return; end
			m_usable = false;
			Log("ev=error|" .. string.sub(tostring(message), 1, 200));
		end
	end
	return m_original(playerID, ...);				-- it empties its tables first, so a second run is a clean one
end

-- The mod defines its functions after this file has run, and calls them by their global names. So put ours in place
-- when the context is ready, at the latest at the first event the mod itself listens to (we are registered first).
local function Install()
	if m_original ~= nil or type(CacheEffectiveModifiers) ~= "function" or type(GetModifierSubjectById) ~= "function" then return; end
	if CacheEffectiveModifiers == Civ6PerfMapTacks_Installed then return; end	-- another run of this file was first
	m_original = CacheEffectiveModifiers;
	CacheEffectiveModifiers = CacheEffectiveModifiers_Civ6Perf;
	Civ6PerfMapTacks_Installed = CacheEffectiveModifiers;
	Log("ev=install");
end

ContextPtr:SetInitHandler(Install);
Events.LoadGameViewStateDone.Add(Install);
Events.LocalPlayerTurnBegin.Add(Install);
