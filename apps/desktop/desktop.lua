-- Multi-app desktop runner with program manager and task manager.
--
-- One Xt process hosts the desktop shell, in-process apps (clock/notes) and
-- the legacy t1.sh demos.  Legacy demos run as child processes and are
-- tracked/killed by the task manager; in-process apps share the Lua state and
-- the desktop bus.
local root = os.getenv('XTCW_ROOT')
if not root or root == '' then root = '../' end
package.path = root .. '/apps/?.lua;' .. root .. '/tools/?.lua;' .. package.path

local lui = require('lui')
local gui = require('gui_xt')
local Bus = require('desktop.bus')
local Rpc = require('desktop.rpc')
local Health = require('desktop.health')
local Catalog = require('desktop.catalog')
local AppManager = require('desktop.app_manager')
local Session = require('desktop.session')
local DemoApp = require('desktop.demo_app')
local FileService = require('desktop.file_service')
local ClockApp = require('clock.app')
local NotesApp = require('notes.app')
local FileChooserApp = require('filechooser.app')

local bus = Bus.new()
local rpc = Rpc.new(bus)
local catalog = Catalog.load(root)
local health = Health.new(bus, {
    interval = 1,
    timeout = 3,
    on_fail = function(id) AppManager.mark_unhealthy(id) end,
})

-- Task manager state -------------------------------------------------------
local tasks = {}
local task_order = {}
local selected_program = nil
local selected_task = nil

local function set_status(text)
    gui.set('desktop_status', 'label', tostring(text))
end

local function kind_label(kind)
    if kind == 'app' then return 'app' end
    if kind == 'cookbook' then return 'cookbook' end
    if kind == 'native' then return 'native' end
    return 'demo'
end

