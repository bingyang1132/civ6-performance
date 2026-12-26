-- ===========================================================================
-- CityBannerManager_Civ6PerfPolicy.lua  (UI, included by the game's own CityBannerManager.lua through its
-- "CityBannerManager_" wildcard include, before its Initialize() registers the event handlers)
--
-- CityBannerManager redraws every city banner of the player for EACH GovernmentPolicyChanged event (about 52 ms with
-- 21 cities, 29-31 events = 1.5-1.7 s). Redraw once, after the whole batch of events. This also covers a new government
-- or a policy slot being added, when the engine takes all cards out by itself.
-- ===========================================================================
local BASE_OnPolicyChanged = OnPolicyChanged;
local m_dirty = {};

function OnPolicyChanged(playerID)
	m_dirty[playerID] = true;
end

local function FlushPolicyBanners()
	if next(m_dirty) == nil then return; end
	local dirty = m_dirty;
	m_dirty = {};
	for playerID in pairs(dirty) do BASE_OnPolicyChanged(playerID); end
end

Events.GameCoreEventPublishComplete.Add(FlushPolicyBanners);

local BASE_OnShutdown = OnShutdown;
function OnShutdown()
	Events.GameCoreEventPublishComplete.Remove(FlushPolicyBanners);
	BASE_OnShutdown();
end
