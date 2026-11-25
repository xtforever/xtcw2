-- Resolve the volume used when a player is (re)started.
--
-- A fader change updates player.volume at runtime.  When Play starts the
-- engine later, that runtime value must win over cfg.volume; otherwise the
-- player falls back to the volume from the config file and the user's change
-- is lost.

local M = {}

function M.resolve(player, cfg)
    local v = tonumber(player and player.volume)
    if v == nil then v = tonumber(cfg and cfg.volume) end
    if v == nil then v = 80 end
    if v < 0 then v = 0 end
    if v > 100 then v = 100 end
    return v
end

return M
