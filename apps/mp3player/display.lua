-- Text formatting helpers shared by the VFD and the simpy labels.

local M = {}

function M.shorten(s, n)
    s = tostring(s or "")
    if #s <= n then return s end
    return s:sub(1, n - 1) .. "…"
end

function M.fmt_time(sec)
    sec = math.max(0, math.floor(tonumber(sec) or 0))
    return string.format("%02d:%02d", math.floor(sec / 60), sec % 60)
end

function M.album_line(track)
    if not track then return "NO ALBUM" end
    local album = tostring(track.album or "")
    local artist = tostring(track.artist or "")
    if artist ~= "" then
        return string.format("%s  ·  %s", album, artist)
    end
    if album ~= "" then return album end
    return "NO ALBUM"
end

function M.title_line(track)
    if not track then return "NO TRACK" end
    return tostring(track.title or track.file or "")
end

function M.track_text(track)
    if not track then return "NO TRACKS" end
    return M.shorten(string.format("%s  —  %s",
        track.title or track.file, track.artist or ""), 44)
end

return M
