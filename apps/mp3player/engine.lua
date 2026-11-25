-- Player backend selection: the in-process DSP engine when available,
-- otherwise the mpg123 remote controller.

local M = {}

function M.create(cfg)
    cfg = cfg or {}
    local use_dsp = not (cfg.player and cfg.player.engine == "mpg123")
    local ok, dsp = pcall(require, "player_dsp")
    local mod
    if use_dsp and ok and dsp.available then
        mod = dsp
    else
        mod = require("player")
    end
    return mod.new(cfg), mod.engine_type
end

return M
