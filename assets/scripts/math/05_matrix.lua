-- Engine math types, part 5 of 7: Matrix.
-- (the files of this folder are joined and run as one chunk, "engine/math": they share their local variables)
local Matrix_mt = {}
Matrix_mt.__index = function(t, k)
    if k == "w" or k == "W" then return 1
    elseif k == "x" or k == "X" or k == "y" or k == "Y" or k == "z" or k == "Z" then return 0
    end
    return rawget(Matrix_mt, k)
end
function Matrix_mt:Position()
    if self._pos then return self._pos end
    if self._m then return Vector3(self._m[4], self._m[8], self._m[12]) end
    return Vector3_Zero
end
-- Matrices that come out of a matrix product only carry the 4x4 elements (translation in 4, 8, 12): take the
-- scale and rotation out of them (the GUI transform chain builds Matrix_FromPosition(p) * Matrix_FromOrientation(q)
-- and reads the orientation back).
local function matrix_scale_of(m)
    local function len(a, b, c) return math.sqrt(a * a + b * b + c * c) end
    return len(m[1], m[5], m[9]), len(m[2], m[6], m[10]), len(m[3], m[7], m[11])
end
function Matrix_mt:Orientation()
    if self._rot then return self._rot end
    local m = self._m
    if not m then return Quaternion_Identity end
    local sx, sy, sz = matrix_scale_of(m)
    if sx < 1e-9 or sy < 1e-9 or sz < 1e-9 then return Quaternion_Identity end
    local r00, r10, r20 = m[1] / sx, m[5] / sx, m[9] / sx
    local r01, r11, r21 = m[2] / sy, m[6] / sy, m[10] / sy
    local r02, r12, r22 = m[3] / sz, m[7] / sz, m[11] / sz
    local x, y, z, w
    local trace = r00 + r11 + r22
    if trace > 0 then
        local q = 0.5 / math.sqrt(trace + 1)
        w = 0.25 / q
        x = (r21 - r12) * q
        y = (r02 - r20) * q
        z = (r10 - r01) * q
    elseif r00 > r11 and r00 > r22 then
        local q = 2 * math.sqrt(1 + r00 - r11 - r22)
        w = (r21 - r12) / q
        x = 0.25 * q
        y = (r01 + r10) / q
        z = (r02 + r20) / q
    elseif r11 > r22 then
        local q = 2 * math.sqrt(1 + r11 - r00 - r22)
        w = (r02 - r20) / q
        x = (r01 + r10) / q
        y = 0.25 * q
        z = (r12 + r21) / q
    else
        local q = 2 * math.sqrt(1 + r22 - r00 - r11)
        w = (r10 - r01) / q
        x = (r02 + r20) / q
        y = (r12 + r21) / q
        z = 0.25 * q
    end
    local n = math.sqrt(x * x + y * y + z * z + w * w)
    if n < 1e-9 then return Quaternion_Identity end
    return Quaternion_xyzw(x / n, y / n, z / n, w / n)
end
function Matrix_mt:Scale()
    if self._scale then return self._scale end
    local m = self._m
    if not m then return Vector3_UnitScale end
    return Vector3(matrix_scale_of(m))
end
Matrix_mt.GetPosition = Matrix_mt.Position
Matrix_mt.GetOrientation = Matrix_mt.Orientation
Matrix_mt.GetScale = Matrix_mt.Scale

function Matrix_mt:Inverse()
    local s = self._scale or Vector3_UnitScale
    local inv_s = Vector3((s.x ~= 0) and (1/s.x) or 1, (s.y ~= 0) and (1/s.y) or 1, (s.z ~= 0) and (1/s.z) or 1)
    local inv_r = (self._rot or Quaternion_Identity):Inverse()
    local p = self:Position()
    local inv_p = inv_r * Vector3(-p.x * inv_s.x, -p.y * inv_s.y, -p.z * inv_s.z)
    return Matrix_FromPositionOrientationScale(inv_p, inv_r, inv_s)
end

