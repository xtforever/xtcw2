-- xedit MVP on xtcw/LUI.
--
-- The editor surface is Wbravo (piece table, UTF-8, undo/redo, selection and
-- clipboard). File I/O, dirty tracking, find/replace and the UI chrome live in
-- Lua for now; the long-term plan is a reusable C editor core (see PORTING.md).

local gui = require('gui_xt')
local lui = require('lui')

-- Make util.lua importable regardless of the runner's working directory.
-- lui.load() uses the plain filename as the chunk name, so accept both the
-- "@path" form (normal Lua scripts) and the bare path form.
local src = debug.getinfo(1, "S").source:gsub("^@", "")
local script_dir = src:match("^(.*)/[^/]+$")
if script_dir then
    package.path = script_dir .. "/?.lua;" .. package.path
end
local util = require('util')

local ed
local save_path = ""
local saved_text = ""
local search_start = 1
local last_search = ""
local last_case = false
local last_dirty = false

-- ---------------------------------------------------------------- helpers

local function current_text()
    local w = ed or gui.get_widget("ed")
    if not w then return "" end
    return xtkaroed_get_text(w) or ""
end

local function set_editor_text(text)
    local w = ed or gui.get_widget("ed")
    if not w then return end
    xtaction(w, "set_text", text or "")
    xtaction(w, "SetFocus")
end

local function focus_editor()
    local w = ed or gui.get_widget("ed")
    if w then xtaction(w, "SetFocus") end
end

-- Insert UTF-8 text at the current caret/selection.  KaroEd's insert_text
-- handles arbitrary-length single-line input; an empty replacement deletes
-- the current selection.
local function insert_editor_text(text)
    local w = ed or gui.get_widget("ed")
    if not w then return end
    if text == nil or text == "" then
        xtaction(w, "delete_backward")
        return
    end
    xtaction(w, "insert_text", text)
end

-- Select a byte range [s, e] (1-based, inclusive) in KaroEd.
local function select_byte_range(text, s, e)
    local w = ed or gui.get_widget("ed")
    if not w then return end
    local l0, c0 = util.byte_to_line_col(text, s)
    local l1, c1 = util.byte_to_line_col(text, e + 1)
    xtaction(w, "set_selection", c0, l0, c1, l1)
end

local function is_dirty()
    return current_text() ~= saved_text
end

local function display_name()
    if save_path == "" then return "[No Name]" end
    return util.basename(save_path)
end

local function set_status(msg)
    gui.set("status", "message", msg)
end

local function refresh_status()
    local dirty = is_dirty()
    last_dirty = dirty
    set_status(string.format("%s%s", display_name(), dirty and " — modified" or " — saved"))
end

local function do_save(path)
    if not path or path == "" then return false end
    local text = current_text()
    local ok, err = util.write_file_atomic(path, text)
    if not ok then
        gui.alert("Save failed:\n" .. tostring(err), { title = "xedit" })
        set_status("Save failed: " .. tostring(err))
        return false
    end
    save_path = path
    saved_text = text
    refresh_status()
    set_status("Saved " .. path)
    return true
end

local function do_open(path, opts)
    opts = opts or {}
    if not path or path == "" then return false end
    if is_dirty() then
        local ok = gui.confirm("Discard unsaved changes?", {
            title = "xedit",
            ok_label = "Discard",
            cancel_label = "Cancel",
        })
        if not ok then return false end
    end
    local data, err = util.read_file(path)
    if not data then
        local msg = "Open failed:\n" .. tostring(err)
        if opts.silent then
            set_status(msg)
        else
            gui.alert(msg, { title = "xedit" })
        end
        return false
    end
    data = util.normalize_newlines(data)
    set_editor_text(data)
    save_path = path
    saved_text = data
    search_start = 1
    refresh_status()
    set_status("Opened " .. path)
    return true
end

