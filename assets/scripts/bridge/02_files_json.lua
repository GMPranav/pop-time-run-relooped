-- Engine globals the port provides, part 2 of 6: Math constants and helpers, the resource and FileAccess stubs (with the path cache), JSONParser.
-- (the files of this folder are joined and run as one chunk, "engine/bridge": they share their local variables)
-- Math constants & helpers
Pi = math.pi
HalfPi = math.pi * 0.5
TwoPi = math.pi * 2
Vector2_UnitX = Vector2(1, 0)
Vector2_UnitY = Vector2(0, 1)
Vector2_NegativeUnitX = Vector2(-1, 0)
Vector2_NegativeUnitY = Vector2(0, -1)
Vector3_UnitX = Vector3(1, 0, 0)
Vector3_UnitY = Vector3(0, 1, 0)
Vector3_UnitZ = Vector3(0, 0, 1)
Vector3_NegativeUnitX = Vector3(-1, 0, 0)
Vector3_NegativeUnitY = Vector3(0, -1, 0)
Vector3_NegativeUnitZ = Vector3(0, 0, -1)
Vector4_Zero = Vector4(0, 0, 0, 0)
Quaternion_Zero = Quaternion(0, 0, 0, 0)
Matrix_Zero = Matrix_FromElements(0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0)
Color_Yellow = Color(1, 1, 0, 1)
Color_GoldenRod = Color(218/255, 165/255, 32/255, 1)
Color_Zero = Color(0, 0, 0, 0)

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
TextureResources_GetTextureSize = function(name, t)
    if Host_GetTextureSize and name then
        return Host_GetTextureSize(name)
    end
    return Vector2(640, 1136)
end

-- Resource & FileAccess Stubs
function ResourcesFileAccess_FileExists(path)
    if type(path) == "table" then path = path.FilePath or path.File or path[1] end
    local resolved = VFS_Resolve(path)
    local f = io.open(resolved, "r")
    if f then f:close() return true end
    return false
end

function ResourcesFileAccess_GetFileName(path)
    if type(path) == "table" then path = path.FilePath or path.File or path[1] end
    return tostring(path):match("([^/]+)$") or path
end

function ResourcesFileAccess_GetFiles(dir, ext, recursive)
    dir = dir:gsub("\\\\", "/")
    return Host_ListFiles(dir, ext)
end

-- The answer for a path never changes while the game runs, and this is asked for every entity name of every
-- Flash layout that is loaded (each call tests six files on disk), so it is remembered.
local file_extensions_cache = {}
function ResourcesFileAccess_GetFileExtensionsFromFilename(path)
    if not path or path == "" then return nil end
    local key = tostring(path)
    local cached = file_extensions_cache[key]
    if cached ~= nil then return cached or nil end
    local result = (function()
    local exts = {}
    local base = tostring(path):gsub("%.json$", ""):gsub("%.csv$", "")
    for _, ext in ipairs({"json", "csv", "png", "tga", "pvr", "jpg"}) do
        local test_path = base .. "." .. ext
        if Host_ResolveIndexed(test_path) then table.insert(exts, ext) end
    end
    if #exts > 0 then
        return exts
    end
    return nil
    end)()
    file_extensions_cache[key] = result or false
    return result
end

function ResourcesFileAccess_DirectoryExists(dir)
    if type(dir) == "table" then dir = dir.FilePath or dir.File or dir[1] end
    if not dir or dir == "" then return false end
    return Host_DirectoryExists(dir)
end

function ResourcesFileAccess_GetFileAbsolutePathFromName(filename)
    if type(filename) == "table" then filename = filename.FilePath or filename.File or filename[1] end
    if not filename or filename == "" then return "" end
    local resolved = VFS_Resolve(filename)
    return (resolved and resolved ~= "") and resolved or tostring(filename)
end

-- JSONParser
function JSONParser_ParseStringToLuaTable(content, needToBeOrdered)
    if not content or content == "" then return {} end
    local native = __JSON_Decode(content)      -- same result as the Lua decoder below, much faster
    if native ~= nil then return native end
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

function Debug(...)
    print("[DEBUG]", ...)
end

function Traceback(msg)
    print("[TRACEBACK]", tostring(msg), "\n", debug.traceback())
end

function LogDeprecated(msg, cat)
    print("[DEPRECATED][" .. tostring(cat) .. "] " .. tostring(msg))
end