function Matrix_mt:Get(row, col)
    local m = self._m
    if not m then
        local m_full = Matrix_FromPositionOrientationScale(self._pos, self._rot, self._scale)
        m = m_full._m
        self._m = m
    end
    -- Support both 0-indexed and 1-indexed queries
    if row >= 0 and row <= 3 and col >= 0 and col <= 3 then
        return m[row * 4 + col + 1] or 0
    elseif row >= 1 and row <= 4 and col >= 1 and col <= 4 then
        return m[(row - 1) * 4 + col] or 0
    end
    return 0
end

local function matrix_ensure_m(mat)
    if mat._m then return mat._m end
    local m_full = Matrix_FromPositionOrientationScale(mat._pos, mat._rot, mat._scale)
    mat._m = m_full._m
    return mat._m
end

function Matrix_mt.__mul(a, b)
    if not b then
        return a or Matrix()
    elseif type(a) == "table" and (a.w ~= nil or a.z ~= nil) and a._pos == nil and a._m == nil then
        -- Row vector times matrix: v * M
        local x = a.x or 0
        local y = a.y or 0
        local z = a.z or 0
        local w = (a.w ~= nil) and a.w or 1
        local mb = matrix_ensure_m(b)
        local rx = x * mb[1] + y * mb[5] + z * mb[9] + w * mb[13]
        local ry = x * mb[2] + y * mb[6] + z * mb[10] + w * mb[14]
        local rz = x * mb[3] + y * mb[7] + z * mb[11] + w * mb[15]
        local rw = x * mb[4] + y * mb[8] + z * mb[12] + w * mb[16]
        if a.w ~= nil then return Vector4(rx, ry, rz, rw)
        else return Vector3(rx, ry, rz) end
    elseif type(b) == "table" and (b.w ~= nil or b.z ~= nil) and b._pos == nil and b._m == nil then
        local x = b.x or 0
        local y = b.y or 0
        local z = b.z or 0
        local w = (b.w ~= nil) and b.w or 1
        local m = matrix_ensure_m(a)
        if m then
            local rx = m[1]*x + m[2]*y + m[3]*z + m[4]*w
            local ry = m[5]*x + m[6]*y + m[7]*z + m[8]*w
            local rz = m[9]*x + m[10]*y + m[11]*z + m[12]*w
            local rw = m[13]*x + m[14]*y + m[15]*z + m[16]*w
            if b.w ~= nil then
                return Vector4(rx, ry, rz, rw)
            else
                return Vector3(rx, ry, rz)
            end
        else
            local s = a._scale or Vector3_UnitScale
            local scaled = Vector3(x * s.x, y * s.y, z * s.z)
            local rotated = (a._rot or Quaternion_Identity) * scaled
            local p = a._pos or Vector3_Zero
            if b.w ~= nil then
                return Vector4(rotated.x + p.x * w, rotated.y + p.y * w, rotated.z + p.z * w, w)
            else
                return Vector3(rotated.x + p.x, rotated.y + p.y, rotated.z + p.z)
            end
        end
    elseif type(b) == "table" and (b._m ~= nil or b._pos ~= nil) then
        local ma = matrix_ensure_m(a)
        local mb = matrix_ensure_m(b)
        local a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15, a16 = ma[1], ma[2], ma[3], ma[4], ma[5], ma[6], ma[7], ma[8], ma[9], ma[10], ma[11], ma[12], ma[13], ma[14], ma[15], ma[16]
        local b1, b2, b3, b4, b5, b6, b7, b8, b9, b10, b11, b12, b13, b14, b15, b16 = mb[1], mb[2], mb[3], mb[4], mb[5], mb[6], mb[7], mb[8], mb[9], mb[10], mb[11], mb[12], mb[13], mb[14], mb[15], mb[16]
        local res = {
            a1 * b1 + a2 * b5 + a3 * b9 + a4 * b13,   a1 * b2 + a2 * b6 + a3 * b10 + a4 * b14,   a1 * b3 + a2 * b7 + a3 * b11 + a4 * b15,   a1 * b4 + a2 * b8 + a3 * b12 + a4 * b16,
            a5 * b1 + a6 * b5 + a7 * b9 + a8 * b13,   a5 * b2 + a6 * b6 + a7 * b10 + a8 * b14,   a5 * b3 + a6 * b7 + a7 * b11 + a8 * b15,   a5 * b4 + a6 * b8 + a7 * b12 + a8 * b16,
            a9 * b1 + a10 * b5 + a11 * b9 + a12 * b13, a9 * b2 + a10 * b6 + a11 * b10 + a12 * b14, a9 * b3 + a10 * b7 + a11 * b11 + a12 * b15, a9 * b4 + a10 * b8 + a11 * b12 + a12 * b16,
            a13 * b1 + a14 * b5 + a15 * b9 + a16 * b13, a13 * b2 + a14 * b6 + a15 * b10 + a16 * b14, a13 * b3 + a14 * b7 + a15 * b11 + a16 * b15, a13 * b4 + a14 * b8 + a15 * b12 + a16 * b16,
        }
        return setmetatable({ _m = res }, Matrix_mt)
    else
        return Matrix()
    end
