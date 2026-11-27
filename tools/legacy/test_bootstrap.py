import os
import sys
import ctypes

# Setup DLL directory and load Lua 5.1 x64
dll_dir = os.path.abspath('.')
os.add_dll_directory(dll_dir)
dll_path = os.path.join(dll_dir, 'lua51_puc.dll')
lua = ctypes.CDLL(dll_path)

lua.luaL_newstate.restype = ctypes.c_void_p
lua.luaL_openlibs.argtypes = [ctypes.c_void_p]
lua.luaL_loadstring.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
lua.luaL_loadstring.restype = ctypes.c_int
lua.lua_pcall.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int]
lua.lua_pcall.restype = ctypes.c_int
lua.lua_tolstring.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_void_p]
lua.lua_tolstring.restype = ctypes.c_char_p
lua.lua_close.argtypes = [ctypes.c_void_p]

L = lua.luaL_newstate()
lua.luaL_openlibs(L)

def do_string(code_str):
    code_bytes = code_str.encode('utf-8')
    status = lua.luaL_loadstring(L, code_bytes)
    if status != 0:
        err = lua.lua_tolstring(L, -1, None).decode('utf-8', errors='ignore')
        print('Lua Compile Error:', err)
        return False
    status = lua.lua_pcall(L, 0, 0, 0)
    if status != 0:
        err = lua.lua_tolstring(L, -1, None).decode('utf-8', errors='ignore')
        print('Lua Runtime Error:', err)
        return False
    return True

print('=== 1. Initializing Host with Virtual Filesystem & Stubs ===')

