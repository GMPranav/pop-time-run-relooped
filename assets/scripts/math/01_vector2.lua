-- NOTE: the files of this folder are joined in file name order and run as ONE chunk, "engine/math" (src/runtime/lua_scripts.h).
-- A 'local' declared in one file is visible in the files after it (and counts toward the chunk's limit of 200 locals); a global is a global of the whole game.
-- Name a new local so that it does not hide one of an earlier file.
--
-- Engine math types, part 1 of 7: Vector2 (constructor, metatable, the unit vectors).
-- (the files of this folder are joined and run as one chunk, "engine/math": they share their local variables)

-- Complete Spark2 Math Types & Metatables

-- Vector2
local Vector2_mt = {}
Vector2_mt.__index = function(t, k)
    if k == "X" or k == "x" then return rawget(t, "x") or rawget(t, "X") or 0
    elseif k == "Y" or k == "y" then return rawget(t, "y") or rawget(t, "Y") or 0
    elseif k == 1 then return rawget(t, "x") or rawget(t, "X") or rawget(t, 1) or 0
    elseif k == 2 then return rawget(t, "y") or rawget(t, "Y") or rawget(t, 2) or 0
    end
    return rawget(Vector2_mt, k)
end
function Vector2_mt.__add(a, b)
    if type(a) == "number" then
        if not b then return Vector2(a, a) end
        return Vector2(a + (b.x or 0), a + (b.y or 0))
    elseif type(b) == "number" then
        if not a then return Vector2(b, b) end
        return Vector2((a.x or 0) + b, (a.y or 0) + b)
    elseif not a then return b or Vector2_Zero
    elseif not b then return a or Vector2_Zero
    else return Vector2((a.x or 0) + (b.x or 0), (a.y or 0) + (b.y or 0)) end
end
function Vector2_mt.__sub(a, b)
    if type(a) == "number" then
        if not b then return Vector2(a, a) end
        return Vector2(a - (b.x or 0), a - (b.y or 0))
    elseif type(b) == "number" then
        if not a then return Vector2(-b, -b) end
        return Vector2((a.x or 0) - b, (a.y or 0) - b)
    elseif not a then return -b
    elseif not b then return a or Vector2_Zero
    else return Vector2((a.x or 0) - (b.x or 0), (a.y or 0) - (b.y or 0)) end
end
function Vector2_mt.__unm(a) return Vector2(-a.x, -a.y) end
function Vector2_mt.__mul(a, b)
    if type(a) == "number" then
        if not b then return Vector2_Zero end
        return Vector2(a * (b.x or 0), a * (b.y or 0))
    elseif type(b) == "number" then
        if not a then return Vector2_Zero end
        return Vector2((a.x or 0) * b, (a.y or 0) * b)
    elseif not a then return b or Vector2_Zero
    elseif not b then return a or Vector2_Zero
    else return Vector2((a.x or 0) * (b.x or 0), (a.y or 0) * (b.y or 0)) end
end
function Vector2_mt.__div(a, b)
    if type(a) == "number" then return Vector2(a / b.x, a / b.y)
    elseif type(b) == "number" then return Vector2(a.x / b, a.y / b)
    else return Vector2(a.x / b.x, a.y / b.y) end
end
function Vector2_mt:Length() return math.sqrt(self.x * self.x + self.y * self.y) end
function Vector2_mt:SquaredLength() return self.x * self.x + self.y * self.y end
Vector2_mt.LengthSquared = Vector2_mt.SquaredLength
function Vector2_mt:Distance(b) return (self - b):Length() end
function Vector2_mt:SquaredDistance(b) return (self - b):SquaredLength() end
Vector2_mt.DistanceSquared = Vector2_mt.SquaredDistance
function Vector2_mt:Normalize() local l = self:Length(); if l > 0 then self.x = self.x / l; self.y = self.y / l end return self, l end
function Vector2_mt:Normalized() local l = self:Length(); if l > 0 then return Vector2(self.x / l, self.y / l) else return Vector2(0, 0) end end
function Vector2_mt:Dot(b) return self.x * b.x + self.y * b.y end
function Vector2_mt:SetX(x) return Vector2(x, self.y) end
function Vector2_mt:SetY(y) return Vector2(self.x, y) end
Vector2_mt.DotProduct = Vector2_mt.Dot
function Vector2_mt:Lerp(target, t)
    t = t or 0
    local bx = (type(target) == "table" and target.x) or 0
    local by = (type(target) == "table" and target.y) or 0
    return Vector2(self.x + (bx - self.x) * t, self.y + (by - self.y) * t)
end
function Vector2_mt:Split() return self.x, self.y end
function Vector2_mt.__tostring(self) return string.format("Vector2(%g, %g)", self.x, self.y) end
function Vector2_mt.__eq(a, b) return a.x == b.x and a.y == b.y end
Vector2_mt.__Class = { ClassName = "Vector2" }
Vector2_mt.__index = Vector2_mt
-- (every vector holds x, y, z, X, Y, Z and 1..3 itself, so what reaches __index is a method: found in the table itself, no Lua call per lookup)

function Vector2(x, y)
    -- copy constructor: Vector2(v)
    if y == nil and type(x) == "table" then x, y = x.x or x[1], x.y or x[2] end
    local vx = x or 0
    local vy = y or 0
    -- array items inside the constructor: one allocation of the right size instead of growing the array part
    return setmetatable({ vx, vy, x = vx, y = vy, X = vx, Y = vy }, Vector2_mt)
end

Vector2_Zero = Vector2(0, 0)
Vector2_UnitScale = Vector2(1, 1)
Vector2_UnitX = Vector2(1, 0)
Vector2_UnitY = Vector2(0, 1)
Vector2_NegativeUnitX = Vector2(-1, 0)
Vector2_NegativeUnitY = Vector2(0, -1)

