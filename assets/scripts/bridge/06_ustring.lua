-- Engine globals the port provides, part 6 of 6: UString: unicode strings with per-character access.
-- (the files of this folder are joined and run as one chunk, "engine/bridge": they share their local variables)
-- UString Unicode Metatable
local UString_mt = {}
-- The per-character table is only built when a character is actually asked for (most strings of a page are
-- plain ASCII that is never indexed per character, and building it dominated the cost of loading a page).
local function ustring_chars(t)
    local chars = rawget(t, "_chars")
    if chars then return chars end
    chars = {}
    local str = rawget(t, "_str") or ""
    if rawget(t, "_ascii") then
        for i = 1, #str do chars[i] = str:sub(i, i) end
    else
        local i = 1
        local len = #str
        while i <= len do
            local b = str:byte(i)
            local seq_len = 1
            if b >= 0xF0 then seq_len = 4
            elseif b >= 0xE0 then seq_len = 3
            elseif b >= 0xC0 then seq_len = 2 end
            if i + seq_len - 1 > len then seq_len = len - i + 1 end
            chars[#chars + 1] = str:sub(i, i + seq_len - 1)
            i = i + seq_len
        end
    end
    rawset(t, "_chars", chars)
    return chars
end
UString_mt.__index = function(t, k)
    if type(k) == "number" then
        return ustring_chars(t)[k] or ""
    end
    return UString_mt[k]
end
function UString_mt:__tostring() return rawget(self, "_str") or "" end
function UString_mt:__concat(other) return tostring(self) .. tostring(other) end
function UString_mt:__eq(other) return tostring(self) == tostring(other) end
function UString_mt:len() return rawget(self, "_len") or 0 end
function UString_mt:sub(i, j)
    local n = rawget(self, "_len") or 0
    if not i then i = 1 elseif i < 0 then i = n + i + 1 end
    if not j then j = n elseif j < 0 then j = n + j + 1 end
    if i < 1 then i = 1 end
    if j > n then j = n end
    if i > j then return "" end
    if rawget(self, "_ascii") then return (rawget(self, "_str") or ""):sub(i, j) end
    local chars = ustring_chars(self)
    local res = {}
    for idx = i, j do res[#res + 1] = chars[idx] end
    return table.concat(res)
end

function UString(str)
    if type(str) == "table" and getmetatable(str) == UString_mt then return str end
    str = tostring(str or "")
    if not str:find("[^%w%p%s%c]") then
        return setmetatable({ _str = str, _len = #str, _ascii = true }, UString_mt)
    end
    local obj = { _str = str, _len = 0 }
    setmetatable(obj, UString_mt)
    rawset(obj, "_len", #ustring_chars(obj))
    return obj
end

function ulen(s)
    if type(s) == "string" then return #s end
    if type(s) == "table" and rawget(s, "_len") then return rawget(s, "_len") end
    return UString(s):len()
end

function usub(s, i, j)
    local u = (type(s) == "table" and getmetatable(s) == UString_mt) and s or UString(s)
    return u:sub(i, j)
end

function ugsub(s, pat, repl)
    local s_str = ""
    if type(s) == "string" then
        s_str = s
    elseif type(s) == "table" then
        s_str = rawget(s, "_str") or tostring(s)
        if type(s_str) == "table" then s_str = "" end
    else
        s_str = tostring(s or "")
    end

    local p_str = ""
    if type(pat) == "string" then
        p_str = pat
    elseif type(pat) == "table" then
        p_str = rawget(pat, "_str") or tostring(pat)
        if type(p_str) == "table" then p_str = "" end
    else
        p_str = tostring(pat or "")
    end

    local r_str = ""
    if type(repl) == "string" then
        r_str = repl
    elseif type(repl) == "table" then
        r_str = rawget(repl, "_str") or tostring(repl)
        if type(r_str) == "table" then r_str = "" end
    else
        r_str = tostring(repl or "")
    end

    local p_escaped = string.gsub(p_str, "([%%%^%$%(%)%%%.%[%]%*%+%-%?])", "%%%1")
    local r_escaped = string.gsub(r_str, "%%", "%%%%")
    local res = string.gsub(s_str, p_escaped, r_escaped)
    return UString(res)
end
