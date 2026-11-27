-- NOTE: the files of this folder are joined in file name order and run as ONE chunk, "engine/bridge" (src/runtime/lua_scripts.h).
-- A 'local' declared in one file is visible in the files after it (and counts toward the chunk's limit of 200 locals); a global is a global of the whole game.
-- Name a new local so that it does not hide one of an earlier file.
--
-- Engine globals the port provides, part 1 of 6: The platform defines (PC, WINDOWS ...), the print aliases, auto-created tables and package.preload stubs for native modules, timing stubs.
-- (the files of this folder are joined and run as one chunk, "engine/bridge": they share their local variables)

-- Global Platform & Environment Defines
FINAL = true
RELEASE = true
PC = true
WINDOWS = true
GEEA = true
DIRECT3D = true
DEVICE = "PC"
OS = "Windows"
PLATFORM = "PC"

DEFINES = DEFINES or {}
DEFINES.FINAL = true
DEFINES.RELEASE = true
DEFINES.PC = true
DEFINES.WINDOWS = true
DEFINES.GEEA = true

package.spark2projects = {
    "extracted_PoPRunner",
    "extracted_Spark2Projects_loose",
    "extracted_Spark2Engine",
    loaded = {}
}

local function make_auto_table(name)
    local t = {}
    local mt = {
        __index = function(tbl, key)
            local sub = make_auto_table((name or "") .. "." .. tostring(key))
            rawset(tbl, key, sub)
            return sub
        end,
        __call = function(tbl, ...)
            return 0
        end,
        __tostring = function()
            return name or "auto_table"
        end
    }
    return setmetatable(t, mt)
end

Spartikles = make_auto_table("Spartikles")

-- package.preload auto-stubbing for native modules (e.g. LuaSpark2, LuaHttp, etc.)
setmetatable(package.preload, {
    __index = function(t, k)
        if k:sub(1, 3) == "Lua" then
            return function()
                local name = k:sub(4)
                if not rawget(_G, name) then
                    local auto_tbl = make_auto_table(name)
                    rawset(_G, name, auto_tbl)
                end
                return rawget(_G, name) or {}
            end
        end
        return nil
    end
})

function GetLuaConfiguration()
    return "RELEASE"
end

_Print = print
_PrintLine = print
_PrintDebug = print
_PrintWarning = print
_PrintError = print
Print = print
PrintLine = print
PrintDebug = print
PrintWarning = print
PrintError = print

__STRICT = false

-- Timing stubs
local start_clock = os.clock()
function GetTime() return os.clock() - start_clock end
function GetTimeInMilliSeconds() return math.floor((os.clock() - start_clock) * 1000) end
function GetTimeInMicroSeconds() return math.floor((os.clock() - start_clock) * 1000000) end
function GetTimeFromStart() return os.clock() - start_clock end

