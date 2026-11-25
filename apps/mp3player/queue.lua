-- Track queue: playlist/library loading plus index and album navigation.
-- No GUI or player dependency, so both main.lua and simpy.lua can reuse it.

local playlist_library = require("playlist_library")
local library = require("library")

local M = {}
M.__index = M

local function load_tracks(cfg)
    local entries, imported, summary = playlist_library.ensure(cfg)
    if entries and #entries > 0 then
        return playlist_library.queue(cfg, entries), {
            entries = entries,
            imported = imported,
            summary = summary,
        }
    end
    return library.load(cfg)
end

function M.from_tracks(tracks, index)
    local q = setmetatable({
        tracks = tracks or {},
        index = 1,
        info = {},
    }, M)
    q:set_index(index or 1)
    return q
end

function M.load(cfg, start_index)
    local tracks, info = load_tracks(cfg)
    if not tracks then
        return nil, info
    end
    local q = M.from_tracks(tracks, start_index or cfg.start_track or 1)
    q.info = info
    return q
end

function M:count()
    return #self.tracks
end

function M:current()
    return self.tracks[self.index], self.index
end

function M:set_index(i)
    local n = #self.tracks
    if n == 0 then
        self.index = 1
        return nil
    end
    i = tonumber(i) or 1
    self.index = ((i - 1) % n) + 1
    return self.tracks[self.index], self.index
end

function M:index_of(path)
    for i, track in ipairs(self.tracks) do
        if track.path == path then return i end
    end
    return nil
end

function M:next()
    return self:set_index(self.index + 1)
end

function M:prev()
    return self:set_index(self.index - 1)
end

function M:next_album()
    return self:set_index(playlist_library.next_album(self.tracks, self.index))
end

function M:prev_album()
    return self:set_index(playlist_library.prev_album(self.tracks, self.index))
end

return M
