-- File chooser app for the desktop.
--
-- The chooser itself lives in the desktop (apps/desktop/file_service.lua).
-- This app only requests it via RPC and imports the selected text file.
local gui = require('gui_xt')

local M = {
    id = 'filechooser',
    title = 'File Chooser',
    width = 900,
    height = 620,
}

M.ui = [[
(WAppWindow :width 900 :height 620 :windowMargin 12 :rowGap 8
  (label :id "fc_hdr" :slot "menu"
         :label "File Chooser (desktop RPC)" :alignment "left" :fontSize 12)
  (Wbravo :id "fc_ed" :slot "content"
          :text "Pick a UTF-8 text file. The chooser is owned by the desktop."
          :xftFont "Monospace-12" :exposeInterval 100)
  (button :id "fc_open" :slot "toolbar" :label "Open file…"
          :on-click "LUA(FileChooserApp.open)")
  (label :id "fc_status" :slot "status" :label "Ready"
         :alignment "left" :fontSize 12))
]]

local active = false
local ctx_ref = nil

function M.start(ctx)
    active = true
    ctx_ref = ctx

    ctx.bus:on('desktop.broadcast', function(payload)
        if active then
            gui.set('fc_status', 'label',
                    'Desktop: ' .. tostring(payload and payload.text or ''))
        end
    end, ctx)

    ctx.bus:on('clock.tick', function(payload)
        if active then
            gui.set('fc_status', 'label',
                    'Clock tick: ' .. tostring(payload and payload.time or ''))
        end
    end, ctx)
end

function M.health(ctx)
    return active
end

function M.stop(ctx)
    active = false
    if ctx and ctx.bus then ctx.bus:off_owner(ctx) end
    ctx_ref = nil
end

function M.open()
    if not active or not ctx_ref then return end
    gui.set('fc_status', 'label', 'Opening desktop file chooser…')

    ctx_ref.rpc:request('filechooser.open', {
        directory = '.',
        pattern = '*',
    }, function(ok, result, err)
        if not active then return end
        if not ok then
            gui.set('fc_status', 'label',
                    'File chooser: ' .. tostring(err or 'cancelled'))
            return
        end

        local path = result and result.path or ''
        local f = io.open(path, 'rb')
        if not f then
            gui.set('fc_status', 'label', 'Cannot open ' .. tostring(path))
            return
        end
        local data = f:read('*a') or ''
        f:close()
        data = data:gsub('\r\n', '\n'):gsub('\r', '\n')

        local ed = gui.get_widget('fc_ed')
        if ed then xtaction(ed, 'set_text', data) end
        gui.set('fc_status', 'label', 'Loaded ' .. path)
        ctx_ref.bus:emit('filechooser.loaded', {
            app = 'filechooser',
            path = path,
            bytes = #data,
        })
    end)
end

_G.FileChooserApp = M
return M