setup_script = '''
PLATFORM = "PC"

VFS_SEARCH_PATHS = {
    "",
    "extracted_Spark2Engine/",
    "extracted_PoPRunner/",
    "extracted_Spark2Projects_loose/",
}

function VFS_Resolve(path)
    if not path or type(path) ~= "string" then return path end
    path = path:gsub("\\\\", "/")
    
    local rel_pop = path:match("^PoPRunner/(.*)")
    local rel_eng = path:match("^Spark2Engine/(.*)")
    local rel_proj = path:match("^Spark2Projects/(.*)")

    for _, prefix in ipairs(VFS_SEARCH_PATHS) do
        local test_path = prefix .. path
        local f = io.open(test_path, "r")
        if f then f:close() return test_path end

        if rel_pop then
            test_path = prefix .. rel_pop
            f = io.open(test_path, "r")
            if f then f:close() return test_path end
        end
        if rel_eng then
            test_path = prefix .. rel_eng
            f = io.open(test_path, "r")
            if f then f:close() return test_path end
        end
        if rel_proj then
            test_path = prefix .. rel_proj
            f = io.open(test_path, "r")
            if f then f:close() return test_path end
        end
    end
    if Host_FindFile then
        local found = Host_FindFile(path)
        if found and found ~= "" then
            local f = io.open(found, "r")
            if f then f:close() return found end
        end
    end
    return path
end

package.path = "extracted_Spark2Engine/?.lua;" ..
               "extracted_Spark2Engine/?/init.lua;" ..
               "extracted_Spark2Projects_loose/?.lua;" ..
               "extracted_Spark2Projects_loose/?/init.lua;" ..
               "extracted_PoPRunner/?.lua;" ..
               package.path

package.spark2projects = {
    "extracted_PoPRunner",
    "extracted_Spark2Projects_loose",
    "extracted_Spark2Engine",
    loaded = {}
}

setmetatable(package.preload, {
    __index = function(t, k)
        if k:sub(1, 3) == "Lua" then
            return function()
                print("[HOST] Auto-stubbed binding loaded: " .. tostring(k))
                local name = k:sub(4)
                if not rawget(_G, name) then
                    local auto_tbl = setmetatable({}, {
                        __index = function(tbl, key)
                            tbl[key] = key
                            return key
                        end
                    })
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

function Debug(message, ...)
    local ok, res = pcall(string.format, tostring(message or ""), ...)
    local str = ok and res or tostring(message)
    print("[DEBUG] " .. str)
end

function Traceback(message, ...)
    local ok, res = pcall(string.format, tostring(message or ""), ...)
    local str = ok and res or tostring(message)
    print("[TRACEBACK] " .. str .. "\\n" .. debug.traceback())
end

-- Preprocessor for Lua files
local DEFINES = { PC = true, WINDOWS = true, RELEASE = true, FINAL = true }

function PreprocessScript(content)
    local lines = {}
    local stack = { true }
    
    for line in content:gmatch("([^\\r\\n]*)[\\r\\n]?") do
        local directive, syms = line:match("^%s*#(ifn?def)%s+(.*)")
        if directive then
            local any_match = false
            for sym in syms:gmatch("[%w_]+") do
                if DEFINES[sym] then
                    any_match = true
                    break
                end
            end
            local cond = any_match
            if directive == "ifndef" then
                cond = not any_match
            end
            table.insert(stack, stack[#stack] and cond)
        elseif line:match("^%s*#else") then
            if #stack > 1 then
                local prev = stack[#stack - 1]
                local cur = stack[#stack]
                stack[#stack] = prev and not cur
            end
        elseif line:match("^%s*#endif") then
            if #stack > 1 then
                table.remove(stack)
            end
        else
            if stack[#stack] then
                table.insert(lines, line)
            else
                table.insert(lines, "-- [PREPROCESSED OUT] " .. line)
            end
        end
    end
    return table.concat(lines, "\\n")
end

-- Hook dofile and loadfile to resolve VFS and run preprocessor
local orig_loadfile = loadfile
function loadfile(filename)
    local resolved = VFS_Resolve(filename)
    print(string.format("[LOADFILE] %s -> %s", tostring(filename), tostring(resolved)))
    if resolved:match("%.lua$") then
        local luac_path = resolved:gsub("%.lua$", ".luac64")
        local f_luac = io.open(luac_path, "rb")
        if f_luac then
            local bc = f_luac:read("*a")
            f_luac:close()
            print(string.format("[TRY_LUAC] Found luac64: %s (size=%d, magic=%q)", luac_path, #bc, bc:sub(1, 4)))
            if bc and bc:sub(1, 4) == string.char(27) .. "Lua" then
                print(string.format("[LOADFILE] Loaded authentic 64-bit bytecode from %s", luac_path))
                return loadstring(bc, "@" .. resolved)
            end
        end
    end
    local f, err = io.open(resolved, "r")
    if not f then return nil, err end
    local content = f:read("*a")
    f:close()
    local preprocessed = PreprocessScript(content)
    return loadstring(preprocessed, "@" .. resolved)
end

function dofile(filename)
    local fn, err = loadfile(filename)
    if not fn then error(err) end
    return fn()
end

-- Hook package.loaders[2] (standard Lua file loader)
local orig_loader2 = package.loaders[2]
package.loaders[2] = function(name)
    local path
    for template in package.path:gmatch("[^;]+") do
        local test_path = template:gsub("%?", (name:gsub("%.", "/")))
        test_path = VFS_Resolve(test_path)
        local f = io.open(test_path, "r")
        if f then
            f:close()
            path = test_path
            break
        end
    end
    if path then
        local fn, err = loadfile(path)
        if fn then return fn end
        return err
    end
    return "no file in package.path"
end

-- Host stubs
function LogMessage(msg, cat)
    print(string.format("[LOG][%s] %s", tostring(cat), tostring(msg)))
end

function LogWarning(msg, cat)
    print(string.format("[WARN][%s] %s", tostring(cat), tostring(msg)))
end

function LogError(msg, cat)
    print(string.format("[ERROR][%s] %s\\n%s", tostring(cat), tostring(msg), debug.traceback()))
end

function LogAssert(cond, msg, cat)
    if not cond then
        if tostring(msg):find("IsLoaded") then
            print("[DEBUG ASSERT] " .. tostring(msg))
            print("ModuleDefMap matching keys:")
            for k, _ in pairs(ModuleDefMap) do
                if tostring(k):find("Framework") then
                    print("  MAP KEY: " .. tostring(k))
                end
            end
        end
        LogError("ASSERT FAILED: " .. tostring(msg), cat)
        error("ASSERT: " .. tostring(msg))
    end
end

function LogDeprecated(msg, cat)
    print(string.format("[DEPRECATED][%s] %s", tostring(cat), tostring(msg)))
end

function LuaSpark2_GetVersion() return "2.0.5" end
function LuaSpark2_GetRevId() return "23498" end
function LuaSpark2_CheckOverflows() end
function LuaSpark2_ReportLeaks() end
function LuaSpark2_StartRaster(a, b, c) end
function LuaSpark2_StopRaster(a, b, c) end
function LuaSpark2_SetProfilingString(a, b, c) end
function LuaSpark2_RetrieveLogs() return {} end
function LuaSpark2_PrintLog(msg) print("[LUA_LOG] " .. tostring(msg)) end
function LuaSpark2_SetRasterSystemType(t) end
function LuaSpark2_StartServer() end
function LuaSpark2_StopServer() end
function LuaSpark2_SaveRasterInfo(p) end
function LuaSpark2_EnableRasterSystem(e) end

function LuaSpark2_OnEntryInit()
    print("[HOST] LuaSpark2_OnEntryInit called")
end

function LuaSpark2_OnCreateStart()
    print("[HOST] LuaSpark2_OnCreateStart called")
end

function LuaSpark2_OnCreateEnd()
    print("[HOST] LuaSpark2_OnCreateEnd called")
end

function LuaSpark2_OnUpdateStart()
end

function LuaSpark2_OnUpdateEnd()
end

function LuaSpark2_OnDestroyStart()
end

function LuaSpark2_OnDestroyEnd()
end

-- Complete Math types & metatables
local Vector2_mt = {}
Vector2_mt.__index = Vector2_mt
function Vector2_mt.__add(a, b)
    if type(a) == "number" then return Vector2(a + b.x, a + b.y)
    elseif type(b) == "number" then return Vector2(a.x + b, a.y + b)
    else return Vector2(a.x + b.x, a.y + b.y) end
end
function Vector2_mt.__sub(a, b)
    if type(a) == "number" then return Vector2(a - b.x, a - b.y)
    elseif type(b) == "number" then return Vector2(a.x - b, a.y - b)
    else return Vector2(a.x - b.x, a.y - b.y) end
end
function Vector2_mt.__unm(a) return Vector2(-a.x, -a.y) end
function Vector2_mt.__mul(a, b)
    if type(a) == "number" then return Vector2(a * b.x, a * b.y)
    elseif type(b) == "number" then return Vector2(a.x * b, a.y * b)
    else return Vector2(a.x * b.x, a.y * b.y) end
end
function Vector2_mt.__div(a, b)
    if type(a) == "number" then return Vector2(a / b.x, a / b.y)
    elseif type(b) == "number" then return Vector2(a.x / b, a.y / b)
    else return Vector2(a.x / b.x, a.y / b.y) end
end
function Vector2_mt:Length() return math.sqrt(self.x * self.x + self.y * self.y) end
function Vector2_mt:Normalize() local l = self:Length(); if l > 0 then self.x = self.x / l; self.y = self.y / l end return self end
function Vector2_mt:Normalized() local l = self:Length(); if l > 0 then return Vector2(self.x / l, self.y / l) else return Vector2(0, 0) end end
function Vector2(x, y)
    local v = { x = x or 0, y = y or 0 }
    v[1] = v.x; v[2] = v.y
    return setmetatable(v, Vector2_mt)
end

local Vector3_mt = {}
Vector3_mt.__index = Vector3_mt
function Vector3_mt.__add(a, b)
    if type(a) == "number" then return Vector3(a + b.x, a + b.y, a + b.z)
    elseif type(b) == "number" then return Vector3(a.x + b, a.y + b, a.z + b)
    else return Vector3(a.x + b.x, a.y + b.y, a.z + b.z) end
end
function Vector3_mt.__sub(a, b)
    if type(a) == "number" then return Vector3(a - b.x, a - b.y, a - b.z)
    elseif type(b) == "number" then return Vector3(a.x - b, a.y - b, a.z - b)
    else return Vector3(a.x - b.x, a.y - b.y, a.z - b.z) end
end
function Vector3_mt.__unm(a) return Vector3(-a.x, -a.y, -a.z) end
function Vector3_mt.__mul(a, b)
    if type(a) == "number" then return Vector3(a * b.x, a * b.y, a * b.z)
    elseif type(b) == "number" then return Vector3(a.x * b, a.y * b, a.z * b)
    else return Vector3(a.x * b.x, a.y * b.y, a.z * b.z) end
end
function Vector3_mt.__div(a, b)
    if type(a) == "number" then return Vector3(a / b.x, a / b.y, a / b.z)
    elseif type(b) == "number" then return Vector3(a.x / b, a.y / b, a.z / b)
    else return Vector3(a.x / b.x, a.y / b.y, a.z / b.z) end
end
function Vector3_mt:Length() return math.sqrt(self.x * self.x + self.y * self.y + self.z * self.z) end
function Vector3_mt:Normalize() local l = self:Length(); if l > 0 then self.x = self.x / l; self.y = self.y / l; self.z = self.z / l end return self end
function Vector3_mt:Normalized() local l = self:Length(); if l > 0 then return Vector3(self.x / l, self.y / l, self.z / l) else return Vector3(0, 0, 0) end end
function Vector3_mt:Dot(b) return self.x * b.x + self.y * b.y + self.z * b.z end
function Vector3_mt:Cross(b) return Vector3(self.y * b.z - self.z * b.y, self.z * b.x - self.x * b.z, self.x * b.y - self.y * b.x) end
function Vector3(x, y, z)
    local v = { x = x or 0, y = y or 0, z = z or 0 }
    v[1] = v.x; v[2] = v.y; v[3] = v.z
    return setmetatable(v, Vector3_mt)
end

local Vector4_mt = {}
Vector4_mt.__index = Vector4_mt
function Vector4(x, y, z, w)
    local v = { x = x or 0, y = y or 0, z = z or 0, w = w or 0 }
    v[1] = v.x; v[2] = v.y; v[3] = v.z; v[4] = v.w
    return setmetatable(v, Vector4_mt)
end

local Quaternion_mt = {}
Quaternion_mt.__index = Quaternion_mt
function Quaternion_mt.__mul(a, b)
    if type(b) == "table" and b.z and not b.w then
        return b
    else
        return Quaternion(
            (a.w or 1)*(b.x or 0) + (a.x or 0)*(b.w or 1) + (a.y or 0)*(b.z or 0) - (a.z or 0)*(b.y or 0),
            (a.w or 1)*(b.y or 0) - (a.x or 0)*(b.z or 0) + (a.y or 0)*(b.w or 1) + (a.z or 0)*(b.x or 0),
            (a.w or 1)*(b.z or 0) + (a.x or 0)*(b.y or 0) - (a.y or 0)*(b.x or 0) + (a.z or 0)*(b.w or 1),
            (a.w or 1)*(b.w or 1) - (a.x or 0)*(b.x or 0) - (a.y or 0)*(b.y or 0) - (a.z or 0)*(b.z or 0)
        )
    end
end
function Quaternion_mt:GetXAxis() return Vector3(1 - 2*(self.y*self.y + self.z*self.z), 2*(self.x*self.y + self.w*self.z), 2*(self.x*self.z - self.w*self.y)) end
function Quaternion_mt:GetYAxis() return Vector3(2*(self.x*self.y - self.w*self.z), 1 - 2*(self.x*self.x + self.z*self.z), 2*(self.y*self.z + self.w*self.x)) end
function Quaternion_mt:GetZAxis() return Vector3(2*(self.x*self.z + self.w*self.y), 2*(self.y*self.z - self.w*self.x), 1 - 2*(self.x*self.x + self.y*self.y)) end
function Quaternion_mt:Inverse() return Quaternion(-self.x, -self.y, -self.z, self.w) end
function Quaternion_mt:Slerp(other, t) return self end
function Quaternion_mt:Normalize() return self end
function Quaternion(x, y, z, w)
    return setmetatable({ x = x or 0, y = y or 0, z = z or 0, w = w or 1 }, Quaternion_mt)
end

function Quaternion_FromAngleAxis(angle, axis)
    local half = angle * 0.5
    local s = math.sin(half)
    return Quaternion(axis.x * s, axis.y * s, axis.z * s, math.cos(half))
end
function Quaternion_FromYawPitchRoll(yaw, pitch, roll) return Quaternion(0, 0, 0, 1) end
function Quaternion_FromAxesYZ(y, z) return Quaternion(0, 0, 0, 1) end
function Quaternion_FromAxesZY(z, y) return Quaternion(0, 0, 0, 1) end
function Quaternion_FromAxes(x, y, z) return Quaternion(0, 0, 0, 1) end
function Quaternion_ShortestArcRotation(v1, v2) return Quaternion(0, 0, 0, 1) end

local Matrix_mt = {}
Matrix_mt.__index = Matrix_mt
function Matrix_mt.__mul(a, b)
    if type(b) == "table" and b.z ~= nil then return b end
    return Matrix()
end
function Matrix_mt:Orientation() return Quaternion_Identity end
function Matrix_mt:Position() return Vector3(0, 0, 0) end
function Matrix_mt:Scale() return Vector3(1, 1, 1) end
function Matrix_mt:Inverse() return Matrix() end
function Matrix_mt:GetPosition() return Vector3(0, 0, 0) end
function Matrix_mt:GetOrientation() return Quaternion_Identity end
function Matrix_mt:GetScale() return Vector3(1, 1, 1) end
Orientation = Quaternion
Orientation_Identity = Quaternion_Identity
function Matrix() return setmetatable({}, Matrix_mt) end
function Matrix_FromPosition(pos) return Matrix() end
function Matrix_FromOrientation(rot) return Matrix() end
function Matrix_FromScale(scale) return Matrix() end
function Matrix_FromPositionOrientationScale(pos, rot, scale) return Matrix() end
function Matrix_FromLookAt(eye, target, up) return Matrix() end
function Matrix_FromData(...) return Matrix() end

local Color_mt = {}
Color_mt.__index = Color_mt
function Color_mt.__add(a, b) return Color(a.r + b.r, a.g + b.g, a.b + b.b, a.a + b.a) end
function Color_mt.__sub(a, b) return Color(a.r - b.r, a.g - b.g, a.b - b.b, a.a - b.a) end
function Color_mt.__mul(a, b)
    if type(a) == "number" then return Color(b.r * a, b.g * a, b.b * a, b.a)
    elseif type(b) == "number" then return Color(a.r * b, a.g * b, a.b * b, a.a)
    else return Color(a.r * b.r, a.g * b.g, a.b * b.b, a.a * b.a) end
end
function Color_mt:SetA(a) return Color(self.r, self.g, self.b, a) end
function Color_mt:SetR(r) return Color(r, self.g, self.b, self.a) end
function Color_mt:SetG(g) return Color(self.r, g, self.b, self.a) end
function Color_mt:SetB(b) return Color(self.r, self.g, b, self.a) end
Color_mt.WithA = Color_mt.SetA
Color_mt.WithR = Color_mt.SetR
Color_mt.WithG = Color_mt.SetG
Color_mt.WithB = Color_mt.SetB

function Color(r, g, b, a)
    local c = { r = r or 1, g = g or 1, b = b or 1, a = a or 1 }
    c[1] = c.r; c[2] = c.g; c[3] = c.b; c[4] = c.a
    return setmetatable(c, Color_mt)
end

function Rect(x, y, w, h)
    return {x = x or 0, y = y or 0, w = w or 0, h = h or 0, __type = "Rect"}
end

STANDARD_MODE = "standard"
EDIT_MODE = "edit"

local function make_auto_table(name)
    local t = {}
    local mt = {
        __index = function(tbl, key)
            local sub = make_auto_table((name or "") .. "." .. tostring(key))
            tbl[key] = sub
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

-- Math constants
Pi = math.pi
HalfPi = math.pi * 0.5
TwoPi = math.pi * 2

Vector2_Zero = Vector2(0, 0)
Vector2_UnitX = Vector2(1, 0)
Vector2_UnitY = Vector2(0, 1)
Vector2_NegativeUnitX = Vector2(-1, 0)
Vector2_NegativeUnitY = Vector2(0, -1)
Vector2_UnitScale = Vector2(1, 1)

Vector3_Zero = Vector3(0, 0, 0)
Vector3_UnitX = Vector3(1, 0, 0)
Vector3_UnitY = Vector3(0, 1, 0)
Vector3_UnitZ = Vector3(0, 0, 1)
Vector3_NegativeUnitX = Vector3(-1, 0, 0)
Vector3_NegativeUnitY = Vector3(0, -1, 0)
Vector3_NegativeUnitZ = Vector3(0, 0, -1)
Vector3_UnitScale = Vector3(1, 1, 1)

Vector4_Zero = Vector4(0, 0, 0, 0)

Quaternion_Identity = Quaternion(0, 0, 0, 1)
Quaternion_Zero = Quaternion(0, 0, 0, 0)

Matrix_Identity = Matrix()
Matrix_Zero = Matrix()

Color_Black = Color(0, 0, 0, 1)
Color_White = Color(1, 1, 1, 1)
Color_Red = Color(1, 0, 0, 1)
Color_Green = Color(0, 1, 0, 1)
Color_Blue = Color(0, 0, 1, 1)
Color_Yellow = Color(1, 1, 0, 1)
Color_GoldenRod = Color(218/255, 165/255, 32/255, 1)
Color_Zero = Color(0, 0, 0, 0)

-- Math helpers
Min = math.min
Max = math.max
Clamp = function(v, min_v, max_v) return math.min(math.max(v, min_v), max_v) end
Floor = math.floor
Ceil = math.ceil
Abs = math.abs
Sqrt = math.sqrt
Sin = math.sin
Cos = math.cos
Tan = math.tan
Rad = math.rad
Deg = math.deg
DegToRad = function(d) return d * math.pi / 180.0 end
RadToDeg = function(r) return r * 180.0 / math.pi end
Lerp = function(a, b, t) return a + (b - a) * t end
Sign = function(v) if v > 0 then return 1 elseif v < 0 then return -1 else return 0 end end

TextureResources_DisableMipMapGeneration = function() end
TextureResources_EnableMipMapGeneration = function() end
TextureResources_GetTextureSize = function(name, t) return Vector2(640, 1136) end

-- Unicode string helpers (UString)
local function utf8_decode(str)
    str = tostring(str or "")
    local codes = {}
    local len = #str
    local i = 1
    while i <= len do
        local b1 = str:byte(i)
        if b1 < 128 then
            table.insert(codes, b1)
            i = i + 1
        elseif b1 < 224 then
            local b2 = str:byte(i + 1) or 0
            table.insert(codes, (b1 - 192) * 64 + (b2 - 128))
            i = i + 2
        elseif b1 < 240 then
            local b2 = str:byte(i + 1) or 0
            local b3 = str:byte(i + 2) or 0
            table.insert(codes, (b1 - 224) * 4096 + (b2 - 128) * 64 + (b3 - 128))
            i = i + 3
        else
            local b2 = str:byte(i + 1) or 0
            local b3 = str:byte(i + 2) or 0
            local b4 = str:byte(i + 3) or 0
            table.insert(codes, (b1 - 240) * 262144 + (b2 - 128) * 4096 + (b3 - 128) * 64 + (b4 - 128))
            i = i + 4
        end
    end
    return codes
end

local UString_mt = {}
UString_mt.__index = function(o, k)
    if type(k) == "number" then
        return o._codes[k] or 0
    elseif k == "length" or k == "Length" then
        return #o._codes
    elseif k == "str" or k == "_str" then
        return o._str
    end
    return rawget(o, k)
end
UString_mt.__tostring = function(o) return o._str end
UString_mt.__concat = function(a, b) return UString(tostring(a) .. tostring(b)) end
UString_mt.__eq = function(a, b) return tostring(a) == tostring(b) end

function UString(val)
    if type(val) == "table" and getmetatable(val) == UString_mt then return val end
    local s = tostring(val or "")
    return setmetatable({ _str = s, _codes = utf8_decode(s) }, UString_mt)
end

function ulen(ustr)
    if type(ustr) == "table" and ustr._codes then return #ustr._codes end
    return #utf8_decode(tostring(ustr or ""))
end

function usub(ustr, i, j)
    local s = tostring(ustr or "")
    return UString(s:sub(i, j))
end

function ugsub(ustr, pat, repl)
    local s = tostring(ustr or "")
    local p = tostring(pat or "")
    local r = tostring(repl or "")
    return UString(s:gsub(p, r))
end

-- Timing stubs
local start_clock = os.clock()
function GetTime() return os.clock() - start_clock end
function GetTimeInMilliSeconds() return math.floor((os.clock() - start_clock) * 1000) end
function GetTimeInMicroSeconds() return math.floor((os.clock() - start_clock) * 1000000) end
function GetTimeFromStart() return os.clock() - start_clock end

function GetDate()
    local d = os.date("*t")
    return {
        Year = d.year,
        Month = d.month,
        Day = d.day,
        Hour = d.hour,
        Minute = d.min,
        Second = d.sec,
        Milliseconds = math.floor((os.clock() % 1) * 1000),
        DayOfWeek = d.wday,
        DayOfYear = d.yday,
        IsDST = d.isdst,
    }
end

-- Resource & FileAccess Stubs
function ResourcesFileAccess_FileExists(path)
    local resolved = VFS_Resolve(path)
    local f = io.open(resolved, "r")
    if f then f:close() return true end
    return false
end

function ResourcesFileAccess_GetFileName(path)
    return path:match("([^/]+)$") or path
end

function ResourcesFileAccess_GetFiles(dir, ext, recursive)
    dir = dir:gsub("\\\\", "/")
    return Host_ListFiles(dir, ext, recursive)
end

function ResourcesFileAccess_GetFileExtensionsFromFilename(path)
    if not path or path == "" then return {} end
    local exts = {}
    local base = path:gsub("%.json$", ""):gsub("%.csv$", "")
    for _, ext in ipairs({"json", "csv"}) do
        local test_path = base .. "." .. ext
        local r = VFS_Resolve(test_path)
        local f = io.open(r, "r")
        if f then
            f:close()
            table.insert(exts, ext)
        end
    end
    if #exts == 0 then
        local ext = path:match("%.(%w+)$")
        if ext then table.insert(exts, ext) end
    end
    return exts
end

function JSONParser_ParseStringToLuaTable(content, needToBeOrdered)
    if not content or content == "" then return {} end
    if not rawget(_G, "json_decode") then
        pcall(function() require("_Http/JSON") end)
    end
    local decoder = rawget(_G, "json_decode") or (rawget(_G, "JSON") and JSON.decode)
    if decoder then
        local ok, res = pcall(decoder, content)
        if ok and res then return res end
    end
    return {}
end

function JSONParser_ParseToLuaTable(filename, needToBeOrdered)
    if type(filename) == "table" then
        if filename.FilePath then filename = filename.FilePath
        elseif filename.File then filename = filename.File
        elseif filename[1] and type(filename[1]) == "string" then filename = filename[1]
        else return filename end
    end
    if type(filename) ~= "string" or filename == "" then return {} end
    local resolved = VFS_Resolve(filename)
    local f = io.open(resolved, "r")
    if not f and not resolved:match("%.json$") then
        local test_json = VFS_Resolve(filename .. ".json")
        f = io.open(test_json, "r")
        if f then resolved = test_json end
    end
    if not f then
        print(string.format("[JSON] File not found: %s (resolved: %s)", tostring(filename), tostring(resolved)))
        return {}
    end
    local content = f:read("*a")
    f:close()
    local res = JSONParser_ParseStringToLuaTable(content, needToBeOrdered)
    if type(res) == "table" then
        local klist = {}
        for k, _ in pairs(res) do table.insert(klist, tostring(k)) end
        print(string.format("[JSON] Parsed %s: keys=[%s]", tostring(filename), table.concat(klist, ", ")))
    end
    return res
end

function JSONParser_LuaTableToString(tbl, pretty)
    if not rawget(_G, "json_encode") then
        pcall(function() require("_Http/JSON") end)
    end
    local encoder = rawget(_G, "json_encode") or (rawget(_G, "JSON") and JSON.encode)
    if encoder then
        local ok, res = pcall(encoder, tbl)
        if ok and res then return res end
    end
    return "{}"
end

function JSONParser_LuaTableToFile(tbl, filename, pretty)
    local s = JSONParser_LuaTableToString(tbl, pretty)
    local resolved = VFS_Resolve(filename)
    local f = io.open(resolved, "w")
    if f then
        f:write(s)
        f:close()
        return true
    end
    return false
end

function CSVParser_ParseToLuaTable(filename, sep, endline, quote)
    if type(filename) == "table" then
        if filename.FilePath then filename = filename.FilePath
        elseif filename.File then filename = filename.File
        elseif filename[1] and type(filename[1]) == "string" then filename = filename[1]
        else return filename end
    end
    if type(filename) ~= "string" or filename == "" then return {} end
    local resolved = VFS_Resolve(filename)
    local f = io.open(resolved, "r")
    if not f and not resolved:match("%.csv$") then
        local test_csv = VFS_Resolve(filename .. ".csv")
        f = io.open(test_csv, "r")
        if f then resolved = test_csv end
    end
    if not f then
        print(string.format("[CSV] File not found: %s (resolved: %s)", tostring(filename), tostring(resolved)))
        return {}
    end
    local res = {}
    local sep_map = {}
    if not sep or sep == "" then sep = ",;\t" end
    for i = 1, #sep do sep_map[sep:sub(i, i)] = true end
    local q_char = (quote and quote ~= "") and quote:sub(1, 1) or nil

    for line in f:lines() do
        line = line:gsub(string.char(13), "")
        if #line > 0 then
            local row = {}
            local cur = {}
            local in_quote = false
            local i = 1
            local len = #line
            while i <= len do
                local c = line:sub(i, i)
                if q_char and c == q_char then
                    in_quote = not in_quote
                elseif not in_quote and sep_map[c] then
                    table.insert(row, table.concat(cur))
                    cur = {}
                else
                    table.insert(cur, c)
                end
                i = i + 1
            end
            table.insert(row, table.concat(cur))
            if #row > 0 then
                if #res == 0 and #row[1] >= 3 and row[1]:byte(1) == 239 and row[1]:byte(2) == 187 and row[1]:byte(3) == 191 then
                    row[1] = row[1]:sub(4)
                end
                table.insert(res, row)
            end
        end
    end
    f:close()
    return res
end

function ResourcesLoading_RegisterFile(f) end
function ResourcesLoading_RegisterFolder(d) end
function ResourcesLoading_AddReference(f, rtype) end
function ResourcesLoading_RemoveReference(f, rtype) end
function ResourcesLoading_AddReferencesFromFolder(d) end
function ResourcesLoading_RemoveReferencesFromFolder(d) end
function ResourcesLoading_FlushLoadingQueues() end
function ResourcesLoading_GetResourceLoadingState(f) return 1 end
function ResourcesLoading_GetFolderLoadingState(d) return 1, 1 end
function ResourcesLoading_SetFileContent(f, c) end
function ResourcesLoading_AddReferencesFromFile(f, rtype, sync) end
function TextureResources_DisableMipMapGeneration() end
function ResourceManager_RegisterResourceTypeAlias(a, b) end
function AddDllDirectory(d) end
function UbiMobileAuth_Init() end
function UbiMobileAuth_DeInit() end

local _shader_materials = {}
function MaterialResources_GetShaderMaterial(name)
    if not name then return { {} } end
    if not _shader_materials[name] then
        _shader_materials[name] = { {}, Name = name }
    end
    return _shader_materials[name]
end

function MaterialResources_SetShaderMaterial(name, mat)
    if type(name) == "table" and not mat then
        return true
    end
    _shader_materials[name] = mat or { {} }
    return true
end

function MaterialResources_RemoveShaderMaterial(name)
    _shader_materials[name] = nil
    return true
end

function LuaSave_Initialize(...) return true end
function LuaSave_LoadTable(name) return nil end
function LuaSave_SaveTable(name, tbl) return true end
function LuaSave_DeleteTable(name) return true end

IsModelSandbox = false
VFX_LOW_END = 0
VFX_HIGH_END = 1
VFXList = {}
DeviceScores = {}
GPUScores = {}

-- Timer stubs
local sim_clock = 0
function Timer_Create()
    return { start = sim_clock, cur = sim_clock, prev = sim_clock }
end
function Timer_Destroy(t) end
function Timer_Reset(t)
    t.start = sim_clock
    t.cur = sim_clock
    t.prev = sim_clock
end
function Timer_Update(t)
    sim_clock = sim_clock + 1 / 60
    t.prev = t.cur
    t.cur = sim_clock
end
function Timer_GetElapsedTime(t)
    return t.cur - t.prev
end
function Timer_GetTotalTime(t)
    return t.cur - t.start
end
function Sleep(s) end

FrameCount = 0
Dt = 1 / 60
AbsoluteTime = 0



-- Format Loader Stubs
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

-- ModuleInit Stubs
local module_inits = {
    "ExtendedStorage", "_HashLib", "_Http", "_Save"
}
for _, mod in ipairs(module_inits) do
    _G["ModuleInit_" .. mod] = function() end
    _G["ModuleDeInit_" .. mod] = function() end
end

print("[HOST] Setup & VFS installed.")
'''