end

function Matrix_mt.__tostring(self)
    if self._m then
        local m = self._m
        return string.format("Matrix([%g,%g,%g,%g],[%g,%g,%g,%g],[%g,%g,%g,%g],[%g,%g,%g,%g])",
            m[1],m[2],m[3],m[4], m[5],m[6],m[7],m[8], m[9],m[10],m[11],m[12], m[13],m[14],m[15],m[16])
    else
        return string.format("Matrix(pos=%s, rot=%s, scale=%s)",
            tostring(self._pos), tostring(self._rot), tostring(self._scale))
    end
end
Matrix_mt.__Class = { ClassName = "Matrix" }

function Matrix_FromElements(...)
    local args = {...}
    local m = {}
    if type(args[1]) == "table" and #args[1] == 16 then
        m = args[1]
    else
        for i = 1, 16 do m[i] = args[i] or 0 end
    end
    return setmetatable({ _m = m }, Matrix_mt)
end

function Matrix()
    return Matrix_FromElements(
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1
    )
end
Matrix_Identity = Matrix()

function Matrix_FromPosition(pos)
    local p = pos or Vector3_Zero
    return Matrix_FromPositionOrientationScale(p, Quaternion_Identity, Vector3_UnitScale)
end
function Matrix_FromOrientation(rot)
    local r = rot or Quaternion_Identity
    return Matrix_FromPositionOrientationScale(Vector3_Zero, r, Vector3_UnitScale)
end
function Matrix_FromScale(scale)
    local s = scale or Vector3_UnitScale
    return Matrix_FromPositionOrientationScale(Vector3_Zero, Quaternion_Identity, s)
end
function Matrix_FromPositionOrientationScale(pos, rot, scale)
    local p = pos or Vector3_Zero
    local r = rot or Quaternion_Identity
    local s = scale or Vector3_UnitScale
    local m
    local qx, qy, qz, qw = r.x or 0, r.y or 0, r.z or 0, r.w or 1
    if qx == 0 and qy == 0 and qz == 0 and qw == 1 then
        -- identity rotation (coins, sprites, ...): the matrix is just scale and translation
        m = {
            s.x, 0,   0,   p.x,
            0,   s.y, 0,   p.y,
            0,   0,   s.z, p.z,
            0,   0,   0,   1
        }
    else
        local r00 = 1 - 2*(qy*qy + qz*qz)
        local r01 = 2*(qx*qy - qw*qz)
        local r02 = 2*(qx*qz + qw*qy)
        local r10 = 2*(qx*qy + qw*qz)
        local r11 = 1 - 2*(qx*qx + qz*qz)
        local r12 = 2*(qy*qz - qw*qx)
        local r20 = 2*(qx*qz - qw*qy)
        local r21 = 2*(qy*qz + qw*qx)
        local r22 = 1 - 2*(qx*qx + qy*qy)
        m = {
            r00*s.x, r01*s.y, r02*s.z, p.x,
            r10*s.x, r11*s.y, r12*s.z, p.y,
            r20*s.x, r21*s.y, r22*s.z, p.z,
            0,       0,       0,       1
        }
    end
    return setmetatable({ _pos = p, _rot = r, _scale = s, _m = m }, Matrix_mt)
end
function Matrix_FromLookAt(eye, target, up) return Matrix() end
function Matrix_FromData(...) return Matrix_FromElements(...) end

