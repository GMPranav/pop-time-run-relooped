-- Engine math types, part 2 of 7: Vector3.
-- (the files of this folder are joined and run as one chunk, "engine/math": they share their local variables)
local Vector3_mt = {}
Vector3_mt.__index = function(t, k)
    if k == "X" or k == "x" then return rawget(t, "x") or rawget(t, "X") or 0
    elseif k == "Y" or k == "y" then return rawget(t, "y") or rawget(t, "Y") or 0
    elseif k == "Z" or k == "z" then return rawget(t, "z") or rawget(t, "Z") or 0
    elseif k == 1 then return rawget(t, "x") or rawget(t, "X") or rawget(t, 1) or 0
    elseif k == 2 then return rawget(t, "y") or rawget(t, "Y") or rawget(t, 2) or 0
    elseif k == 3 then return rawget(t, "z") or rawget(t, "Z") or rawget(t, 3) or 0
    end
    return rawget(Vector3_mt, k)
end
function Vector3_mt.__add(a, b)
    if type(a) == "number" then
        if not b then return Vector3(a, a, a) end
        return Vector3(a + (b.x or 0), a + (b.y or 0), a + (b.z or 0))
    elseif type(b) == "number" then
        if not a then return Vector3(b, b, b) end
        return Vector3((a.x or 0) + b, (a.y or 0) + b, (a.z or 0) + b)
    elseif not a then return b or Vector3_Zero
    elseif not b then return a or Vector3_Zero
    else return Vector3((a.x or 0) + (b.x or 0), (a.y or 0) + (b.y or 0), (a.z or 0) + (b.z or 0)) end
end
function Vector3_mt.__sub(a, b)
    if type(a) == "number" then
        if not b then return Vector3(a, a, a) end
        return Vector3(a - (b.x or 0), a - (b.y or 0), a - (b.z or 0))
    elseif type(b) == "number" then
        if not a then return Vector3(-b, -b, -b) end
        return Vector3((a.x or 0) - b, (a.y or 0) - b, (a.z or 0) - b)
    elseif not a then return -b
    elseif not b then return a or Vector3_Zero
    else return Vector3((a.x or 0) - (b.x or 0), (a.y or 0) - (b.y or 0), (a.z or 0) - (b.z or 0)) end
end
function Vector3_mt.__unm(a) return Vector3(-(a.x or 0), -(a.y or 0), -(a.z or 0)) end
function Vector3_mt.__mul(a, b)
    if type(a) == "number" then
        if not b then return Vector3_Zero end
        return Vector3(a * (b.x or 0), a * (b.y or 0), a * (b.z or 0))
    elseif type(b) == "number" then
        if not a then return Vector3_Zero end
        return Vector3((a.x or 0) * b, (a.y or 0) * b, (a.z or 0) * b)
    elseif not a then return b or Vector3_Zero
    elseif not b then return a or Vector3_Zero
    else return Vector3((a.x or 0) * (b.x or 0), (a.y or 0) * (b.y or 0), (a.z or 0) * (b.z or 0)) end
end
function Vector3_mt.__div(a, b)
    if type(a) == "number" then return Vector3(a / b.x, a / b.y, a / b.z)
    elseif type(b) == "number" then return Vector3(a.x / b, a.y / b, a.z / b)
    else return Vector3(a.x / b.x, a.y / b.y, a.z / b.z) end
end
function Vector3_mt:Length() return math.sqrt(self.x * self.x + self.y * self.y + self.z * self.z) end
function Vector3_mt:LengthSquared() return self.x * self.x + self.y * self.y + self.z * self.z end
Vector3_mt.SquaredLength = Vector3_mt.LengthSquared
function Vector3_mt:Distance(b) return (self - b):Length() end
function Vector3_mt:SquaredDistance(b) return (self - b):LengthSquared() end
Vector3_mt.DistanceSquared = Vector3_mt.SquaredDistance
function Vector3_mt:Normalize()
    local l = self:Length()
    if l > 0 then self.x = self.x / l; self.y = self.y / l; self.z = self.z / l end
    return self, l
end
function Vector3_mt:Normalized()
    local l = self:Length()
    if l > 0 then return Vector3(self.x / l, self.y / l, self.z / l) else return Vector3(0, 0, 0) end
end
function Vector3_mt:Dot(b) return self.x * b.x + self.y * b.y + self.z * b.z end
function Vector3_mt:Cross(b) return Vector3(self.y * b.z - self.z * b.y, self.z * b.x - self.x * b.z, self.x * b.y - self.y * b.x) end
Vector3_mt.DotProduct = Vector3_mt.Dot
Vector3_mt.CrossProduct = Vector3_mt.Cross

