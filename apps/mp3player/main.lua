-- mp3player demo bootstrap: fixed chassis, library, mpg123 controller.
local root = os.getenv("MP3PLAYER_ROOT")
if not root or root == "" then root = "." end

package.path = root .. "/apps/mp3player/?.lua;" .. package.path
package.cpath = root .. "/apps/mp3player/c/?.so;" .. package.cpath

local boot = require("bootstrap").init()
local cfg = boot.cfg

local lui = require("lui")
local gui = require("gui_xt")
local script = require("script")
local analysis = require("analysis")
local Queue = require("queue")
local Engine = require("engine")
local Eq = require("eq")
local Transport = require("transport")
local display = require("display")

local cw = (cfg.chassis and cfg.chassis.width) or 1160
local ch = (cfg.chassis and cfg.chassis.height) or 770

local queue, lib_info = Queue.load(cfg)
if not queue then
    queue = Queue.from_tracks({}, 1)
    lib_info = { error = lib_info }
end
local tracks = queue.tracks
local index = queue.index
local player, engine_type = Engine.create(cfg)
local status_text = lib_info and lib_info.error or "ready"
local current_analysis = nil
local last_vfd = {}
local last_spec = nil
local last_vu = {}
local last_play_icon = nil

local function set_vfd(field, value)
    value = tostring(value or "")
    if last_vfd[field] ~= value then
        last_vfd[field] = value
        gui.set("vfd", field, value)
    end
end

local function status_update()
    local t = tracks[index]
    if not t then
        set_vfd("album", "NO ALBUM")
        set_vfd("title", "NO TRACKS")
        set_vfd("playState", status_text or "IDLE")
        return
    end
    local dur = player.duration > 0 and player.duration or (t.duration or 0)
    local pos = player.position or 0
    local rem = math.max(0, dur - pos)
    set_vfd("album", string.format("%s  ·  %s", t.album or "", t.artist or ""))
    set_vfd("title", t.title or t.file or "")
    set_vfd("elapsed", display.fmt_time(pos))
    set_vfd("remaining", "-" .. display.fmt_time(rem))
    set_vfd("playState", string.upper(player.state or "idle"))
    local play_icon = (player.state == "playing") and "pause" or "play"
    if play_icon ~= last_play_icon then
        last_play_icon = play_icon
        gui.set("playbtn", "icon", play_icon)
    end
    gui.set("seek", "positionMs", math.floor(pos * 1000))
    gui.set("seek", "durationMs", math.floor(dur * 1000))
end

local eq = Eq.new(cfg)
local eq_bands = eq.bands
local eq_label = Eq.label

local transport = Transport.new{
    player = player,
    queue = queue,
    cfg = cfg,
    eq = eq,
    engine_type = engine_type,
    on_track_change = function(track, idx)
        analysis.stop(current_analysis)
        current_analysis = nil
        if engine_type == "dsp" then
            eq:apply(player)
        else
            current_analysis = analysis.prepare(cfg, track.path, function(h)
                if h.error then status_text = "analysis: " .. h.error end
            end)
        end
    end,
}

function on_play()
    if #tracks == 0 then status_update(); return end
    transport:toggle_or_play()
    index = queue.index
    if transport.status ~= "" then status_text = transport.status end
    status_update()
end

function on_stop()
    transport:stop()
    status_update()
end

function on_next()
    transport:next()
    index = queue.index
    status_update()
end

function on_prev()
    transport:prev()
    index = queue.index
    status_update()
end

function on_prev_album()
    transport:prev_album()
    index = queue.index
    status_update()
end

function on_next_album()
    transport:next_album()
    index = queue.index
    status_update()
end

function on_seek()
    local ms = tonumber(gui.get("seek", "positionMs")) or 0
    transport:seek(ms / 1000)
end

function on_volume()
    local v = tonumber(gui.get("vol", "value")) or 80
    transport:set_volume(v)
end

local function apply_eq(i)
    local centibel = tonumber(gui.get("eq" .. i, "value")) or 0
    eq:apply_band(player, i, centibel)
