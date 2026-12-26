-- ===========================================================================
-- ToolTipLoader_Civ6PerfPolicy.lua  (UI; the game's ToolTipHelper includes every "ToolTipLoader_" file, so this
-- one also runs inside the policy screen, whichever GovernmentScreen.lua is in use.)
--
-- The policy screen asks the engine to clear every slot and put every card back, also when one card changed
-- (CivicsCommand::Execute: ClearPolicySlot for the whole list, then SlotPolicy; no "same card" check). Each removal
-- and each insertion re-evaluates the card's modifiers. This file leaves out the slots whose card stays the same.
-- It is still the game's own request, so in multiplayer every machine executes the same shorter list.
-- ===========================================================================
if ContextPtr == nil or ContextPtr:GetID() ~= "GovernmentScreen" then return; end

local function Log(s) print("CIV6PERF_POLICY|" .. s); end

-- ---------------------------------------------------------------------------
-- Cards with a RunOnce / Permanent modifier (also nested ones) keep an effect after removal, so putting them back
-- is not neutral. They are always sent, as the game does.
-- ---------------------------------------------------------------------------
local m_sticky = nil;
local function StickyCards()
	if m_sticky then return m_sticky; end
	local special, children, cards = {}, {}, {};
	for _, r in ipairs(DB.Query("SELECT ModifierId FROM Modifiers WHERE RunOnce = 1 OR Permanent = 1") or {}) do special[r.ModifierId] = true; end
	for _, r in ipairs(DB.Query("SELECT ModifierId, Value FROM ModifierArguments WHERE Name = 'ModifierId'") or {}) do
		children[r.ModifierId] = children[r.ModifierId] or {};
		table.insert(children[r.ModifierId], r.Value);
	end
	local function Has(id, seen)
		if special[id] then return true; end
		if seen[id] then return false; end
		seen[id] = true;
		for _, c in ipairs(children[id] or {}) do if Has(c, seen) then return true; end end
		return false;
	end
	for _, r in ipairs(DB.Query("SELECT PolicyType, ModifierId FROM PolicyModifiers") or {}) do
		if not cards[r.PolicyType] and Has(r.ModifierId, {}) then cards[r.PolicyType] = true; end
	end
	m_sticky = cards;
	return cards;
end

-- ---------------------------------------------------------------------------
-- A card can sit in its slot without any effect: after a change of government, and in a save made in that state, the
-- engine shows the cards but none of their modifiers is attached until the next confirmation puts every card back.
-- Leaving such a card out would leave it without effect. So slots are left out only when every modifier of every card
-- in a slot is attached to the player (counted, because two cards may share one); otherwise the full lists are sent.
-- ---------------------------------------------------------------------------
local m_cardModifiers = nil;
local function CardsWork(culture, player)
	if not m_cardModifiers then
		m_cardModifiers = {};
		for _, r in ipairs(DB.Query("SELECT PolicyType, ModifierId FROM PolicyModifiers") or {}) do
			m_cardModifiers[r.PolicyType] = m_cardModifiers[r.PolicyType] or {};
			table.insert(m_cardModifiers[r.PolicyType], r.ModifierId);
		end
	end
	local need, checked = {}, 0;
	for slot = 0, culture:GetNumPolicySlots() - 1 do
		local id = culture:GetSlotPolicy(slot);
		local info = id ~= nil and id >= 0 and GameInfo.Policies[id] or nil;
		if info and not StickyCards()[info.PolicyType] then
			for _, m in ipairs(m_cardModifiers[info.PolicyType] or {}) do need[m] = (need[m] or 0) + 1; checked = checked + 1; end
		end
	end
	if checked == 0 then return false; end
	for _, i in ipairs(GameEffects.GetModifiers()) do
		local id = GameEffects.GetModifierDefinition(i).Id;
		if need[id] then
			local owner = GameEffects.GetModifierOwner(i);
			if GameEffects.GetObjectType(owner) == "LOC_MODIFIER_OBJECT_PLAYER" and GameEffects.GetObjectsPlayerId(owner) == player then
				need[id] = need[id] > 1 and need[id] - 1 or nil;
			end
		end
	end
	return next(need) == nil;