local function new_file()
    if is_dirty() then
        local ok = gui.confirm("Discard unsaved changes?", {
            title = "xedit",
            ok_label = "Discard",
            cancel_label = "Cancel",
        })
        if not ok then return end
    end
    set_editor_text("")
    save_path = ""
    saved_text = ""
    search_start = 1
    refresh_status()
    set_status("[No Name] — saved")
end

local function save_as()
    local default = save_path ~= "" and save_path or "untitled.txt"
    local path = gui.prompt("Save As", "File name:", default)
    if not path or path == "" then return false end
    return do_save(path)
end

local function save()
    if save_path == "" then return save_as() end
    return do_save(save_path)
end

local function quit()
    if not is_dirty() then
        graceful_shutdown()
        return
    end
    local result = gui.choice("Save changes before quitting?", {
        title = "xedit",
        ok_label = "Save",
        cancel_label = "Don't save",
        aux_label = "Cancel",
        show_aux = true,
    })
    if result == 1 then
        if save() then graceful_shutdown() end
    elseif result == 0 then
        graceful_shutdown()
    else
        set_status("Quit cancelled")
    end
end

-- ---------------------------------------------------------------- search

local function find_next_text(pattern, case_insensitive, from)
    if not pattern or pattern == "" then return false end
    local w = ed or gui.get_widget("ed")
    if not w then return false end

    local text = current_text()
    from = tonumber(from) or search_start
    if from < 1 then from = 1 end

    local s, e = util.find_plain(text, pattern, from, case_insensitive)
    local wrapped = false
    if not s and from > 1 then
        s, e = util.find_plain(text, pattern, 1, case_insensitive)
        wrapped = s ~= nil
    end
    if not s then
        set_status("Not found: " .. pattern)
        gui.alert("Not found:\n" .. pattern, { title = "xedit" })
        return false
    end

    select_byte_range(text, s, e)
    xtaction(w, "SetFocus")
    search_start = e + 1
    set_status(wrapped and ("Found (wrapped): " .. pattern) or ("Found: " .. pattern))
    return true
end

local function ask_pattern()
    local p = gui.prompt("Find", "Search for:", last_search)
    if p == nil then return nil end
    p = tostring(p)
    if p == "" then return nil end
    last_search = p
    return p
end

local function find_prompt()
    local pattern = ask_pattern()
    if not pattern then return end
    search_start = 1
    find_next_text(pattern, last_case, search_start)
end

local function find_next()
    local pattern = last_search
    if pattern == "" then
        pattern = ask_pattern()
        if not pattern then return end
        search_start = 1
    end
    find_next_text(pattern, last_case, search_start)
end

local function replace_prompt()
    local pattern = gui.prompt("Replace", "Search for:", last_search)
    if not pattern or pattern == "" then return end
    pattern = tostring(pattern)
    last_search = pattern

    local replacement = gui.prompt("Replace", "Replace with:", "")
    if replacement == nil then return end
    replacement = tostring(replacement)

    local all = gui.confirm("Replace all occurrences?", {
        title = "xedit",
        ok_label = "All",
        cancel_label = "First only",
    })

    local text = current_text()
    if all then
        local new_text, count = util.replace_all_plain(text, pattern, replacement, last_case)
        if count == 0 then
            gui.alert("Not found:\n" .. pattern, { title = "xedit" })
            return
        end
        set_editor_text(new_text)
        search_start = 1
        refresh_status()
        set_status(string.format("Replaced %d occurrence(s)", count))
        return
    end

    local s, e = util.find_plain(text, pattern, search_start, last_case)
    if not s and search_start > 1 then
        s, e = util.find_plain(text, pattern, 1, last_case)
    end
    if not s then
        gui.alert("Not found:\n" .. pattern, { title = "xedit" })
        return
    end

    if replacement:find("\n", 1, true) then
        local new_text = text:sub(1, s - 1) .. replacement .. text:sub(e + 1)
        set_editor_text(new_text)
        search_start = s + #replacement
        refresh_status()
        set_status("Replaced 1 occurrence")
        return
    end

    select_byte_range(text, s, e)
    insert_editor_text(replacement)
    search_start = s + #replacement
    refresh_status()
    set_status("Replaced 1 occurrence")
