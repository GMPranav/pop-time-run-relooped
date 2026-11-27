-- Engine math types, part 4 of 7: Quaternion: Quaternion(w, x, y, z) is w first; the internal constructor is x, y, z, w.
-- (the files of this folder are joined and run as one chunk, "engine/math": they share their local variables)
local Quaternion_mt = {}
Quaternion_mt.__index = function(t, k)
    if k == "X" or k == "x" then return rawget(t, "x") or rawget(t, "X") or 0
    elseif k == "Y" or k == "y" then return rawget(t, "y") or rawget(t, "Y") or 0
    elseif k == "Z" or k == "z" then return rawget(t, "z") or rawget(t, "Z") or 0
    elseif k == "W" or k == "w" then return rawget(t, "w") or rawget(t, "W") or 1
    elseif k == 1 then return rawget(t, "x") or rawget(t, "X") or rawget(t, 1) or 0
    elseif k == 2 then return rawget(t, "y") or rawget(t, "Y") or rawget(t, 2) or 0
    elseif k == 3 then return rawget(t, "z") or rawget(t, "Z") or rawget(t, 3) or 0
    elseif k == 4 then return rawget(t, "w") or rawget(t, "W") or rawget(t, 4) or 1
    end
    return rawget(Quaternion_mt, k)
