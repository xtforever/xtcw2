-- Shared bootstrap for the mp3player apps: resolve the repository root,
-- extend package.path/cpath and load config.lua with the optional
-- MP3PLAYER_CONFIG override.

local M = {}

function M.init(opts)
    opts = opts or {}
    local root = os.getenv("MP3PLAYER_ROOT")
    if not root or root == "" then root = opts.root or "." end

    package.path = root .. "/apps/mp3player/?.lua;" .. package.path
    package.cpath = root .. "/apps/mp3player/c/?.so;" .. package.cpath

    local cfg = require("config")
    local cfg_path = os.getenv("MP3PLAYER_CONFIG")
    if cfg_path and cfg_path ~= "" then
        local chunk, err = loadfile(cfg_path)
        if not chunk then
            error("mp3player: cannot load config " .. cfg_path .. ": " .. tostring(err))
        end
        local user = chunk()
        if type(user) == "table" then
            for k, v in pairs(user) do cfg[k] = v end
        end
    end

    return { root = root, cfg = cfg, cfg_path = cfg_path }
end

return M
