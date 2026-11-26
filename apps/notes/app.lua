-- Notes app for the multi-app desktop runner.
local gui = require('gui_xt')

local M = {
    id = 'notes',
    title = 'Notes',
    width = 560,
    height = 360,
}

M.ui = [[
(WAppWindow :width 560 :height 360 :windowMargin 16 :rowGap 8
  (label :id "notes_banner" :slot "menu" :label "Notes app" :alignment "left" :fontSize 12)
  (WLineEdit :id "notes_edit" :slot "content" :label "Type a message and press Broadcast" :fontSize 14)
  (button :id "notes_send" :slot "toolbar" :label "Broadcast" :on-click "LUA(NotesApp.send)")
  (label :id "notes_status" :slot "status" :label "Ready" :alignment "left" :fontSize 12))
]]

local active = false
local ctx_ref = nil

function M.start(ctx)
    active = true
    ctx_ref = ctx

    ctx.bus:on('desktop.broadcast', function(payload)
        if active then
            gui.set('notes_status', 'label',
                    'Desktop: ' .. tostring(payload and payload.text or ''))
        end
    end, ctx)

    ctx.bus:on('clock.tick', function(payload)
        if active then
            gui.set('notes_status', 'label',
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

function M.send()
    if not active or not ctx_ref then return end
    local text = gui.get('notes_edit', 'text') or ''
    ctx_ref.bus:emit('notes.broadcast', { id = 'notes', text = text })
end

function M.session_save(ctx)
    return { text = gui.get('notes_edit', 'text') or '' }
end

function M.session_restore(ctx, state)
    if type(state) == 'table' and type(state.text) == 'string' then
        gui.set('notes_edit', 'label', state.text)
    end
end

_G.NotesApp = M
return M
