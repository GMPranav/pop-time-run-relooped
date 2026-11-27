-- Engine math types, part 7 of 7: The curves: Curve2D, HermiteCurve, SampledCurve.
-- (the files of this folder are joined and run as one chunk, "engine/math": they share their local variables)
-- Curves
local Curve2D_mt = {}
Curve2D_mt.__index = Curve2D_mt
function Curve2D_mt:Eval(t) return t or 0 end
function Curve2D_mt:Sample(t) return t or 0 end
function Curve2D(...)
    return setmetatable({ Points = {...} }, Curve2D_mt)
end

local HermiteCurve_mt = {}
HermiteCurve_mt.__index = HermiteCurve_mt
function HermiteCurve_mt:Eval(t)
    -- Curve2D parameters: { {xmin,xmax}, {ymin,ymax}, {x,y,tangent}, {x,y,tangent}, ... }
    -- (the first two entries describe the editor's view range, control points start at index 3).
    t = tonumber(t) or 0
    local p = self.Params
    local n = type(p) == "table" and #p or 0
    if n < 3 then return t end
    local first = p[3]
    if n == 3 then return first[2] or 0 end
    if t <= first[1] then return first[2] end
    local last = p[n]
    if t >= last[1] then return last[2] end
    for i = 3, n - 1 do
        local a, b = p[i], p[i + 1]
        if t >= a[1] and t <= b[1] then
            local dx = b[1] - a[1]
            if dx <= 0 then return b[2] end
            local s = (t - a[1]) / dx
            local s2, s3 = s * s, s * s * s
            local h00 = 2 * s3 - 3 * s2 + 1
            local h10 = s3 - 2 * s2 + s
            local h01 = -2 * s3 + 3 * s2
            local h11 = s3 - s2
            return h00 * a[2] + h10 * dx * (a[3] or 0) + h01 * b[2] + h11 * dx * (b[3] or 0)
        end
    end
    return last[2]
end
function HermiteCurve_mt:Sample(t) return self:Eval(t) end

function HermiteCurve(params)
    local c = { Params = params or {} }
    return setmetatable(c, HermiteCurve_mt)
end

local SampledCurve_mt = {}
SampledCurve_mt.__index = SampledCurve_mt
function SampledCurve_mt:Eval(t)
    if self.Curve and self.Curve.Eval then
        return self.Curve:Eval(t)
    end
    return t or 0
end
function SampledCurve_mt:Sample(t) return self:Eval(t) end

function SampledCurve(curve, samples)
    local sc = { Curve = curve, Samples = samples or 256 }
    return setmetatable(sc, SampledCurve_mt)
end
