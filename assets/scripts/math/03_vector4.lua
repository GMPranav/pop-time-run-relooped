-- Engine math types, part 3 of 7: Vector4.
-- (the files of this folder are joined and run as one chunk, "engine/math": they share their local variables)
local Vector4_mt = {}
Vector4_mt.__index = function(t, k)
    if k == "X" or k == "x" then return rawget(t, "x") or rawget(t, "X") or 0
    elseif k == "Y" or k == "y" then return rawget(t, "y") or rawget(t, "Y") or 0
    elseif k == "Z" or k == "z" then return rawget(t, "z") or rawget(t, "Z") or 0
    elseif k == "W" or k == "w" then return rawget(t, "w") or rawget(t, "W") or 0
    elseif k == 1 then return rawget(t, "x") or rawget(t, "X") or rawget(t, 1) or 0
    elseif k == 2 then return rawget(t, "y") or rawget(t, "Y") or rawget(t, 2) or 0
    elseif k == 3 then return rawget(t, "z") or rawget(t, "Z") or rawget(t, 3) or 0
    elseif k == 4 then return rawget(t, "w") or rawget(t, "W") or rawget(t, 4) or 0
    end
    return rawget(Vector4_mt, k)
end
function Vector4_mt.__add(a, b)
    if type(a) == "number" then
        if not b then return Vector4(a, a, a, a) end
        return Vector4(a + (b.x or 0), a + (b.y or 0), a + (b.z or 0), a + (b.w or 0))
    elseif type(b) == "number" then
        if not a then return Vector4(b, b, b, b) end
        return Vector4((a.x or 0) + b, (a.y or 0) + b, (a.z or 0) + b, (a.w or 0) + b)
    elseif not a then return b or Vector4_Zero
    elseif not b then return a or Vector4_Zero
    else return Vector4((a.x or 0) + (b.x or 0), (a.y or 0) + (b.y or 0), (a.z or 0) + (b.z or 0), (a.w or 0) + (b.w or 0)) end
end
function Vector4_mt.__sub(a, b)
    if type(a) == "number" then
        if not b then return Vector4(a, a, a, a) end
        return Vector4(a - (b.x or 0), a - (b.y or 0), a - (b.z or 0), a - (b.w or 0))
    elseif type(b) == "number" then
        if not a then return Vector4(-b, -b, -b, -b) end
        return Vector4((a.x or 0) - b, (a.y or 0) - b, (a.z or 0) - b, (a.w or 0) - b)
    elseif not a then return -b
    elseif not b then return a or Vector4_Zero
    else return Vector4((a.x or 0) - (b.x or 0), (a.y or 0) - (b.y or 0), (a.z or 0) - (b.z or 0), (a.w or 0) - (b.w or 0)) end
end
function Vector4_mt.__unm(a) return Vector4(-(a.x or 0), -(a.y or 0), -(a.z or 0), -(a.w or 0)) end
function Vector4_mt.__mul(a, b)
    if type(a) == "number" then
        if not b then return Vector4_Zero end
        return Vector4(a * (b.x or 0), a * (b.y or 0), a * (b.z or 0), a * (b.w or 0))
    elseif type(b) == "number" then
        if not a then return Vector4_Zero end
        return Vector4((a.x or 0) * b, (a.y or 0) * b, (a.z or 0) * b, (a.w or 0) * b)
    elseif not a then return b or Vector4_Zero
    elseif not b then return a or Vector4_Zero
    else return Vector4((a.x or 0) * (b.x or 0), (a.y or 0) * (b.y or 0), (a.z or 0) * (b.z or 0), (a.w or 0) * (b.w or 0)) end
end
function Vector4_mt.__div(a, b)
    if type(a) == "number" then
        if not b then return Vector4_Zero end
        return Vector4(a / (b.x or 1), a / (b.y or 1), a / (b.z or 1), a / (b.w or 1))
    elseif type(b) == "number" then
        if not a then return Vector4_Zero end
        return Vector4((a.x or 0) / b, (a.y or 0) / b, (a.z or 0) / b, (a.w or 0) / b)
    elseif not a then return Vector4_Zero
    elseif not b then return a or Vector4_Zero
    else return Vector4((a.x or 0) / (b.x or 1), (a.y or 0) / (b.y or 1), (a.z or 0) / (b.z or 1), (a.w or 0) / (b.w or 1)) end
end
function Vector4_mt:Length() return math.sqrt(self.x * self.x + self.y * self.y + self.z * self.z + self.w * self.w) end
function Vector4_mt:LengthSquared() return self.x * self.x + self.y * self.y + self.z * self.z + self.w * self.w end
Vector4_mt.SquaredLength = Vector4_mt.LengthSquared
function Vector4_mt:Distance(b) return (self - b):Length() end
function Vector4_mt:SquaredDistance(b) return (self - b):LengthSquared() end
Vector4_mt.DistanceSquared = Vector4_mt.SquaredDistance
function Vector4_mt:Normalize()
    local l = self:Length()
    if l > 0 then self.x = self.x / l; self.y = self.y / l; self.z = self.z / l; self.w = self.w / l end
    return self
end
function Vector4_mt:Normalized()
    local l = self:Length()
    if l > 0 then return Vector4(self.x / l, self.y / l, self.z / l, self.w / l) else return Vector4(0, 0, 0, 0) end
end
function Vector4_mt:Dot(b) return self.x * b.x + self.y * b.y + self.z * b.z + self.w * b.w end
Vector4_mt.DotProduct = Vector4_mt.Dot
function Vector4_mt:Lerp(target, t)
    t = t or 0
    local bx = (type(target) == "table" and target.x) or 0
    local by = (type(target) == "table" and target.y) or 0
    local bz = (type(target) == "table" and target.z) or 0
    local bw = (type(target) == "table" and target.w) or 0
    return Vector4(self.x + (bx - self.x) * t, self.y + (by - self.y) * t, self.z + (bz - self.z) * t, self.w + (bw - self.w) * t)
end
function Vector4_mt:Split() return self.x, self.y, self.z, self.w end
function Vector4_mt.__tostring(self) return string.format("Vector4(%g, %g, %g, %g)", self.x, self.y, self.z, self.w) end
function Vector4_mt.__eq(a, b) return a.x == b.x and a.y == b.y and a.z == b.z and a.w == b.w end
Vector4_mt.__Class = { ClassName = "Vector4" }
Vector4_mt.__index = Vector4_mt

function Vector4(x, y, z, w)
    -- copy constructor: Vector4(v)
    if w == nil and type(x) == "table" then x, y, z, w = x.x or x[1], x.y or x[2], x.z or x[3], x.w or x[4] end
    local vx = x or 0
    local vy = y or 0
    local vz = z or 0
    local vw = w or 0
    return setmetatable({ vx, vy, vz, vw, x = vx, y = vy, z = vz, w = vw, X = vx, Y = vy, Z = vz, W = vw }, Vector4_mt)
end

Vector4_Zero = Vector4(0, 0, 0, 0)
Vector4_UnitScale = Vector4(1, 1, 1, 1)

