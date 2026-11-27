-- Engine math types, part 6 of 7: Color and Rect.
-- (the files of this folder are joined and run as one chunk, "engine/math": they share their local variables)
local Color_mt = {}
Color_mt.__index = function(t, k)
    if k == "R" or k == "r" then return rawget(t, "r") or rawget(t, "R") or 1
    elseif k == "G" or k == "g" then return rawget(t, "g") or rawget(t, "G") or 1
    elseif k == "B" or k == "b" then return rawget(t, "b") or rawget(t, "B") or 1
    elseif k == "A" or k == "a" then return rawget(t, "a") or rawget(t, "A") or 1
    elseif k == 1 then return rawget(t, "r") or rawget(t, "R") or rawget(t, 1) or 1
    elseif k == 2 then return rawget(t, "g") or rawget(t, "G") or rawget(t, 2) or 1
    elseif k == 3 then return rawget(t, "b") or rawget(t, "B") or rawget(t, 3) or 1
    elseif k == 4 then return rawget(t, "a") or rawget(t, "A") or rawget(t, 4) or 1
    end
    return rawget(Color_mt, k)
end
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
function Color_mt:Lerp(target, t)
    t = t or 0
    local tr = (type(target) == "table" and target.r) or 1
    local tg = (type(target) == "table" and target.g) or 1
    local tb = (type(target) == "table" and target.b) or 1
    local ta = (type(target) == "table" and target.a) or 1
    return Color(self.r + (tr - self.r) * t, self.g + (tg - self.g) * t, self.b + (tb - self.b) * t, self.a + (ta - self.a) * t)
end
function Color_mt:Split() return self.r, self.g, self.b, self.a end
function Color_mt.__tostring(self) return string.format("Color(%g, %g, %g, %g)", self.r, self.g, self.b, self.a) end
Color_mt.__Class = { ClassName = "Color" }
-- Every colour holds r, g, b, a, R, G, B, A and 1..4 itself, so the only lookups that reach __index are the methods (SetA, WithA, Lerp...).  A function as
-- __index made every one of them a Lua call (9% of the Lua tick on the phone); the methods are found in the table itself now and only a key a colour
-- really lacks (none: Color() always fills them) is nil.
Color_mt.__index = Color_mt

function Color(r, g, b, a)
    local vr = r or 1
    local vg = g or 1
    local vb = b or 1
    local va = a or 1
    local c = { r = vr, g = vg, b = vb, a = va, R = vr, G = vg, B = vb, A = va }
    c[1] = vr; c[2] = vg; c[3] = vb; c[4] = va
    return setmetatable(c, Color_mt)
end

Color_White = Color(1, 1, 1, 1)
Color_Black = Color(0, 0, 0, 1)
Color_Red = Color(1, 0, 0, 1)
Color_Green = Color(0, 1, 0, 1)
Color_Blue = Color(0, 0, 1, 1)

function Rect(x, y, w, h)
    return { x = x or 0, y = y or 0, w = w or 0, h = h or 0, __type = "Rect" }
end

