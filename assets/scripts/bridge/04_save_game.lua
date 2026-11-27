-- Engine globals the port provides, part 4 of 6: LuaSave_*: the save-game database, persisted through __Save_Read / __Save_Write (copy, serialise, load, flush).
-- (the files of this folder are joined and run as one chunk, "engine/bridge": they share their local variables)
-- ---------------------------------------------------------------------------
-- LuaSave_*: the save-game database.
-- Everything lives in g_save_storage ("group/item" -> table) and is persisted as one Lua source
-- file through __Save_Read / __Save_Write (src/runtime/save_store.cpp).  Tables are copied on
-- save and on load, like the native implementation did.
-- ---------------------------------------------------------------------------
local g_save_storage = {}
local g_save_loaded = false
local g_save_dirty = false
local g_save_timer = 0
local SAVE_FLUSH_DELAY = 1.0
local SAVE_VERSION = 1

local function save_copy(v, depth)
    if type(v) ~= "table" then
        local t = type(v)
        if t == "number" or t == "string" or t == "boolean" then return v end
        return nil
    end
    depth = depth or 0
    if depth > 32 then return nil end
    local out = {}
    for k, val in pairs(v) do
        local kt = type(k)
        if kt == "string" or kt == "number" then
            local c = save_copy(val, depth + 1)
            if c ~= nil then out[k] = c end
        end
    end
    return out
end

local function save_serialize(v, out, depth)
    local t = type(v)
    if t == "number" then
        if v ~= v then out[#out + 1] = "(0/0)"
        elseif v == math.huge then out[#out + 1] = "math.huge"
        elseif v == -math.huge then out[#out + 1] = "(-math.huge)"
        else out[#out + 1] = string.format("%.17g", v) end
    elseif t == "boolean" then
        out[#out + 1] = v and "true" or "false"
    elseif t == "string" then
        out[#out + 1] = string.format("%q", v)
    elseif t == "table" then
        out[#out + 1] = "{"
        for k, val in pairs(v) do
            local kt, vt = type(k), type(val)
            if (kt == "string" or kt == "number") and (vt == "number" or vt == "string" or vt == "boolean" or vt == "table") then
                out[#out + 1] = "["
                save_serialize(k, out, depth + 1)
                out[#out + 1] = "]="
                save_serialize(val, out, depth + 1)
                out[#out + 1] = ","
            end
        end
        out[#out + 1] = "}"
    else
        out[#out + 1] = "nil"
    end
end

local function save_load_file()
    if g_save_loaded then return end
    g_save_loaded = true
    if not (__Save_Enabled and __Save_Enabled()) then return end
    local text = __Save_Read()
    if not text then return end
    local fn = orig_loadstring(text, "=save")
    local ok, res = false, nil
    if fn then
        setfenv(fn, { math = math })
        ok, res = pcall(fn)
    end
    if ok and type(res) == "table" and type(res.data) == "table" then
        for k, v in pairs(res.data) do
            if type(k) == "string" and type(v) == "table" then g_save_storage[k] = v end
        end
        print("[SAVE] Loaded profile (" .. tostring(res.version) .. ")")
    else
        __Save_Quarantine()
    end
end

function __Save_Flush()
    if not g_save_dirty then return end
    g_save_dirty = false
    g_save_timer = 0
    if not (__Save_Enabled and __Save_Enabled()) then return end
    local out = { "return {version=", tostring(SAVE_VERSION), ",data=" }
    save_serialize(g_save_storage, out, 0)
    out[#out + 1] = "}\n"
    if not __Save_Write(table.concat(out)) then
        print("[SAVE] WARNING: could not write the profile")
        g_save_dirty = true
    end
end

function __Save_Tick(dt)
    if g_save_dirty then
        g_save_timer = g_save_timer + (dt or 0)
        if g_save_timer >= SAVE_FLUSH_DELAY then __Save_Flush() end
    end
end

local function save_key(...)
    local args = {...}
    local groupName, itemName
    if #args >= 3 then
        groupName, itemName = args[2], args[3]
    elseif #args == 2 then
        groupName, itemName = args[1], args[2]
    elseif #args == 1 then
        itemName = args[1]
    end
    return tostring(groupName or "default") .. "/" .. tostring(itemName or "data")
end

function LuaSave_Initialize(...)
    save_load_file()
    return true
end

function LuaSave_SaveTable(...)
    save_load_file()
    local args = {...}
    local tbl = args[#args]
    local key = save_key(...)
    g_save_storage[key] = save_copy(tbl) or {}
    g_save_dirty = true
    return true
end

function LuaSave_LoadTable(...)
    save_load_file()
    local key = save_key(...)
    local group, item = key:match("^(.-)/(.*)$")
    -- UnlockAllSkins (docs/MODS.md): every weapon is owned from the start, so BLADE MASTER (own weapons), which is only given
    -- when one is bought, shows as complete with its reward collected.  The save itself is left as it is.
    if rawget(_G, "__ModUnlockAllSkins") and group == "Achievement" then
        if item == "AchievementBladeMaster" then
            local rules = AchievementRuleSet and AchievementRuleSet.RuleSets
            for _, rule in ipairs(rules or {}) do
                if rule.AchievementID == "BladeMaster" then
                    return { AchievementID = "BladeMaster", CompletedPAN = rule.PAN, IsComplete = true, RewardValue = rule.Reward }
                end
            end
        elseif item == "AchievementRewardClaimedBladeMaster" then
            return { RewardClaimed = true }
        end
    end
    if g_save_storage[key] ~= nil then
        return save_copy(g_save_storage[key])
    end
    if group == "StoreParameters" and item == "Values" then
        return { StoreTable = {} }
    end
    if group == "Game" and item == "PlayerData" and not (__Save_Enabled and __Save_Enabled()) then
        -- development mode (--no-save): skip the first-run intro and tutorial
        return { IntroCinematicPlayed = not rawget(_G, "__ForceIntro"), TutorialCompleted = true }
    end
    return nil
end

function LuaSave_DeleteTable(...)
    save_load_file()
    g_save_storage[save_key(...)] = nil
    g_save_dirty = true
    return true
end

IsModelSandbox = false
VFX_LOW_END = 0
VFX_HIGH_END = 1
VFXList = {}
DeviceScores = {}
GPUScores = {}

local loaders = {
    "Collada", "Exr", "Format", "Geom", "Jpg", "JSM", "JSG", "JSS",
    "Obj", "Ogg", "Png", "Tga", "Wave"
}
for _, name in ipairs(loaders) do
    _G["Create" .. name .. "Loader"] = function() end
    _G["Destroy" .. name .. "Loader"] = function() end
    _G["Create" .. name .. "Saver"] = function() end
    _G["Destroy" .. name .. "Saver"] = function() end
end
BinarizedGeometryParser_EncodeGeom = function() end
EncodeJpg = function() end
EncodePng = function() end

local module_inits = {
    "ExtendedStorage", "_HashLib", "_Http", "_Save"
}
for _, mod in ipairs(module_inits) do
    _G["ModuleInit_" .. mod] = function() end
    _G["ModuleDeInit_" .. mod] = function() end
end