local function update_tasks()
    local list = {}
    for _, task in pairs(tasks) do list[#list + 1] = task end
    table.sort(list, function(a, b) return a.title < b.title end)

    task_order = {}
    local rows = {}
    for _, task in ipairs(list) do
        task_order[#task_order + 1] = task.id
        local status = task.status or 'running'
        if task.kind == 'external' and task.pid then
            status = 'pid ' .. tostring(task.pid)
        elseif task.kind == 'app' then
            status = 'in-process'
        end
        rows[#rows + 1] = task.title .. '\t' .. status
    end
    gui.set_string_list('task_lv', 'rows', rows)
    gui.set('task_lv', 'selected', -1)
    if os.getenv('DESKTOP_DEBUG') == '1' then
        print('TASKS ' .. tostring(#list))
    end
end

local function find_task(id)
    return id and tasks[id] or nil
end

local function selected_task_entry()
    local t = find_task(selected_task)
    if t then return t end
    local i = gui.get('task_lv', 'selected')
    if type(i) ~= 'number' or i < 0 or not task_order[i + 1] then return nil end
    selected_task = task_order[i + 1]
    return find_task(selected_task)
end

local function spawn_external(title, key, command, cwd, health_enabled)
    local pid, fd = xtcw_spawn(command, cwd, health_enabled and true or false)
    if not pid then
        set_status('Cannot launch ' .. title .. ': ' .. tostring(fd))
        return nil
    end

    local task_id = 'ext:' .. tostring(pid)
    tasks[task_id] = {
        id = task_id,
        key = key,
        title = title,
        kind = 'external',
        pid = pid,
        health_fd = (type(fd) == 'number' and fd >= 0) and fd or nil,
        last_heartbeat = os.time(),
        status = 'running',
    }
    update_tasks()
    set_status('Launched ' .. title .. ' (pid ' .. tostring(pid) .. ')')
    return pid
end

local function launch_external(entry)
    local command, cwd = Catalog.command(entry, root)
    if not command then
        set_status('No launcher for ' .. tostring(entry.title))
        return nil
    end

    -- commander_runner-based externals have the heartbeat timer; the native
    -- C test does not, so it only gets process-liveness checking.
    local use_health = (entry.kind == 'demo' or entry.kind == 'cookbook')
    return spawn_external(entry.title, entry.key, command, cwd, use_health)
end

local function launch_entry(entry)
    if not entry then return nil end
    if entry.kind == 'app' or entry.kind == 'demo' then
        local ctx, err = AppManager.open(entry.key)
        if not ctx then
            set_status('Cannot open ' .. entry.title .. ': ' .. tostring(err))
        end
        return ctx
    end
    return launch_external(entry)
end

local function close_task(task)
    if not task then return false end
    if task.kind == 'app' then
        return AppManager.close(task.key)
    end
    if task.pid then
        local ok, err = xtcw_kill(task.pid)
        if task.health_fd then
            xtcw_close_fd(task.health_fd)
            task.health_fd = nil
        end
        if ok then
            set_status('Terminating ' .. task.title .. ' (pid ' .. tostring(task.pid) .. ')')
        else
            set_status('Cannot terminate ' .. task.title .. ': ' .. tostring(err))
        end
        return ok
    end
    return false
end

local function entry_by_key(key)
    for _, entry in ipairs(catalog) do
        if entry.key == key then return entry end
    end
    return nil
end

local function close_all_tasks()
    -- Copy first: AppManager.close() emits app.closed, which mutates tasks.
    local external = {}
    for _, task in pairs(tasks) do
        if task.kind == 'external' and task.pid then
            external[#external + 1] = task
        end
    end
    AppManager.close_all()
    for _, task in ipairs(external) do
        xtcw_kill(task.pid)
        if task.health_fd then
            xtcw_close_fd(task.health_fd)
            task.health_fd = nil
        end
    end
    set_status('All tasks closed')
end

-- Public callback table (LUA(...) resolves these as globals) ---------------
_G.Desktop = {
    set_status = set_status,

    open = function(key)
        return launch_entry(entry_by_key(key))
    end,
    open_clock = function() return Desktop.open('clock') end,
    open_notes = function() return Desktop.open('notes') end,

    program_selected = function()
        local i = gui.get('program_lv', 'selected')
        if type(i) ~= 'number' or i < 0 or not catalog[i + 1] then return end
        selected_program = catalog[i + 1]
        gui.set('program_desc', 'label',
                selected_program.desc .. '\n\nKey: ' .. selected_program.key ..
                '   Type: ' .. kind_label(selected_program.kind))
    end,

    program_activate = function()
        if not selected_program then Desktop.program_selected() end
        launch_entry(selected_program)
    end,

    launch_selected = function()
        if not selected_program then Desktop.program_selected() end
        launch_entry(selected_program)
    end,

    close_selected_program = function()
        if not selected_program then return end
        local ids = {}
        for id, task in pairs(tasks) do
            if task.key == selected_program.key then ids[#ids + 1] = id end
        end
        for _, id in ipairs(ids) do close_task(tasks[id]) end
    end,

    task_selected = function()
        local i = gui.get('task_lv', 'selected')
        if type(i) ~= 'number' or i < 0 or not task_order[i + 1] then
            selected_task = nil
            return
        end
        selected_task = task_order[i + 1]
    end,

    focus_selected = function()
        local task = selected_task_entry()
        if not task then
            set_status('No task selected')
            return
        end
        if task.kind == 'app' and task.shell then
            xtcw_shell_raise(task.shell)
            set_status('Focused ' .. task.title)
        else
            set_status('External window: use the window manager to focus ' .. task.title)
        end
    end,

    close_selected_task = function()
        local task = selected_task_entry()
        if not task then
            set_status('No task selected')
            return
        end
        close_task(task)
    end,

    close_all = function()
        close_all_tasks()
        Session.save()
    end,

    broadcast = function()
        local text = gui.get('desktop_message', 'text') or ''
        bus:emit('desktop.broadcast', { text = text })
        set_status('Desktop broadcast: ' .. tostring(text))
    end,
}

-- App manager / bus --------------------------------------------------------
bus:on('rpc.request', function(request) rpc:dispatch(request) end)
FileService.init({ rpc = rpc })

-- HDF session store.  DESKTOP_SESSION_FILE overrides the default
-- $XDG_STATE_HOME/xtcw/desktop-session.hdf; DESKTOP_NO_SESSION=1 disables
-- both save and restore, DESKTOP_NO_RESTORE=1 only skips restore.
Session.init({ root = root, shell = _G.__shell_name__ })

AppManager.init({
    bus = bus,
    rpc = rpc,
    health = health,
    root = root,
    entries = catalog,
    loader = DemoApp.loader,
    apps = {
        clock = ClockApp,
        notes = NotesApp,
        filechooser = FileChooserApp,
    },
    on_change = function() Session.mark_dirty() end,
})
Session.attach(AppManager)

health:start()

bus:on('app.opened', function(payload)
    local inst = AppManager.get(payload.id)
    tasks['app:' .. payload.id] = {
        id = 'app:' .. payload.id,
        key = payload.id,
        title = payload.title,
        kind = 'app',
        shell = inst and inst.shell or nil,
        status = 'in-process',
    }
    update_tasks()
    set_status('Opened ' .. tostring(payload.title))
end)

bus:on('app.closed', function(payload)
    tasks['app:' .. payload.id] = nil
    if selected_task == 'app:' .. payload.id then selected_task = nil end
    update_tasks()
    set_status('Closed ' .. tostring(payload.title))
end)

local last_clock_status = nil
bus:on('clock.tick', function(payload)
    local t = tostring(payload.time)
    local sec = tonumber(t:match('(%d%d)$')) or 0
    if t ~= last_clock_status and sec % 5 == 0 then
        last_clock_status = t
        set_status('Clock: ' .. t)
    end
end)
bus:on('clock.send', function(payload)
    set_status('Clock sent: ' .. tostring(payload.time))
end)
bus:on('notes.broadcast', function(payload)
    set_status('Notes: ' .. tostring(payload.text))
end)
bus:on('filechooser.loaded', function(payload)
    set_status('File loaded: ' .. tostring(payload.path))
end)
bus:on('app.unhealthy', function(payload)
    set_status('Killed unresponsive ' .. tostring(payload.title))
end)

-- UI -----------------------------------------------------------------------
local ui = [[
(window :id "desktop_win" :title "XTCW Desktop" :width 1100 :height 720
  (grid :id "desktop_root" :weightx 1 :weighty 1
    (label :id "desktop_heading" :label "XTCW Desktop" :fontSize 26 :alignment "center"
           :gridx 0 :gridy 0 :gridWidth 2 :weightx 1 :weighty 0 :fill 3)
    (grid :id "desktop_toolbar" :gridx 0 :gridy 1 :gridWidth 2 :weightx 1 :weighty 0
      (button :id "desktop_open_clock" :label "Clock"
              :gridx 0 :gridy 0 :on-click "LUA(Desktop.open_clock)")
      (button :id "desktop_open_notes" :label "Notes"
              :gridx 1 :gridy 0 :on-click "LUA(Desktop.open_notes)")
      (button :id "desktop_close_all" :label "Close all"
              :gridx 2 :gridy 0 :on-click "LUA(Desktop.close_all)")
      (WLineEdit :id "desktop_message" :label "Hello apps"
                 :gridx 3 :gridy 0 :weightx 1 :weighty 0)
      (button :id "desktop_broadcast" :label "Broadcast"
              :gridx 4 :gridy 0 :on-click "LUA(Desktop.broadcast)"))
    (splitter :id "desktop_split" :orientation "vertical" :fraction 0.58
       :gridx 0 :gridy 2 :gridWidth 2 :weightx 1 :weighty 1 :fill 3
      (grid :id "program_panel" :weightx 1 :weighty 1
        (label :id "program_hdr" :label "Program Manager" :fontSize 16 :alignment "left"
               :gridx 0 :gridy 0 :weightx 1 :weighty 0 :fill 3)
        (WListView :id "program_lv"
           :gridx 0 :gridy 1 :weightx 1 :weighty 1 :fill 3
           :columnCount 2
           :columnTitles "Program\tType"
           :columnWidths "0,90"
           :columnAligns "0,0"
           :columnKinds "0,0"
           :showHeader 1
           :gridLines 1
           :alternateRows 1
           :visibleRows 12
           :on-row-activated "LUA(Desktop.program_selected)"
           :on-activate "LUA(Desktop.program_activate)")
        (label :id "program_desc" :label "" :fontSize 12 :alignment "left"
               :gridx 0 :gridy 2 :weightx 1 :weighty 0 :fill 3 :height 90)
        (grid :id "program_buttons" :gridx 0 :gridy 3 :weightx 1 :weighty 0
          (button :id "program_launch" :label "Launch"
                  :gridx 0 :gridy 0 :weightx 1 :weighty 0 :fill 3
                  :on-click "LUA(Desktop.launch_selected)")
          (button :id "program_close" :label "Close"
                  :gridx 1 :gridy 0 :weightx 1 :weighty 0 :fill 3
                  :on-click "LUA(Desktop.close_selected_program)")))
      (grid :id "task_panel" :weightx 1 :weighty 1
        (label :id "task_hdr" :label "Task Manager" :fontSize 16 :alignment "left"
               :gridx 0 :gridy 0 :weightx 1 :weighty 0 :fill 3)
        (WListView :id "task_lv"
           :gridx 0 :gridy 1 :weightx 1 :weighty 1 :fill 3
           :columnCount 2
           :columnTitles "Task\tStatus"
           :columnWidths "0,110"
           :columnAligns "0,0"
           :columnKinds "0,0"
           :showHeader 1
           :gridLines 1
           :alternateRows 1
           :visibleRows 12
           :on-row-activated "LUA(Desktop.task_selected)"
           :on-activate "LUA(Desktop.focus_selected)")
        (grid :id "task_buttons" :gridx 0 :gridy 2 :weightx 1 :weighty 0
          (button :id "task_focus" :label "Focus"
                  :gridx 0 :gridy 0 :weightx 1 :weighty 0 :fill 3
                  :on-click "LUA(Desktop.focus_selected)")
          (button :id "task_close" :label "Close"
                  :gridx 1 :gridy 0 :weightx 1 :weighty 0 :fill 3
                  :on-click "LUA(Desktop.close_selected_task)")
          (button :id "task_close_all" :label "Close all"
                  :gridx 2 :gridy 0 :weightx 1 :weighty 0 :fill 3
                  :on-click "LUA(Desktop.close_all)")))
    )
    (label :id "desktop_status" :label "Ready"
           :gridx 0 :gridy 3 :gridWidth 2 :weightx 1 :weighty 0 :fill 3
           :alignment "left" :fontSize 12)))
]]

function xtcw_shell_close_requested(shell_name)
    if FileService.close_by_shell(shell_name) then return end
    AppManager.close_by_shell(shell_name)
end

function on_close()
    Session.save()
    close_all_tasks()
    os.exit(0)
end

local ok, err = lui.run(ui)
if not ok then error('desktop: ' .. tostring(err)) end

-- Populate the program manager from t1.sh + built-in apps.
local program_rows = {}
for _, entry in ipairs(catalog) do
    program_rows[#program_rows + 1] = entry.title .. '\t' .. kind_label(entry.kind)
end
gui.set_string_list('program_lv', 'rows', program_rows)
gui.set('program_lv', 'selected', 0)
Desktop.program_selected()
update_tasks()

local restored = Session.restore()
if restored > 0 then
    print('SESSION restored=' .. tostring(restored))
    set_status('Restored ' .. tostring(restored) .. ' app(s)')
end
Session.start_autosave()

print('DESKTOP READY catalog=' .. tostring(#catalog) .. ' session=' .. tostring(Session.path()))

-- Poll external demo processes.
local function poll_tasks()
    local changed = false
    local now = os.time()

    for id, task in pairs(tasks) do
        if task.kind == 'external' and task.pid then
            local status, code = xtcw_process_status(task.pid)
            if status ~= 1 then
                if task.health_fd then
                    xtcw_close_fd(task.health_fd)
                    task.health_fd = nil
                end
                tasks[id] = nil
                if selected_task == id then selected_task = nil end
                changed = true
                set_status('Exited: ' .. task.title ..
                           (code and code >= 0 and (' (code ' .. tostring(code) .. ')') or ''))
            elseif task.health_fd then
                local got = xtcw_health_read(task.health_fd)
                if got then task.last_heartbeat = now end
                if now - task.last_heartbeat >= 3 then
                    set_status('Killed unresponsive ' .. task.title)
                    xtcw_kill(task.pid, 9)
                    xtcw_close_fd(task.health_fd)
                    task.health_fd = nil
                    tasks[id] = nil
                    if selected_task == id then selected_task = nil end
                    changed = true
                end
            end
        end
    end

    if changed then update_tasks() end
    xtapptimeout(500, poll_tasks)
end
xtapptimeout(500, poll_tasks)

-- Test/automation hooks ----------------------------------------------------
local auto = os.getenv('DESKTOP_AUTOOPEN')
if auto and auto ~= '' then
    local delay = 500
    for id in auto:gmatch('[^,]+') do
        local key = id:gsub('%s+', '')
        xtapptimeout(delay, function() Desktop.open(key) end)
        delay = delay + 400
    end
end

local autolaunch = os.getenv('DESKTOP_AUTOLAUNCH')
if autolaunch and autolaunch ~= '' then
    local delay = 600
    for key in autolaunch:gmatch('[^,]+') do
        local k = key:gsub('%s+', '')
        xtapptimeout(delay, function() Desktop.open(k) end)
        delay = delay + 500
    end
end

local autoprogram = os.getenv('DESKTOP_AUTOPROGRAM')
if autoprogram and autoprogram ~= '' then
    xtapptimeout(1200, function()
        for i, entry in ipairs(catalog) do
            if entry.key == autoprogram then
                gui.set('program_lv', 'selected', i - 1)
                Desktop.program_selected()
                Desktop.launch_selected()
                return
            end
        end
        set_status('Auto program not found: ' .. autoprogram)
    end)
end

local autob = os.getenv('DESKTOP_AUTOBROADCAST')
if autob and autob ~= '' then
    xtapptimeout(1500, function()
        gui.set('desktop_message', 'label', autob)
        Desktop.broadcast()
    end)
end

local autonotes = os.getenv('DESKTOP_AUTONOTES')
if autonotes and autonotes ~= '' then
    xtapptimeout(1700, function()
        gui.set('notes_edit', 'label', autonotes)
        NotesApp.send()
    end)
end

local test_healthy = os.getenv('DESKTOP_TEST_EXTERNAL_HEALTHY')
if test_healthy == '1' then
    xtapptimeout(1000, function()
        spawn_external('External Calc', 'calc',
                       './commander_runner -Luafile ../demos/demo_calc.lua',
                       root .. '/commander', true)
    end)
end

local test_hang = os.getenv('DESKTOP_TEST_EXTERNAL_HANG')
if test_hang == '1' then
    xtapptimeout(1000, function()
        spawn_external('Hanging Test', '__hang', 'sleep 10', root, true)
    end)
end

local autofile = os.getenv('DESKTOP_AUTOFILE')
if autofile == '1' then
    xtapptimeout(1200, function() Desktop.open('filechooser') end)
    xtapptimeout(1800, function() FileChooserApp.open() end)
    xtapptimeout(2600, function()
        local accept = os.getenv('DESKTOP_AUTOFILE_ACCEPT')
        if accept and accept ~= '' then
            gui.set('dfc_chooser', 'selectedPath', accept)
            DesktopFileChooser.accept()
        else
            DesktopFileChooser.cancel()
        end
    end)
end

local autoclose = tonumber(os.getenv('DESKTOP_AUTOCLOSE') or '0') or 0
if autoclose > 0 then
    xtapptimeout(autoclose * 1000, function() on_close() end)
end
