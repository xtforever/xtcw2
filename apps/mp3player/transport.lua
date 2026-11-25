-- Transport facade: wires a player and a queue, applies the runtime volume
-- and EQ, and exposes the operations both player UIs need.

local volume = require("volume")

local M = {}
M.__index = M

function M.new(opts)
    opts = opts or {}
    return setmetatable({
        player = opts.player,
        queue = opts.queue,
        cfg = opts.cfg or {},
        eq = opts.eq,
        volume = opts.volume,
        engine_type = opts.engine_type,
        on_track_change = opts.on_track_change,
        status = "",
    }, M)
end

function M:ensure_player()
    if self.player:is_running() then
        return true
    end
    local job, err = self.player:start()
    if not job then
        self.status = "player: " .. tostring(err)
        return false
    end

    local v = self.volume or volume.resolve(self.player, self.cfg)
    self.player:set_volume(v)
    if self.eq then self.eq:apply(self.player) end
    return true
end

function M:play_index(i)
    local track, index = self.queue:set_index(i)
    if not track then
        self.status = "no tracks"
        return false, self.status
    end
    if not self:ensure_player() then
        return false, self.status
    end

    local ok, err = self.player:load(track.path)
    if ok == false or (ok == nil and err ~= nil) then
        self.status = tostring(err or "load failed")
        return false, self.status
    end

    self.status = ""
    if self.on_track_change then
        self.on_track_change(track, index)
    end
    return true
end

function M:toggle_or_play()
    local state = self.player.state
    if state == "playing" or state == "paused" then
        return self.player:toggle()
    end
    if self.queue:count() == 0 then
        self.status = "no tracks"
        return false, self.status
    end
    return self:play_index(self.queue.index)
end

function M:stop()
    return self.player:stop()
end

function M:next()
    local _, index = self.queue:next()
    return self:play_index(index)
end

function M:prev()
    local _, index = self.queue:prev()
    return self:play_index(index)
end

function M:next_album()
    local _, index = self.queue:next_album()
    return self:play_index(index)
end

function M:prev_album()
    local _, index = self.queue:prev_album()
    return self:play_index(index)
end

function M:seek(seconds)
    return self.player:seek(seconds)
end

function M:set_volume(v)
    self.volume = v
    return self.player:set_volume(v)
end

function M:update()
    if self.player.update then
        self.player:update()
    end
end

function M:snapshot()
    local track, index = self.queue:current()
    local duration = (self.player.duration and self.player.duration > 0)
        and self.player.duration
        or (track and track.duration or 0)
    return {
        track = track,
        index = index,
        state = self.player.state or "idle",
        position = self.player.position or 0,
        duration = duration,
        engine_type = self.engine_type,
        status = self.status,
        last_error = self.player.last_error,
    }
end

function M:quit()
    if self.player.quit then
        self.player:quit()
    end
end

return M