end

-- One callback for all five faders.  LUA(on_eq, N) passes N as a string,
-- so convert it back to the band number before reading the fader value.
function on_eq(band)
    apply_eq(tonumber(band) or 1)
end

local library_job = nil

local function reload_library()
    local current = queue:current()
    local old_path = current and current.path
    local new_queue, info = Queue.load(cfg)
    queue = new_queue or Queue.from_tracks({}, 1)
    transport.queue = queue
    tracks = queue.tracks
    lib_info = info
    local idx = old_path and queue:index_of(old_path) or queue.index
    queue:set_index(idx or 1)
    index = queue.index
    status_update()
end

function on_library()
    if library_job and script.is_running(library_job) then return end
    _G.on_library_event = function(ev)
        if ev and ev.kind == "exit" then
            library_job = nil
            reload_library()
        end
    end
    local argv = { "bash", root .. "/apps/mp3player/run_library.sh" }
    local cp = os.getenv("MP3PLAYER_CONFIG")
    if cp and cp ~= "" then argv[#argv + 1] = cp end
    library_job = script.start_argv(argv, { on_event = "on_library_event" })
    if not library_job then
        status_text = "library: start failed"
        status_update()
    end
end

function on_quit()
    if library_job and script.is_running(library_job) then script.stop(library_job) end
    transport:quit()
    xtappexitflag()
end

-- The LUI lifecycle calls on_close() for WM_DELETE_WINDOW.  Stop the audio
-- engine before the widget tree is destroyed so no thread keeps running (or
-- blocks the join in __gc) after the window is gone.
function on_close()
    on_quit()
end

local ui = require("views.main_ui").build{
    width = cw,
    height = ch,
    volume = cfg.volume or 80,
    eq_labels = {
        eq_label(eq_bands[1]), eq_label(eq_bands[2]), eq_label(eq_bands[3]),
        eq_label(eq_bands[4]), eq_label(eq_bands[5]),
    },
}

local ok, err = lui.run(ui)
if not ok then error("mp3player: " .. tostring(err)) end

status_update()

local function set_meters(levels, rms, peak)
    if not levels then return end
    local parts = {}
    for i, v in ipairs(levels) do
        parts[i] = string.format("%.0f", v)
    end
    local spec = table.concat(parts, ",")
    if spec ~= last_spec then
        last_spec = spec
        gui.set("spec", "levels", spec)
    end
    local function set_vu(id, field, value)
        local key = id .. "." .. field
        if last_vu[key] ~= value then
            last_vu[key] = value
            gui.set(id, field, value)
        end
    end
    -- The bar follows the peak envelope.  RMS alone sits far below the
    -- peak marker on quiet material and looks like a half-filled meter.
    local l_l = math.max((rms and rms[1]) or -120, (peak and peak[1]) or -120)
    local l_r = math.max((rms and rms[2]) or -120, (peak and peak[2]) or -120)
    set_vu("vu_l", "level", math.floor(l_l * 10))
    set_vu("vu_r", "level", math.floor(l_r * 10))
    set_vu("vu_l", "peak", math.floor(((peak and peak[1]) or -60) * 10))
    set_vu("vu_r", "peak", math.floor(((peak and peak[2]) or -60) * 10))
end

local function tick()
    transport:update()
    status_update()
    if player.levels then
        set_meters(player.levels, player.rms, player.peak)
    elseif current_analysis and current_analysis.ready and
       (player.state == "playing" or player.state == "paused") then
        local r = analysis.spectrum(current_analysis, player.position, cfg)
        if r then set_meters(r.levels, r.rms, r.peak) end
    end
    xtapptimeout(100, tick)
end
xtapptimeout(200, tick)

if os.getenv("MP3PLAYER_AUTOPLAY") == "1" then
    xtapptimeout(200, on_play)
end

local autoclose = tonumber(os.getenv("MP3PLAYER_AUTOCLOSE") or "0") or 0
if autoclose > 0 then
    xtapptimeout(autoclose, function()
        on_quit()
    end)
end
