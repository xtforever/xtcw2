-- Five-band EQ mapping shared by the player facades.
-- The DSP engine accepts dB per UI band; mpg123 gets multipliers for the
-- approximate MPEG subband groups.

local M = {}
M.__index = M

function M.subbands(freq)
    local center = math.floor((tonumber(freq) or 0) / 689.0625)
    if center < 0 then center = 0 end
    if center > 31 then center = 31 end
    local out = {}
    for band = math.max(0, center - 1), math.min(31, center + 1) do
        out[#out + 1] = band
    end
    return out
end

function M.label(freq)
    freq = tonumber(freq) or 0
    if freq >= 1000 then
        return string.format("%g kHz", freq / 1000)
    end
    return string.format("%g Hz", freq)
end

function M.new(cfg)
    cfg = cfg or {}
    local e = setmetatable({ bands = {}, values = {}, map = {} }, M)
    e.bands = cfg.eq_bands or { 60, 250, 1000, 4000, 12000 }
    for i = 1, 5 do
        e.values[i] = math.floor(((cfg.eq_gain and cfg.eq_gain[i]) or 0) * 100)
        e.map[i] = M.subbands(e.bands[i])
    end
    return e
end

function M:apply_band(player, i, centibel)
    centibel = tonumber(centibel) or 0
    self.values[i] = centibel
    local mult = 10 ^ (centibel / 2000.0)
    if mult < 0.1 then mult = 0.1 end
    if mult > 4.0 then mult = 4.0 end

    if player.set_eq_band then
        player:set_eq_band(i, centibel / 100.0)
    else
        for _, band in ipairs(self.map[i] or {}) do
            if player:is_running() then player:set_eq(band, mult) end
        end
    end
end

function M:apply(player)
    for i = 1, 5 do
        self:apply_band(player, i, self.values[i])
    end
end

return M