end

-- May this card stay in its slot untouched? Only when putting it back would certainly succeed as well.
local function CanStay(culture, info)
	if StickyCards()[info.PolicyType] then return false; end
	return culture:IsPolicyUnlocked(info.Hash) and not culture:IsPolicyObsolete(info.Hash) and not culture:IsPolicyBanned(info.Hash);
end

-- Returns the shorter lists.
local function Reduce(culture, clearList, addList)
	if not CardsWork(culture, Game.GetLocalPlayer()) then return clearList, addList; end
	local clear, add, same = {}, {}, {};
	for slot, hash in pairs(addList) do add[slot] = hash; end
	for _, slot in ipairs(clearList) do
		local id = culture:GetSlotPolicy(slot);
		local info = id ~= nil and id >= 0 and GameInfo.Policies[id] or nil;
		if info and addList[slot] == info.Hash and CanStay(culture, info) then
			table.insert(same, slot);
			add[slot] = nil;
		elseif info or addList[slot] ~= nil then
			table.insert(clear, slot);
		end						-- an empty slot that stays empty needs nothing
	end
	-- Nothing changed: the engine must still get one card, else it does not note that the player has decided.
	if #clear == 0 and next(add) == nil then
		if #same == 0 then return clearList, addList; end
		local slot = table.remove(same, 1);
		table.insert(clear, slot);
		add[slot] = addList[slot];
	end
	return clear, add;
end

-- ---------------------------------------------------------------------------
-- The way in. A wrapper in the culture object's method table is never called in the game, so nothing of the
-- engine's is changed here. The confirm function reads the globals UI and Players of this context each time it runs:
--     UI.PlaySound("Confirm_Civic");  Players[local player]:GetCulture():RequestPolicyChanges(clearList, addList)
-- UI becomes a table that passes everything on to the real one. When that sound is asked for, Players is replaced for
-- exactly one lookup; the culture object it leads to shortens the lists and sends them through the real one.
-- ---------------------------------------------------------------------------
local RealUI, RealPlayers = UI, Players;

-- A request is carried out later (seconds later after a government change, or in multiplayer). Until its event is
-- here GetSlotPolicy still shows the old cards, so nothing may be left out: the full lists are sent.
local m_governmentPending, m_policiesPending = false, false;
Events.GovernmentChanged.Add(function(player) if player == Game.GetLocalPlayer() then m_governmentPending = false; end end);
Events.GovernmentPolicyChanged.Add(function(player)
	if player == Game.GetLocalPlayer() and not m_governmentPending then m_policiesPending = false; end
end);

local function Request(culture, clearList, addList, ...)
	local clear, add = clearList, addList;
	if not (m_governmentPending or m_policiesPending) then
		local ok, c, a = pcall(Reduce, culture, clearList, addList);
		if ok then clear, add = c, a; else Log("ev=error|" .. tostring(c)); end
	end
	m_policiesPending = true;
	return culture:RequestPolicyChanges(clear, add, ...);
end

-- An object that answers one method itself and passes every other one on to the real object.
local function Stand(real, name, func)
	return setmetatable({ [name] = function(_, ...) return func(real, ...); end }, { __index = function(_, key)
		local value = real[key];
		if type(value) ~= "function" then return value; end
		return function(_, ...) return value(real, ...); end;
	end });
end

local OneLookup = setmetatable({}, { __index = function(_, id)
	Players = RealPlayers;
	local player = RealPlayers[id];
	if player == nil or id ~= Game.GetLocalPlayer() then return player; end
	return Stand(player, "GetCulture", function(p, ...) return Stand(p:GetCulture(...), "RequestPolicyChanges", Request); end);
end });

UI = setmetatable({ PlaySound = function(sound, ...)
	if sound == "Confirm_Civic" then Players = OneLookup;
	elseif sound == "UI_Policies_Change_Government" then m_governmentPending = true; end
	return RealUI.PlaySound(sound, ...);
end }, { __index = RealUI });
Log("ev=install");