end

-- ---------------------------------------------------------------- callbacks

function cb_new() new_file() end
function cb_open()
    local w = gui.get_widget("fs")
    if w then xtaction(w, "popup_files") end
end
function cb_save() save() end
function cb_save_as() save_as() end
function cb_quit() quit() end

function cb_undo()
    local w = ed or gui.get_widget("ed")
    if w then xtaction(w, "undo"); xtaction(w, "SetFocus") end
    refresh_status()
end

function cb_redo()
    local w = ed or gui.get_widget("ed")
    if w then xtaction(w, "redo"); xtaction(w, "SetFocus") end
    refresh_status()
end

function cb_cut()
    local w = ed or gui.get_widget("ed")
    if w then xtaction(w, "cut_selection"); xtaction(w, "SetFocus") end
    refresh_status()
end

function cb_copy()
    local w = ed or gui.get_widget("ed")
    if w then xtaction(w, "copy_selection"); xtaction(w, "SetFocus") end
end

function cb_paste()
    local w = ed or gui.get_widget("ed")
    if w then xtaction(w, "insert_selection"); xtaction(w, "SetFocus") end
    refresh_status()
end

function cb_select_all()
    local w = ed or gui.get_widget("ed")
    if w then xtaction(w, "select_all"); xtaction(w, "SetFocus") end
end

function cb_find() find_prompt() end
function cb_find_next() find_next() end
function cb_replace() replace_prompt() end

function cb_about()
    gui.alert("xedit on xtcw\n\nA modern LUI/Wbravo revival of the classic X11 xedit.\n"
              .. "MVP: open/save, undo/redo, find/replace, UTF-8.",
              { title = "About xedit" })
end

function on_open_selected()
    local path = gui.get("fs", "selectedPath") or ""
    if path ~= "" then do_open(path) end
end

function on_editor_changed()
    refresh_status()
end

-- ---------------------------------------------------------------- UI

local ui = [[
(window :id "win" :title "xedit — xtcw" :width 1000 :height 720
  (app-window :id "app" :windowMargin 8 :rowGap 6
              :gridx 0 :gridy 0 :weightx 1 :weighty 1 :fill 3
    (menu-bar :id "menubar" :slot "menu" :barHeight 28
      (menu-button :id "m_file" :label "File" :buttonWidth 64 :buttonHeight 28
        (popup-menu :id "m_file_popup"
          (button :id "mi_new" :label "New" :callback "LUA(cb_new)")
          (button :id "mi_open" :label "Open…" :callback "LUA(cb_open)")
          (button :id "mi_save" :label "Save" :callback "LUA(cb_save)")
          (button :id "mi_save_as" :label "Save As…" :callback "LUA(cb_save_as)")
          (button :id "mi_quit" :label "Quit" :callback "LUA(cb_quit)")))
      (menu-button :id "m_edit" :label "Edit" :buttonWidth 64 :buttonHeight 28
        (popup-menu :id "m_edit_popup"
          (button :id "mi_undo" :label "Undo" :callback "LUA(cb_undo)")
          (button :id "mi_redo" :label "Redo" :callback "LUA(cb_redo)")
          (button :id "mi_cut" :label "Cut" :callback "LUA(cb_cut)")
          (button :id "mi_copy" :label "Copy" :callback "LUA(cb_copy)")
          (button :id "mi_paste" :label "Paste" :callback "LUA(cb_paste)")
          (button :id "mi_select_all" :label "Select All" :callback "LUA(cb_select_all)")))
      (menu-button :id "m_search" :label "Search" :buttonWidth 76 :buttonHeight 28
        (popup-menu :id "m_search_popup"
          (button :id "mi_find" :label "Find…" :callback "LUA(cb_find)")
          (button :id "mi_find_next" :label "Find Next" :callback "LUA(cb_find_next)")
          (button :id "mi_replace" :label "Replace…" :callback "LUA(cb_replace)")))
      (menu-button :id "m_help" :label "Help" :buttonWidth 64 :buttonHeight 28
        (popup-menu :id "m_help_popup"
          (button :id "mi_about" :label "About" :callback "LUA(cb_about)"))))

    (tool-bar :id "toolbar" :slot "toolbar" :toolbarHeight 42
              :itemGap 6 :toolbarPadding 4
      (button :id "tb_new" :label "New" :tooltip "New file" :callback "LUA(cb_new)")
      (file-selector :id "fs" :label "Open…" :pattern "*" :directory "."
                     :tooltip "Open a text file" :callback "LUA(on_open_selected)")
      (button :id "tb_save" :label "Save" :tooltip "Save file" :callback "LUA(cb_save)")
      (button :id "tb_undo" :label "Undo" :tooltip "Undo" :callback "LUA(cb_undo)")
      (button :id "tb_redo" :label "Redo" :tooltip "Redo" :callback "LUA(cb_redo)")
      (button :id "tb_find" :label "Find" :tooltip "Find text" :callback "LUA(cb_find)"))

    (grid :id "content" :slot "content" :weightx 1 :weighty 1 :fill 3
      (KaroEd :id "ed" :gridx 0 :gridy 0 :weightx 1 :weighty 1 :fill 3
              :xftFont "Monospace-14"
              :auto_resize 1
              :callback "LUA(on_editor_changed)"))

    (status-bar :id "status" :slot "status" :message "Ready"
                :itemGap 8 :barPadding 6)
  )
)
]]