end
function Quaternion_mt.__mul(a, b)
    if type(b) == "table" and b.z and not b.w then
        local vx, vy, vz = b.x or 0, b.y or 0, b.z or 0
        local qx, qy, qz, qw = a.x or 0, a.y or 0, a.z or 0, a.w or 1
        local tx = 2 * (qy * vz - qz * vy)
        local ty = 2 * (qz * vx - qx * vz)
        local tz = 2 * (qx * vy - qy * vx)
        local rx = vx + qw * tx + (qy * tz - qz * ty)
        local ry = vy + qw * ty + (qz * tx - qx * tz)
        local rz = vz + qw * tz + (qx * ty - qy * tx)
        return Vector3(rx, ry, rz)
    else
        return Quaternion_xyzw(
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
function Quaternion_mt:Inverse() return Quaternion_xyzw(-self.x, -self.y, -self.z, self.w) end
function Quaternion_mt:ToMatrix()
    local x, y, z, w = self.x or 0, self.y or 0, self.z or 0, self.w or 1
    local m00 = 1 - 2*(y*y + z*z)
    local m01 = 2*(x*y - w*z)
    local m02 = 2*(x*z + w*y)
    local m10 = 2*(x*y + w*z)
    local m11 = 1 - 2*(x*x + z*z)
    local m12 = 2*(y*z - w*x)
    local m20 = 2*(x*z - w*y)
    local m21 = 2*(y*z + w*x)
    local m22 = 1 - 2*(x*x + y*y)
    return Matrix_FromElements(
        m00, m01, m02, 0,
        m10, m11, m12, 0,
        m20, m21, m22, 0,
        0,   0,   0,   1
    )
end

function Quaternion_mt:GetYawPitchRoll()
    -- Inverse of Quaternion_FromYawPitchRoll: yaw turns about Z, pitch about X, roll about Y (the view axis of the
    -- GUI plane), composed as Rz(yaw) * Rx(pitch) * Ry(roll).  (The previous decomposition used another axis
    -- order, so a roll built by the constructor read back as 0 and the cooldown rings lost their flip.)
    local x, y, z, w = self.x or 0, self.y or 0, self.z or 0, self.w or 1
    local r01 = 2 * (x * y - z * w)
    local r11 = 1 - 2 * (x * x + z * z)
    local r20 = 2 * (x * z - y * w)
    local r21 = 2 * (y * z + x * w)
    local r22 = 1 - 2 * (x * x + y * y)
    local pitch
    if r21 >= 1 then pitch = math.pi * 0.5 elseif r21 <= -1 then pitch = -math.pi * 0.5 else pitch = math.asin(r21) end
    local yaw, roll
    if math.abs(r21) > 0.999999 then
        -- gimbal lock: all the turning is shared, report it as yaw
        yaw = math.atan2(2 * (x * y + z * w), 1 - 2 * (y * y + z * z))
        roll = 0
    else
        yaw = math.atan2(-r01, r11)
        roll = math.atan2(-r20, r22)
    end
    return yaw, pitch, roll
end
function Quaternion_mt:GetYaw()
    local yaw, pitch, roll = self:GetYawPitchRoll()
    return yaw
end
function Quaternion_mt:GetPitch()
    local yaw, pitch, roll = self:GetYawPitchRoll()
    return pitch
end
function Quaternion_mt:GetRoll()
    local yaw, pitch, roll = self:GetYawPitchRoll()
    return roll
end

function Quaternion_mt:Lerp(other, t)
    t = t or 0
    local o = other or self
    local dot = (self.x or 0)*(o.x or 0) + (self.y or 0)*(o.y or 0) + (self.z or 0)*(o.z or 0) + (self.w or 1)*(o.w or 1)
    local sign = (dot < 0) and -1 or 1
    local x = (self.x or 0) + ((o.x or 0) * sign - (self.x or 0)) * t
    local y = (self.y or 0) + ((o.y or 0) * sign - (self.y or 0)) * t
    local z = (self.z or 0) + ((o.z or 0) * sign - (self.z or 0)) * t
    local w = (self.w or 1) + ((o.w or 1) * sign - (self.w or 1)) * t
    local len = math.sqrt(x*x + y*y + z*z + w*w)
    if len > 0 then return Quaternion_xyzw(x / len, y / len, z / len, w / len)
    else return Quaternion_xyzw(0, 0, 0, 1) end
end
function Quaternion_mt:Slerp(other, t) return self:Lerp(other, t) end
function Quaternion_mt:Normalize()
    local len = math.sqrt(self.x*self.x + self.y*self.y + self.z*self.z + self.w*self.w)
    if len > 0 then self.x = self.x / len; self.y = self.y / len; self.z = self.z / len; self.w = self.w / len end
    return self
end
function Quaternion_mt:Split() return self.x, self.y, self.z, self.w end
function Quaternion_mt.__tostring(self) return string.format("Quaternion(%g, %g, %g, %g)", self.x, self.y, self.z, self.w) end
Quaternion_mt.__Class = { ClassName = "Quaternion" }

-- Internal constructor, component order (x, y, z, w).
function Quaternion_xyzw(x, y, z, w)
    local vx = x or 0
    local vy = y or 0
    local vz = z or 0
    local vw = w or 1
    return setmetatable({ vx, vy, vz, vw, x = vx, y = vy, z = vz, w = vw, X = vx, Y = vy, Z = vz, W = vw }, Quaternion_mt)
end

-- Public Spark2 constructor: the scalar part comes FIRST, Quaternion(w, x, y, z).
-- (JSONDataTranslator: "w is first"; CinShotFromMax builds Quaternion(q[4], q[1], q[2], q[3]);
-- cinematic scripts write the identity as Quaternion(1, 0, 0, 0).)
function Quaternion(w, x, y, z)
    return Quaternion_xyzw(x, y, z, w)
end

Quaternion_Identity = Quaternion_xyzw(0, 0, 0, 1)
Orientation = Quaternion
Orientation_Identity = Quaternion_Identity

function Quaternion_FromAngleAxis(angle, axis)
    local half = (angle or 0) * 0.5
    local s = math.sin(half)
    local ax = (axis and axis.x) or 0
    local ay = (axis and axis.y) or 0
    local az = (axis and axis.z) or 0
    return Quaternion_xyzw(ax * s, ay * s, az * s, math.cos(half))
end

function Quaternion_FromYawPitchRoll(yaw, pitch, roll)
    yaw = yaw or 0
    pitch = pitch or 0
    roll = roll or 0
    local cy = math.cos(yaw * 0.5)
    local sy = math.sin(yaw * 0.5)
    local cp = math.cos(pitch * 0.5)
    local sp = math.sin(pitch * 0.5)
    local cr = math.cos(roll * 0.5)
    local sr = math.sin(roll * 0.5)
    local x = cy * sp * cr - sy * cp * sr
    local y = sy * sp * cr + cy * cp * sr
    local z = sy * cp * cr + cy * sp * sr
    local w = cy * cp * cr - sy * sp * sr
    return Quaternion_xyzw(x, y, z, w)
end

function Quaternion_FromPitchYawRoll(pitch, yaw, roll)
    return Quaternion_FromYawPitchRoll(yaw, pitch, roll)
end
Orientation_FromPitchYawRoll = Quaternion_FromPitchYawRoll
Orientation_FromYawPitchRoll = Quaternion_FromYawPitchRoll

function Quaternion_FromAxes(x, y, z)
    local m00, m01, m02 = x.x or 1, y.x or 0, z.x or 0
    local m10, m11, m12 = x.y or 0, y.y or 1, z.y or 0
    local m20, m21, m22 = x.z or 0, y.z or 0, z.z or 1
    local trace = m00 + m11 + m22
    if trace > 0 then
        local s = 0.5 / math.sqrt(trace + 1.0)
        return Quaternion_xyzw((m21 - m12) * s, (m02 - m20) * s, (m10 - m01) * s, 0.25 / s)
    elseif m00 > m11 and m00 > m22 then
        local s = 2.0 * math.sqrt(1.0 + m00 - m11 - m22)
        return Quaternion_xyzw(0.25 * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s)
    elseif m11 > m22 then
        local s = 2.0 * math.sqrt(1.0 + m11 - m00 - m22)
        return Quaternion_xyzw((m01 + m10) / s, 0.25 * s, (m12 + m21) / s, (m02 - m20) / s)
    else
        local s = 2.0 * math.sqrt(1.0 + m22 - m00 - m11)
        return Quaternion_xyzw((m02 + m20) / s, (m12 + m21) / s, 0.25 * s, (m10 - m01) / s)
    end
end

function Quaternion_FromAxesYZ(y, z)
    -- LookAt callers may omit the up direction: Spark2's up axis is +Z.
    if y == nil then return Quaternion_Identity end
    z = z or Vector3(0, 0, 1)
    local ny = y:Normalized()
    local nz = z:Normalized()
    local nx = ny:Cross(nz):Normalized()
    nz = nx:Cross(ny):Normalized()
    return Quaternion_FromAxes(nx, ny, nz)
end

function Quaternion_FromAxesZY(z, y)
    local nz = z:Normalized()
    local ny = y:Normalized()
    local nx = ny:Cross(nz):Normalized()
    ny = nz:Cross(nx):Normalized()
    return Quaternion_FromAxes(nx, ny, nz)
end

function Quaternion_ShortestArcRotation(v1, v2)
    local c = v1:Cross(v2)
    local d = v1:Dot(v2)
    if d < -0.999999 then
        local perp = v1:Perpendicular()
        return Quaternion_xyzw(perp.x, perp.y, perp.z, 0)
    end
    local s = math.sqrt(2 * (1 + d))
    local invs = 1 / s
    return Quaternion_xyzw(c.x * invs, c.y * invs, c.z * invs, s * 0.5)
end