function Vector3_mt:Perpendicular()
    local perp = self:Cross(Vector3(1, 0, 0))
    if perp:Length() < 0.001 then
        perp = self:Cross(Vector3(0, 1, 0))
    end
    return perp:Normalized()
end

function Vector3_mt:RandomConicDeviant(angle, perp)
    angle = angle or 0
    if angle <= 0 then return self:Normalized() end
    -- (worked out with numbers: every particle that is emitted calls this, and the vector version built about fifteen temporary vectors per call)
    local sx, sy, sz = self.x, self.y, self.z
    local sl = math.sqrt(sx * sx + sy * sy + sz * sz)
    local nx, ny, nz = 0, 0, 0
    if sl > 0 then nx, ny, nz = sx / sl, sy / sl, sz / sl end
    local px, py, pz
    if perp then
        px, py, pz = perp.x, perp.y, perp.z
    else
        -- the perpendicular: the vector crossed with the X axis, or with the Y axis when that is too short
        px, py, pz = 0, sz, -sy
        if math.sqrt(px * px + py * py + pz * pz) < 0.001 then px, py, pz = -sz, 0, sx end
    end
    local phi = (math.random() or 0.5) * 2 * math.pi
    local theta = (math.random() or 0.5) * angle
    local sinTheta = math.sin(theta)
    local cosTheta = math.cos(theta)
    local pl = math.sqrt(px * px + py * py + pz * pz)
    local ux, uy, uz = 0, 0, 0
    if pl > 0 then ux, uy, uz = px / pl, py / pl, pz / pl end
    local vx, vy, vz = ny * uz - nz * uy, nz * ux - nx * uz, nx * uy - ny * ux
    local vl = math.sqrt(vx * vx + vy * vy + vz * vz)
    if vl > 0 then vx, vy, vz = vx / vl, vy / vl, vz / vl else vx, vy, vz = 0, 0, 0 end
    local cp, sp = math.cos(phi), math.sin(phi)
    local dx = nx * cosTheta + (ux * cp + vx * sp) * sinTheta
    local dy = ny * cosTheta + (uy * cp + vy * sp) * sinTheta
    local dz = nz * cosTheta + (uz * cp + vz * sp) * sinTheta
    local dl = math.sqrt(dx * dx + dy * dy + dz * dz)
    if dl > 0 then return Vector3(dx / dl, dy / dl, dz / dl) end
    return Vector3(0, 0, 0)
end


function Vector3_mt:SetX(x) return Vector3(x, self.y, self.z) end
function Vector3_mt:SetY(y) return Vector3(self.x, y, self.z) end
function Vector3_mt:SetZ(z) return Vector3(self.x, self.y, z) end
function Vector3_mt:Lerp(target, t)
    t = t or 0
    local bx = (type(target) == "table" and target.x) or 0
    local by = (type(target) == "table" and target.y) or 0
    local bz = (type(target) == "table" and target.z) or 0
    return Vector3(self.x + (bx - self.x) * t, self.y + (by - self.y) * t, self.z + (bz - self.z) * t)
end
function Vector3_mt:Split() return self.x, self.y, self.z end
function Vector3_mt.__tostring(self) return string.format("Vector3(%g, %g, %g)", self.x, self.y, self.z) end
function Vector3_mt.__eq(a, b) return a.x == b.x and a.y == b.y and a.z == b.z end
Vector3_mt.__Class = { ClassName = "Vector3" }
Vector3_mt.__index = Vector3_mt

function Vector3(x, y, z)
    -- copy constructor: Vector3(v) (the quest petal / vortex movement builds its direction this way)
    if z == nil and type(x) == "table" then x, y, z = x.x or x[1], x.y or x[2], x.z or x[3] end
    local vx = x or 0
    local vy = y or 0
    local vz = z or 0
    return setmetatable({ vx, vy, vz, x = vx, y = vy, z = vz, X = vx, Y = vy, Z = vz }, Vector3_mt)
end

Vector3_Zero = Vector3(0, 0, 0)
Vector3_UnitScale = Vector3(1, 1, 1)
Vector3_UnitX = Vector3(1, 0, 0)
Vector3_UnitY = Vector3(0, 1, 0)
Vector3_UnitZ = Vector3(0, 0, 1)
Vector3_NegativeUnitX = Vector3(-1, 0, 0)
Vector3_NegativeUnitY = Vector3(0, -1, 0)
Vector3_NegativeUnitZ = Vector3(0, 0, -1)