local ok, err = lui.run(ui)
if not ok then error("xedit: " .. tostring(err)) end

ed = gui.get_widget("ed")
saved_text = current_text()
refresh_status()

window_close_register(function()
    cb_quit()
    return false
end)

-- Poll the text resource to detect typing. This is deliberately simple for the
-- MVP; a changeCount/changed callback in Wbravo is a future improvement.
local function poll_dirty_state()
    local dirty = is_dirty()
    if dirty ~= last_dirty then
        last_dirty = dirty
        refresh_status()
    end
    xtapptimeout(500, poll_dirty_state)
end
xtapptimeout(500, poll_dirty_state)

local initial = os.getenv("XEDIT_FILE")
if initial and initial ~= "" then
    do_open(initial, { silent = true })
end

-- ---------------------------------------------------------------- smoke mode

local smoke = os.getenv("XEDIT_SMOKE")
if smoke and smoke ~= "" then
    local log_path = os.getenv("XEDIT_SMOKE_LOG")
    local log = {}
    local function logf(fmt, ...)
        log[#log + 1] = string.format(fmt, ...)
    end
    local function escaped(s)
        return (s:gsub("\n", "\\n"))
    end

    xtapptimeout(400, function()
        if initial and initial ~= "" then
            logf("open=%s", escaped(current_text()))
        end

        set_editor_text("hello xedit\nsecond line\n")
        saved_text = ""
        logf("start=%s", escaped(current_text()))

        xtaction(ed, "set_caret", 0, 0)
        insert_editor_text("X")
        logf("insert=%s", escaped(current_text()))

        xtaction(ed, "undo")
        logf("undo=%s", escaped(current_text()))

        xtaction(ed, "redo")
        logf("redo=%s", escaped(current_text()))

        local found = find_next_text("second", false, 1)
        logf("find=%s", found and "yes" or "no")

        search_start = 1
        local text = current_text()
        local s, e = util.find_plain(text, "second", search_start, false)
        if s then
            select_byte_range(text, s, e)
            insert_editor_text("2nd")
        end
        logf("replace=%s", escaped(current_text()))

        local saved = do_save(smoke)
        logf("save=%s", saved and "yes" or "no")
        logf("final=%s", escaped(current_text()))

        if log_path and log_path ~= "" then
            local f = io.open(log_path, "w")
            if f then
                f:write(table.concat(log, "\n") .. "\n")
                f:close()
            end
        end

        graceful_shutdown()
    end)
end