# Build in-memory file index for 4,200+ assets and scripts
search_prefixes = ['extracted_PoPRunner', 'extracted_Spark2Projects_loose', 'extracted_Spark2Engine']

exact_map = {}
by_filename = {}
by_stem = {}

for prefix in search_prefixes:
    if not os.path.isdir(prefix):
        continue
    for root, _, files in os.walk(prefix):
        if '__ClassSystem' in root:
            continue
        for f in files:
            full_path = os.path.join(root, f).replace('\\', '/')
            norm_full = full_path.lower()
            if norm_full not in exact_map:
                exact_map[norm_full] = full_path
            
            rel_prefix = os.path.relpath(full_path, prefix).replace('\\', '/').lower()
            if rel_prefix not in exact_map:
                exact_map[rel_prefix] = full_path
                
            fname_lower = f.lower()
            if fname_lower not in by_filename:
                by_filename[fname_lower] = full_path
                
            stem, _ = os.path.splitext(f)
            stem_lower = stem.lower()
            if stem_lower not in by_stem:
                by_stem[stem_lower] = full_path

def find_file(query):
    if not query:
        return ''
    q = query.replace('\\', '/').strip('/').lower()
    if q in exact_map:
        return exact_map[q]
    for ext in ['.luac64', '.lua', '.csv', '.json', '.png', '.jpg']:
        if q + ext in exact_map:
            return exact_map[q + ext]
    fname = os.path.basename(q)
    if fname in by_filename:
        return by_filename[fname]
    if fname in by_stem:
        return by_stem[fname]
    for ext in ['.luac64', '.lua', '.csv', '.json', '.png', '.jpg']:
        if fname + ext in by_filename:
            return by_filename[fname + ext]
    return ''

@ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p)
def lua_Host_FindFile(state):
    path_ptr = lua.lua_tolstring(state, 1, None)
    if not path_ptr:
        lua.lua_pushlstring(state, b'', 0)
        return 1
    query = path_ptr.decode('utf-8', errors='ignore')
    found = find_file(query)
    found_bytes = found.encode('utf-8')
    lua.lua_pushlstring(state, found_bytes, len(found_bytes))
    return 1

# Bridge Host_ListFiles to Python os.walk
@ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p)
def lua_Host_ListFiles(state):
    dir_ptr = lua.lua_tolstring(state, 1, None)
    ext_ptr = lua.lua_tolstring(state, 2, None)
    target_dir = dir_ptr.decode('utf-8', errors='ignore') if dir_ptr else ''
    ext = ext_ptr.decode('utf-8', errors='ignore') if ext_ptr else ''
    
    target_dir = target_dir.replace('\\', '/').strip('/')
    
    search_dirs = []
    if target_dir:
        search_dirs.append(target_dir)
        
    sub_pop = target_dir[len('PoPRunner/'):] if target_dir.startswith('PoPRunner/') else ('' if target_dir == 'PoPRunner' else target_dir)
    sub_eng = target_dir[len('Spark2Engine/'):] if target_dir.startswith('Spark2Engine/') else ('' if target_dir == 'Spark2Engine' else target_dir)
    sub_proj = target_dir[len('Spark2Projects/'):] if target_dir.startswith('Spark2Projects/') else ('' if target_dir == 'Spark2Projects' else target_dir)
    
    for prefix, sub in [
        ('extracted_PoPRunner', sub_pop),
        ('extracted_Spark2Engine', sub_eng),
        ('extracted_Spark2Projects_loose', sub_proj),
    ]:
        p = os.path.join(prefix, sub).replace('\\', '/')
        if p not in search_dirs:
            search_dirs.append(p)

    found_files = []
    seen = set()
    for d in search_dirs:
        if os.path.isdir(d):
            for root, _, files in os.walk(d):
                if '__ClassSystem' in root:
                    continue
                for f in sorted(files):
                    if ext == '' or f.endswith(ext):
                        full = os.path.join(root, f).replace('\\', '/')
                        if full not in seen:
                            seen.add(full)
                            found_files.append(full)
            if found_files:
                break

    lua.lua_createtable(state, len(found_files), 0)
    for idx, f in enumerate(found_files):
        lua.lua_pushnumber(state, idx + 1)
        f_bytes = f.encode('utf-8')
        lua.lua_pushlstring(state, f_bytes, len(f_bytes))
        lua.lua_settable(state, -3)

    return 1

