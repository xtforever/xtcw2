-- Program catalog for the desktop.
--
-- The t1.sh demo registry is the source of truth for the legacy demos; this
-- module parses its DEMOS array at runtime and adds the in-process apps.
local M = {}

local overrides = {
    filechooser = {
        kind = 'app',
        title = 'File Chooser',
        desc = 'Desktop-owned file chooser via RPC + Wbravo text import',
    },
    cookbook = {
        kind = 'demo',
        file = 'cookbook/app/main.lua',
        title = 'Cookbook',
        desc = 'LUI reference app (in-process; uses the desktop theme)',
    },
}

local function kind_for(key)
    if overrides[key] and overrides[key].kind then return overrides[key].kind end
    if key == 'cookbook' then return 'cookbook' end
    if key == 'native' then return 'native' end
    return 'demo'
end

function M.load(root)
    local entries = {
        { key = 'clock', title = 'Clock', desc = 'Digital clock (in-process app)', kind = 'app' },
        { key = 'notes', title = 'Notes', desc = 'Notes app (in-process app)', kind = 'app' },
    }

    local f = io.open(root .. '/t1.sh', 'r')
    if not f then
        print('desktop: cannot read ' .. root .. '/t1.sh; showing built-in apps only')
        return entries
    end

    local in_demos = false
    for line in f:lines() do
        if line:match('^DEMOS=%(') then
            in_demos = true
        elseif in_demos and line:match('^%)') then
            break
        elseif in_demos then
            local key, title, desc = line:match('^%s*"([^|]+)|([^|]+)|([^"]*)"')
            if key then
                local ov = overrides[key] or {}
                entries[#entries + 1] = {
                    key = key,
                    title = ov.title or title,
                    desc = ov.desc or desc,
                    kind = ov.kind or kind_for(key),
                    file = ov.file,
                }
            end
        end
    end
    f:close()
    return entries
end

function M.command(entry, root)
    if entry.kind == 'demo' then
        return './commander_runner -Luafile ../demos/demo_' .. entry.key .. '.lua',
               root .. '/commander'
    end
    if entry.kind == 'cookbook' then
        return './commander_runner -Luafile ../cookbook/app/main.lua'
               .. ' -themeFile ../cookbook/themes/cookbook.hdf -theme default',
               root .. '/commander'
    end
    if entry.kind == 'native' then
        return "make -C '" .. root .. "/experimental/test_gridbox' >/dev/null"
               .. " && exec ./test_gridbox -keep",
               root .. '/experimental/test_gridbox'
    end
    return nil, nil
end

return M
