-- Desktop-owned file chooser service.
--
-- Apps never create a file chooser themselves.  They call the
-- "filechooser.open" RPC; this module opens a desktop-owned chooser window and
-- replies with the selected path.
local lui = require('lui')
local gui = require('gui_xt')

local M = {
    req = nil,
    shell = nil,
    shell_name = nil,
    counter = 0,
}

local ui = [[
(WAppWindow :width 840 :height 620 :windowMargin 12 :rowGap 8
  (label :id "dfc_title" :slot "menu" :label "Open File" :alignment "left" :fontSize 12)
  (WfileChooser :id "dfc_chooser" :slot "content" :directory "." :pattern "*"
                :accept "LUA(DesktopFileChooser.accept)"
                :cancel "LUA(DesktopFileChooser.cancel)")
  (label :id "dfc_status" :slot "status" :label "Select a file" :alignment "left" :fontSize 12))
]]

function M.init(opts)
    M.rpc = opts.rpc
    M.rpc:handle('filechooser.open', function(request) M.open(request) end)
end

function M.open(request)
    if M.shell then
        M.rpc:reply(request, false, nil, 'file chooser is busy')
        return
    end

    M.req = request
    M.counter = M.counter + 1
    M.shell_name = 'desktop_filechooser_' .. tostring(M.counter)

    local shell = xtcw_shell_create(M.shell_name, 'Open File', 840, 620)
    if not shell then
        M.req = nil
        M.shell_name = nil
        M.rpc:reply(request, false, nil, 'cannot create file chooser shell')
        return
    end

    local root = lui.run_in(shell, ui)
    if not root then
        xtcw_shell_destroy(shell)
        M.req = nil
        M.shell_name = nil
        M.rpc:reply(request, false, nil, 'cannot build file chooser')
        return
    end

    M.shell = shell
    local params = request.params or {}
    gui.set('dfc_chooser', 'directory', params.directory or '.')
    gui.set('dfc_chooser', 'pattern', params.pattern or '*')
    gui.set('dfc_chooser', 'selectDirs', params.selectDirs and true or false)
    xtcw_shell_fit(shell, root)
    xtcw_shell_show(shell)
end

function M.finish(ok, result, error)
    local request = M.req
    local shell = M.shell

    M.req = nil
    M.shell = nil
    M.shell_name = nil

    if shell then
        -- Destroy after the current callback has returned.
        xtapptimeout(0, function() xtcw_shell_destroy(shell) end)
    end
    if request then
        M.rpc:reply(request, ok, result, error)
    end
end

function M.accept()
    local path = gui.get('dfc_chooser', 'selectedPath') or ''
    if path == '' then
        M.finish(false, nil, 'no file selected')
        return
    end
    M.finish(true, { path = path })
end

function M.cancel()
    M.finish(false, nil, 'cancelled')
end

function M.close_by_shell(shell_name)
    if shell_name == M.shell_name then
        M.cancel()
        return true
    end
    return false
end

_G.DesktopFileChooser = M
return M