lua.lua_createtable.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
lua.lua_pushcclosure.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int]
lua.lua_setfield.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_char_p]
lua.lua_pushnumber.argtypes = [ctypes.c_void_p, ctypes.c_double]
lua.lua_pushlstring.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_size_t]
lua.lua_settable.argtypes = [ctypes.c_void_p, ctypes.c_int]

c_list_ptr = ctypes.cast(lua_Host_ListFiles, ctypes.c_void_p)
lua.lua_pushcclosure(L, c_list_ptr, 0)
lua.lua_setfield(L, -10002, b'Host_ListFiles')

c_find_ptr = ctypes.cast(lua_Host_FindFile, ctypes.c_void_p)
lua.lua_pushcclosure(L, c_find_ptr, 0)
lua.lua_setfield(L, -10002, b'Host_FindFile')

if do_string(setup_script):
    print('=== 2. Loading EntryPoints.lua ===')
    load_entry = '''
    require("__ClassSystem/EntryPoints")
    print("[HOST] EntryPoints loaded! Calling Spark2_Init()...")
    Spark2_Init()
    print("[HOST] Spark2_Init() completed successfully!")

    -- Intercept ModuleDefMap writes
    local real_map = ModuleDefMap
    local proxy_map = setmetatable({}, {
        __index = real_map,
        __newindex = function(t, k, v)
            if tostring(k):find("_Framework_Common") then
                print(string.format("[MAP_WRITE] %s = %s\\n%s", tostring(k), tostring(v), debug.traceback()))
            end
            real_map[k] = v
        end
    })
    ModuleDefMap = proxy_map

    -- Auto-stub missing native class definitions without recursion
    local in_stub = {}
    setmetatable(ClassDefinitionMap, {
        __index = function(t, k)
            if in_stub[k] or type(k) ~= "string" or k:sub(1, 6) ~= "Native" then return nil end
            in_stub[k] = true
            print("[HOST] Auto-stubbing native class definition: " .. tostring(k))
            local stubDef = {
                ClassName = k,
                __strict = false,
                __TagSet = {},
                __BaseClassList = {},
                __SubClassList = {},
                __NamedSubClassList = {},
                __InstanceTableSet = {},
                __StaticTableSet = {},
                __OverrideSet = {},
                __ModuleNamespace = "__Spark2",
            }
            if k == "NativeGeeaRenderManager" then
                stubDef.GetScreenSize = function(o, idx) return Vector2(640, 1136) end
                stubDef.SetScreenSize = function(o, sz) o.Screens = { sz } end
                stubDef.Screens = { Vector2(640, 1136) }
                stubDef.GET_VSync = function(o) return true end
                stubDef.SET_VSync = function(o, v) end
                stubDef.__OverrideSet["GET_VSync"] = true
                stubDef.__OverrideSet["SET_VSync"] = true
                stubDef.VSync = true
                stubDef.GPUName = "PC Direct3D"
                stubDef.ContextString = "Direct3D11"
                stubDef.IsFontLoaded = function() return false end
                stubDef.LoadFont = function() return false end
                stubDef.RegisterBeforeRender = function(o, m) end
                stubDef.UnregisterBeforeRender = function(o, m) end
                stubDef.RegisterAfterRender = function(o, m) end
                stubDef.UnregisterAfterRender = function(o, m) end
            elseif k == "NativeDeviceManager" then
                stubDef.GetDeviceModel = function(o) return "PC" end
                stubDef.GetDeviceName = function(o) return "PC" end
                stubDef.GetOSVersion = function(o) return "Windows" end
                stubDef.RegisterGUILayer = function(o, layer) end
                stubDef.UnregisterGUILayer = function(o, layer) end
            elseif k == "NativeiOSInputManager" then
                stubDef.GetTouchEvents = function(o, id) return {} end
                stubDef.GetTouchPressedEvents = function(o, id) return {} end
                stubDef.GetTouchHeldEvents = function(o, id) return {} end
                stubDef.GetTouchReleasedEvents = function(o, id) return {} end
                stubDef.GetTouchCanceledEvents = function(o, id) return {} end
                stubDef.GetTouchCount = function(o, id) return 0 end
                stubDef.GetTouchPressedCount = function(o, id) return 0 end
                stubDef.GetTouchHeldCount = function(o, id) return 0 end
                stubDef.GetTouchReleasedCount = function(o, id) return 0 end
                stubDef.GetTouchCanceledCount = function(o, id) return 0 end
                stubDef.GetMaxTouches = function(o, id) return 10 end
                stubDef.GetMousePresent = function(o) return true end
                stubDef.GetWheelDeltaMove = function(o, id) return 0 end
                stubDef.GET_TouchUpdateTime = function(o) return 0 end
                stubDef.TouchUpdateTime = 0
            elseif k == "NativeMouseInputManager" then
                stubDef.GetButtonCount = function(o, id) return 3 end
                stubDef.IsPressed = function(o, id, b) return false end
                stubDef.IsReleased = function(o, id, b) return false end
                stubDef.IsHeld = function(o, id, b) return false end
                stubDef.IsConnected = function(o, id) return true end
                stubDef.GetWheelDeltaMove = function(o, id) return Vector2(0, 0) end
                stubDef.GetDeltaMove = function(o, id) return Vector2(0, 0) end
            elseif k == "NativeKeyboardInputManager" then
                stubDef.GetTextInputEvents = function(o, id) return {} end
                stubDef.GetKeyIdList = function(o, id) return {} end
                stubDef.IsPressed = function(o, id, k) return false end
                stubDef.IsReleased = function(o, id, k) return false end
                stubDef.IsHeld = function(o, id, k) return false end
                stubDef.IsConnected = function(o, id) return true end
            elseif k == "NativeMotionPhysicsManager" then
                local physics_props = {
                    "Gravity", "TimeMultiplier", "MaxTimeSlice", "FixedTimeSlice",
                    "UseFixedTimeSlice", "UseCollisionCallback", "SkipCollisionReports",
                    "UseTriggerCallback", "SkipTriggerReports", "ActiveCollisionsCount"
                }
                for _, p in ipairs(physics_props) do
                    stubDef["GET_" .. p] = function(o) return 0 end
                    stubDef["SET_" .. p] = function(o, v) end
                    stubDef.__OverrideSet["GET_" .. p] = true
                    stubDef.__OverrideSet["SET_" .. p] = true
                end
                stubDef.GET_Gravity = function(o) return Vector3(0, -9.81, 0) end
                stubDef.GET_TimeMultiplier = function(o) return 1.0 end
                stubDef.GET_UseFixedTimeSlice = function(o) return false end
                stubDef.GET_UseCollisionCallback = function(o) return false end
                stubDef.Raycast = function(o, ...) return false end
            elseif k == "NativePakGeeaOverlay" then
                local overlay_props = {
                    "Color", "Texture", "Visible", "ZOrder", "VisibilityFlags",
                    "Blending", "Orientation2D", "Scale2D", "Position2D"
                }
                for _, p in ipairs(overlay_props) do
                    stubDef["GET_" .. p] = function(o) return o["_" .. p] or 0 end
                    stubDef["SET_" .. p] = function(o, v) o["_" .. p] = v end
                    stubDef.__OverrideSet["GET_" .. p] = true
                    stubDef.__OverrideSet["SET_" .. p] = true
                end
                stubDef.GET_Visible = function(o) return o._Visible ~= false end
                stubDef.SET_Visible = function(o, v) o._Visible = v end
                stubDef.GET_Color = function(o) return o._Color or Color_White end
                stubDef.GET_Scale2D = function(o) return o._Scale2D or Vector2_UnitScale end
                stubDef.GET_Position2D = function(o) return o._Position2D or Vector2_Zero end
                stubDef.GET_Orientation2D = function(o) return o._Orientation2D or 0 end
            elseif k == "NativePakGeeaMesh" then
                local mesh_props = {
                    Mesh = "",
                    Visible = true,
                    ZOrder = 0,
                    TransformMatrix = Matrix(),
                    VisibilityFlags = {{"DefaultScene", "Opaque"}},
                    Color = Color_White,
                    AmbientColor = Color_White,
                    DiffuseColor = Color_White,
                    SpecularColor = Color_White,
                    Shininess = 1.0,
                    Lighting = false,
                    Blending = "Alpha",
                    TransparentSorting = true,
                    DepthFunc = "Always",
                    DepthWrite = false,
                    TextureFillMode = "Stretch",
                    RealPixelSize = true,
                    Texture = "",
                    BoundingSphere = { Center = Vector3_Zero, Radius = 1.0 },
                    BoundingBox = { Min = Vector3_Zero, Max = Vector3_UnitScale },
                    TriMesh = {},
                }
                for prop, def_val in pairs(mesh_props) do
                    stubDef["GET_" .. prop] = function(o)
                        local v = o["_" .. prop]
                        if v ~= nil then return v end
                        return def_val
                    end
                    stubDef["SET_" .. prop] = function(o, v)
                        o["_" .. prop] = v
                    end
                    stubDef.__OverrideSet["GET_" .. prop] = true
                    stubDef.__OverrideSet["SET_" .. prop] = true
                end
                stubDef.GetSubMeshCount = function(o) return 0 end
                stubDef.GetSubMeshIdFromName = function(o, name) return 0 end
                stubDef.GetSubMeshNameFromId = function(o, id) return "" end
                stubDef.SetMeshShaderParameter = function(o, ...) end
                stubDef.SetShaderParameter = function(o, ...) end
                stubDef.CopyShaderParameter = function(o, ...) end
                stubDef.GetMaterial = function(o) return o._Material or "" end
                stubDef.SetMaterial = function(o, m) o._Material = m end
                stubDef.GetSubMeshMaterial = function(o, i) return (o._subMeshMatNames and o._subMeshMatNames[i]) or "" end
                stubDef.SetSubMeshMaterial = function(o, i, m) o._subMeshMatNames = o._subMeshMatNames or {}; o._subMeshMatNames[i] = m end
                stubDef.GetSubMeshAmbientColor = function(o, i) return o._AmbientColor or Color_White end
                stubDef.GetSubMeshDiffuseColor = function(o, i) return o._DiffuseColor or Color_White end
                stubDef.GetSubMeshSpecularColor = function(o, i) return o._SpecularColor or Color_White end
                stubDef.GetSubMeshShininess = function(o, i) return o._Shininess or 1.0 end
                stubDef.GetSubMeshTexture = function(o, i) return (o._subMeshTextures and o._subMeshTextures[i]) or "" end
                stubDef.SetSubMeshTexture = function(o, i, tex) o._subMeshTextures = o._subMeshTextures or {}; o._subMeshTextures[i] = tex end
                stubDef.SetMesh = function(o, ...) end
            elseif k == "NativePakGeeaFrustum" or k == "NativePakGeeaSceneRenderer" or k == "NativePakGeeaCamera" then
                local cam_props = {
                    AspectRatio = 640 / 1136,
                    CameraOrthoWindowSize = Vector2(640, 1136),
                    FovY = 60 * math.pi / 180,
                    NearClipDistance = 0.1,
                    FarClipDistance = 1000.0,
                    HeadOffset = Vector3_Zero,
                    ScreenPlaneDistance = 1.0,
                    ViewMatrix = Matrix(),
                    ProjectionMatrix = Matrix(),
                    AutoAspectRatio = true,
                    CameraProjectionType = "Perspective",
                    CameraEnabled = true,
                    ViewportRectangle = Vector4(0, 0, 1, 1),
                    BackColor = Color_Black,
                    GlobalAmbientColor = Color_White,
                    AutoClearColor = true,
                    AutoClearDepth = true,
                    AutoClearStencil = false,
                    AutoResolveMultisampling = false,
                    AutoGenerateMipmaps = false,
                    RenderTarget = "",
                    VisibilityFlag = "",
                    RenderingPriority = 0,
                }
                for prop, def_val in pairs(cam_props) do
                    stubDef["GET_" .. prop] = function(o)
                        local v = o["_" .. prop]
                        if v ~= nil then return v end
                        return def_val
                    end
                    stubDef["SET_" .. prop] = function(o, v)
                        o["_" .. prop] = v
                    end
                    stubDef.__OverrideSet["GET_" .. prop] = true
                    stubDef.__OverrideSet["SET_" .. prop] = true
                end
                stubDef.DrawText2D = function(o, ...) end
                stubDef.DrawLine = function(o, ...) end
                stubDef.DrawCircle = function(o, ...) end
                stubDef.DrawArc = function(o, ...) end
                stubDef.SetRenderingPriority = function(o, p) o._RenderingPriority = p end
                stubDef.GetRenderingPriority = function(o) return o._RenderingPriority or 0 end
            end
            rawset(t, k, { stubDef })
            in_stub[k] = nil
            return rawget(t, k)
        end
    })

    local method_prefixes = {
        "Get", "Set", "Is", "Has", "Create", "Destroy", "Register", "Unregister",
        "Update", "Start", "Stop", "Enable", "Disable", "Load", "Unload", "Add",
        "Remove", "Clear", "Reset", "Apply", "Play", "Pause", "Resume", "Send",
        "Receive", "Notify", "Trigger", "Show", "Hide", "Attach", "Detach",
        "Bind", "Unbind", "Connect", "Disconnect", "Find", "Compute", "Calculate",
        "Check", "Init", "DeInit", "On", "Raycast", "Flush", "Togger"
    }
    local function is_method_name(name)
        if type(name) ~= "string" or name == "" or name:sub(1, 1) == "_" then return false end
        for _, p in ipairs(method_prefixes) do
            if name:sub(1, #p) == p then
                return true
            end
        end
        return false
    end

    -- Add unknown method fallback on compiled class instance metatables
    local orig_compileClass = compileClass
    compileClass = function(class, def)
        orig_compileClass(class, def)
        if class.__Metatable then
            local orig_idx = class.__Metatable.__index
            class.__Metatable.__index = function(o, k)
                local v
                if type(orig_idx) == "function" then
                    v = orig_idx(o, k)
                elseif type(orig_idx) == "table" then
                    v = orig_idx[k]
                end
                if v ~= nil then return v end
                
                -- Known common native methods
                if k == "GetSubMeshCount" then return function() return 0 end
                elseif k == "GetSubMeshIdFromName" then return function() return 0 end
                elseif k == "GetSubMeshNameFromId" then return function() return "" end
                elseif k == "GetSubMeshMaterial" then return function() return {} end
                elseif k == "GetSubMeshAmbientColor" or k == "GetSubMeshDiffuseColor" or k == "GetSubMeshSpecularColor" then return function() return Color_White end
                elseif k == "GetSubMeshShininess" then return function() return 1.0 end
                elseif k == "GetSubMeshTexture" then return function() return "" end
                elseif k == "GetScreenSize" then return function(self, idx) return Vector2(640, 1136) end
                elseif k == "Screens" then return { Vector2(640, 1136) }
                elseif k == "GetDevicePpi" then return function() return 326 end
                elseif k == "GetTouchEvents" or k == "GetTouchPressedEvents" or k == "GetTouchHeldEvents" or k == "GetTouchReleasedEvents" or k == "GetTouchCanceledEvents" or k == "GetTextInputEvents" or k == "GetKeyIdList" then
                    return function() return {} end
                elseif k == "GetTouchCount" or k == "GetTouchPressedCount" or k == "GetTouchHeldCount" or k == "GetTouchReleasedCount" or k == "GetTouchCanceledCount" then
                    return function() return 0 end
                elseif k == "GetMousePresent" or k == "IsConnected" then
                    return function() return true end
                elseif k == "GetWheelDeltaMove" then
                    return function() return 0 end
                elseif k == "GetDeltaMove" then
                    return function() return Vector2(0, 0) end
                elseif k == "GetMaxTouches" then
                    return function() return 10 end
                elseif k == "GetButtonCount" then
                    return function() return 3 end
                elseif k == "IsPressed" or k == "IsReleased" or k == "IsHeld" then
                    return function() return false end
                end

                -- Dynamic fallback only for methods (never properties)
                if is_method_name(k) then
                    local fn = function(self, ...)
                        print(string.format("[DYNAMIC METHOD STUB] %s:%s called", tostring(class.ClassName or "Unknown"), tostring(k)))
                        return nil
                    end
                    return fn
                end
                return nil
            end
        end
    end

    -- Hook CloneTable to preserve metatables (e.g. Vector2, Vector3 math types)
    local orig_CloneTable = CloneTable
    CloneTable = function(t, refTable)
        local res = orig_CloneTable(t, refTable)
        if type(t) == "table" and getmetatable(t) and type(res) == "table" then
            setmetatable(res, getmetatable(t))
        end
        return res
    end

    -- Hook Module to trace module definitions
    local orig_Module = Module
    Module = function(def)
        print(string.format("[MODULE DEF] file=%s", tostring(rawget(_G, "__moduleDefFile"))))
        return orig_Module(def)
    end

    -- Redirect empty dir in ListCodeFiles to the module dir (fixes CosmosOverrides.def)
    local orig_ListCodeFiles = ListCodeFiles
    ListCodeFiles = function(dir)
        print(string.format("[LISTCODEFILES] called with dir='%s', __moduleDefDir='%s', __moduleDefFile='%s'", tostring(dir), tostring(rawget(_G, "__moduleDefDir")), tostring(rawget(_G, "__moduleDefFile"))))
        if (dir == "" or dir == ".") and rawget(_G, "__moduleDefDir") and rawget(_G, "__moduleDefDir") ~= "" then
            print(string.format("[LISTCODEFILES] Redirecting empty dir to module dir: %s", tostring(__moduleDefDir)))
            dir = __moduleDefDir
        end
        return orig_ListCodeFiles(dir)
    end

    -- Hook LoadModule and UnLoadModule to trace ModuleDefMap
    local orig_LoadModule = LoadModule
    LoadModule = function(desc)
        local f = type(desc) == "table" and desc.FilePath or desc
        print("[LOAD_MODULE] " .. tostring(f))
        local modDef = ModuleDefMap[f]
        if modDef and modDef.CodeFiles then
            for i, cf in ipairs(modDef.CodeFiles) do
                if cf == "" or cf == "." then
                    print(string.format("[FIX CODEFILES] Fixing empty CodeFiles in %s to %s", f, tostring(modDef._moduleDefDir)))
                    modDef.CodeFiles[i] = modDef._moduleDefDir
                end
            end
        end
        local res = orig_LoadModule(desc)
        print(string.format("[AFTER LOAD_MODULE] %s -> in ModuleDefMap: %s", tostring(f), tostring(ModuleDefMap[f] ~= nil)))
        return res
    end

    -- Hook IsLoaded to trace calls
    local orig_IsLoaded = IsLoaded
    IsLoaded = function(desc)
        local f = type(desc) == "table" and desc.FilePath or desc
        local in_map = ModuleDefMap[f] ~= nil
        if not in_map then
            print(string.format("[CALL IS_LOADED MISSING!] '%s'", tostring(f)))
        end
        return orig_IsLoaded(desc)
    end

    -- Hook CreateInstance to trace FreetypeManager
    local orig_CreateInstance = CreateInstance
    CreateInstance = function(classArg, moduleNamespace, initialTable)
        if classArg == "FreetypeManager" then
            print("[DEBUG_CI] CreateInstance FreetypeManager called")
            print("[DEBUG_CI] moduleNamespace: " .. tostring(moduleNamespace))
            print("[DEBUG_CI] initialTable: " .. tostring(initialTable))
            local defs = ClassDefinitionMap[classArg]
            print("[DEBUG_CI] defs: " .. tostring(defs) .. " count=" .. tostring(defs and #defs))
            if defs and defs[1] then
                for k, v in pairs(defs[1]) do
                    print("   def key: " .. tostring(k) .. " = " .. tostring(v))
                end
                if defs[1].__BaseClassList then
                    for i, b in ipairs(defs[1].__BaseClassList) do
                        print("   base class " .. i .. ": " .. tostring(b))
                    end
                end
            end
        end
        local res = orig_CreateInstance(classArg, moduleNamespace, initialTable)
        if res and type(res) == "table" and res.__Class and res.__Class.__Metatable then
            local mt = res.__Class.__Metatable
            if not rawget(mt, "__safe_index_installed") then
                rawset(mt, "__safe_index_installed", true)
                local prev_index = mt.__index
                mt.__index = function(o, k)
                    local v
                    if type(prev_index) == "function" then
                        v = prev_index(o, k)
                    elseif type(prev_index) == "table" then
                        v = prev_index[k]
                    end
                    if v ~= nil then return v end
                    
                    if k == "GetSubMeshCount" then return function() return 0 end
                    elseif k == "GetSubMeshIdFromName" then return function() return 0 end
                    elseif k == "GetSubMeshNameFromId" then return function() return "" end
                    elseif k == "GetSubMeshMaterial" then return function() return {} end
                    elseif k == "GetSubMeshAmbientColor" or k == "GetSubMeshDiffuseColor" or k == "GetSubMeshSpecularColor" then return function() return Color_White end
                    elseif k == "GetSubMeshShininess" then return function() return 1.0 end
                    elseif k == "GetSubMeshTexture" then return function() return "" end
                    elseif k == "GetScreenSize" then return function(self, idx) return Vector2(640, 1136) end
                    elseif k == "Screens" then return { Vector2(640, 1136) }
                    elseif k == "GetDevicePpi" then return function() return 326 end
                    elseif k == "GetTouchEvents" or k == "GetTouchPressedEvents" or k == "GetTouchHeldEvents" or k == "GetTouchReleasedEvents" or k == "GetTouchCanceledEvents" or k == "GetTextInputEvents" or k == "GetKeyIdList" then
                        return function() return {} end
                    elseif k == "GetTouchCount" or k == "GetTouchPressedCount" or k == "GetTouchHeldCount" or k == "GetTouchReleasedCount" or k == "GetTouchCanceledCount" then
                        return function() return 0 end
                    elseif k == "GetMousePresent" or k == "IsConnected" then
                        return function() return true end
                    elseif k == "GetWheelDeltaMove" then
                        return function() return 0 end
                    elseif k == "GetDeltaMove" then
                        return function() return Vector2(0, 0) end
                    elseif k == "GetMaxTouches" then
                        return function() return 10 end
                    elseif k == "GetButtonCount" then
                        return function() return 3 end
                    elseif k == "IsPressed" or k == "IsReleased" or k == "IsHeld" then
                        return function() return false end
                    end
                    
                    if k == "IsDestroyed" or k == "IsDestroying" or k == "IsEnable" or k == "IsEnabled" or k == "ParentTransform" then
                        return nil
                    end
                    
                    local cls = o.__Class
                    if cls and cls.__GetterMap and cls.__GetterMap[k] ~= nil then
                        return nil
                    end

                    local function class_has_native(name, visited)
                        if not name or type(name) ~= "string" then return false end
                        if name:sub(1, 6) == "Native" or name:find("Native") then return true end
                        if name == "DeviceManager" or name == "RenderManager" or name == "iOSInputManager" or name == "TouchInputManager" or name == "AccessoryDisabler" then return true end
                        visited = visited or {}
                        if visited[name] then return false end
                        visited[name] = true
                        local defs = ClassDefinitionMap[name]
                        if defs then
                            for _, def in ipairs(defs) do
                                if def.__BaseClassList then
                                    for _, b in ipairs(def.__BaseClassList) do
                                        if class_has_native(b, visited) then return true end
                                    end
                                end
                            end
                        end
                        return false
                    end

                    local cname = o.ClassName or (cls and cls.ClassName) or ""
                    local is_native = class_has_native(cname)

                    if is_native and is_method_name(k) then
                        local fn = function(self, ...)
                            print(string.format("[DYNAMIC METHOD STUB] %s:%s called", tostring(cname), tostring(k)))
                            return nil
                        end
                        return fn
                    end
                    return nil
                end
            end
        end
        return res
    end

    print("[HOST] === 3. Calling _OnCreate() ===")
    if not rawget(ClassDefinitionMap, "MainProcess") then
        print("[HOST] Defining default MainProcess via MainClass with ServiceManager")
        MainClass {
            OnCreate = function(o)
                print("[HOST] MainProcess:OnCreate -> Creating ServiceManager")
                o:CreateEntity("ServiceManager")
            end
        }
    end
    local proc = _OnCreate()
    print("[HOST] _OnCreate() returned: " .. tostring(proc))

    print("[HOST] === 4. Loading PoPRunner/PreLoadingFlag_PC.def ===")
    LoadModuleAndFreezeUntilIsLoaded("PoPRunner/PreLoadingFlag_PC.def")
    print("[HOST] PreLoadingFlag_PC.def loaded! Starting module...")
    local inst = StartModule("PoPRunner/PreLoadingFlag_PC.def")
    print("[HOST] PreLoadingFlag_PC.def started! Returned instance: " .. tostring(inst))
    if inst and inst[1] then
        local p = inst[1]
        local orig_p_update = p.OnUpdate
        p.OnUpdate = function(self, ...)
            print("[HOOK] PreLoadSettings:OnUpdate CALLED! DLCComplete=" .. tostring(self.DLCComplete))
            return orig_p_update(self, ...)
        end
        print(string.format("[DEBUG_PLS] PreLoadSettings: ClassName=%s, DLCComplete=%s, FilePath=%s", tostring(p.ClassName), tostring(p.DLCComplete), tostring(p.FilePath)))
        print(string.format("[DEBUG_PLS] PreLoadSettings Parent=%s, Process=%s, OnUpdate=%s", tostring(p.Parent and p.Parent.ClassName), tostring(p.Process and p.Process.ClassName), tostring(p.OnUpdate)))
        print(string.format("[DEBUG_PLS] PreLoadSettings EnableUpdate=%s, _InternalUpdateEnable=%s, _UpdateHandler=%s", tostring(p.EnableUpdate), tostring(p._InternalUpdateEnable), tostring(p._UpdateHandler and p._UpdateHandler.ClassName)))
    end
    print(string.format("[DEBUG_MP] MainProcess: EnableUpdate=%s, _InternalUpdateEnable=%s, _UpdateHandler=%s", tostring(MainProcess.EnableUpdate), tostring(MainProcess._InternalUpdateEnable), tostring(MainProcess._UpdateHandler and MainProcess._UpdateHandler.ClassName)))
    print(string.format("[DEBUG_MP] MainProcess _ToAddList count=%d", MainProcess._ToAddList and #MainProcess._ToAddList or -1))
    print(string.format("[DEBUG_MP] MainProcess _SubProcessList count: %d", MainProcess._SubProcessList and #MainProcess._SubProcessList or -1))
    if MainProcess._SubProcessList then
        for idx, sp in ipairs(MainProcess._SubProcessList) do
            print(string.format("   SubProcess[%d] = %s", idx, tostring(sp.ClassName)))
        end
    end

    local current_frame = 0
    local orig_mp_update_func = MainProcess.Update
    MainProcess.Update = function(self, ...)
        if current_frame <= 3 or current_frame == 120 then
            print(string.format("[HOOK] MainProcess:Update() CALLED (frame %d)! _ToAddList count=%d", current_frame, self._ToAddList and #self._ToAddList or -1))
        end
        local res = orig_mp_update_func(self, ...)
        if (current_frame <= 3 or current_frame == 120) and self._UpdateLayerList then
            print(string.format("[HOOK] MainProcess:Update() RETURNED %s! _UpdateLayerList count=%d", tostring(res), #self._UpdateLayerList))
            for lidx, layer in ipairs(self._UpdateLayerList) do
                local names = {}
                if layer.entities then
                    for _, ent in ipairs(layer.entities) do table.insert(names, tostring(ent.ClassName)) end
                end
                print(string.format("   Layer[%d] '%s': %s", lidx, tostring(layer.layer), table.concat(names, ", ")))
            end
        end
        return res
    end

    print("[HOST] === 5. Running Main Loop (_OnUpdate) ===")
    for frame = 1, 120 do
        current_frame = frame
        local ok, err = xpcall(_OnUpdate, function(e)
            return debug.traceback(tostring(e), 2)
        end)
        if not ok then
            print(string.format("[ERROR in Frame %d] %s", frame, tostring(err)))
            break
        end

        local gi = nil
        if MainProcess._SubProcessList then
            for _, sp in ipairs(MainProcess._SubProcessList) do
                if sp.ClassName == "GameInit_Process" then gi = sp break end
            end
        end
        if gi and gi.FlowManager and gi.FlowManager.MainStep then
            local ms = gi.FlowManager.MainStep
            if frame <= 5 or frame % 10 == 0 or frame >= 40 then
                local cur_step = ms.StepList and ms.StepList[ms.StepIndex]
                print(string.format("[STEP F%d] MainStep StepIndex=%s/%s, IsActive=%s, CurStep=%s (IsActive=%s, CheckStepEnd=%s)",
                    frame, tostring(ms.StepIndex), tostring(ms._NbSteps), tostring(ms.IsActive),
                    tostring(cur_step and cur_step.ClassName), tostring(cur_step and cur_step.IsActive),
                    tostring(cur_step and cur_step:CheckStepEnd())))
                if cur_step and cur_step.StepsToUpdate then
                    for sidx, ss in ipairs(cur_step.StepsToUpdate) do
                        print(string.format("   SubStep[%d]=%s (IsActive=%s, CheckStepEnd=%s, _Time=%s, DurMin=%s, ParentSteps=%s)",
                            sidx, tostring(ss.ClassName), tostring(ss.IsActive), tostring(ss:CheckStepEnd()),
                            tostring(ss._Time), tostring(ss.DurationMin),
                            tostring(ss.ParentStep and ss.ParentStep.StepsToUpdate and #ss.ParentStep.StepsToUpdate)))
                    end
                end
            end
        end
    end
    print("[HOST] Main loop executed 120 frames successfully!")
    print("[HOST] MainProcess sub-entities:")
    if MainProcess and MainProcess._SubEntityList then
        for i, ent in ipairs(MainProcess._SubEntityList) do
            local tags = {}
            if ent.__TagSet then
                for t in pairs(ent.__TagSet) do table.insert(tags, t) end
            end
            print(string.format("   [%d] ClassName=%s (Tags: %s)", i, tostring(ent.ClassName), table.concat(tags, ", ")))
        end
    end
    '''
    do_string(load_entry)

lua.lua_close(L)
