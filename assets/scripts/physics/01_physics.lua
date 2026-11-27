-- NOTE: the files of this folder are joined in file name order and run as ONE chunk, "engine/physics" (src/runtime/lua_scripts.h).
-- A 'local' declared in one file is visible in the files after it (and counts toward the chunk's limit of 200 locals); a global is a global of the whole game.
-- Name a new local so that it does not hide one of an earlier file.
--
-- Colliders (PakCollision entities) register themselves when the game sets their flags.  Every
-- tick the moving ones (not IsStatic, with an OnCollisionStart handler -- the Prince) are tested
-- against the colliders whose flags overlap that are near them (PHYS_RANGE along the run; the boxes of
-- colliders that stay where they were put are kept for a few ticks, the far ones are passed by);
-- start / stay / end callbacks are delivered the way the Motion physics engine did.  Shapes are axis
-- aligned boxes in world space; a mesh collider (a ramp) tests its triangles after its box.
-- Also here: the ray casts the Prince's ground probe and the fortune cards' camera ray use.

local colliders = {}
rawset(_G, "__Colliders", colliders)
local hit_log_count = 0

local function defprop(def, name, default, setter_hook)
    def["GET_" .. name] = function(o)
        local v = rawget(o, "_ph_" .. name)
        if v == nil then return default end
        return v
    end
    def["SET_" .. name] = function(o, v)
        rawset(o, "_ph_" .. name, v)
        if setter_hook then setter_hook(o) end
    end
    def.__OverrideSet["GET_" .. name] = true
    def.__OverrideSet["SET_" .. name] = true
end

local function register(o)
    if not rawget(o, "_ph_registered") then
        rawset(o, "_ph_registered", true)
        colliders[#colliders + 1] = o
    end
end

-- For entities whose class never sets a physics property (so nothing registers them) but that are picked with a ray.
rawset(_G, "__PhysRegister", register)

local function flag_set(list)
    local s = {}
    if type(list) == "table" then for _, f in ipairs(list) do s[f] = true end end
    return s
end

local function set_to_list(s)
    local l = {}
    for f in pairs(s) do l[#l + 1] = f end
    table.sort(l)
    return l
end
-- (the flags of a set as an array, made once for each set table: the tick files a collider under each of its flags and a numeric loop is cheaper than pairs)
local list_of = setmetatable({}, { __mode = "k" })
local function flag_list(s)
    local l = list_of[s]
    if not l then
        l = {}
        for f in pairs(s) do l[#l + 1] = f end
        list_of[s] = l
    end
    return l
end

function __PhysicsDefineStub(k, def)
    if k ~= "NativePakMotionCollision" then return false end
    defprop(def, "IsStatic", false, register)
    defprop(def, "IsTrigger", false, register)
    defprop(def, "IsKinematic", false, register)
    defprop(def, "IsUsingCCD", false)
    defprop(def, "PhysicsEnabled", true, register)
    defprop(def, "CollisionFlags", {}, function(o) rawset(o, "_ph_cset", nil); register(o) end)
    defprop(def, "ResponseFlags", {}, function(o) rawset(o, "_ph_rset", nil); register(o) end)
    local function cset(o)
        local s = rawget(o, "_ph_cset")
        if not s then s = flag_set(rawget(o, "_ph_CollisionFlags")); rawset(o, "_ph_cset", s) end
        return s
    end
    local function rset(o)
        local s = rawget(o, "_ph_rset")
        if not s then s = flag_set(rawget(o, "_ph_ResponseFlags")); rawset(o, "_ph_rset", s) end
        return s
    end
    def.__OverrideSet["GET_CollisionMask"] = true
    def.__OverrideSet["GET_ResponseMask"] = true
    def.GET_CollisionMask = function(o) return set_to_list(cset(o)) end
    def.GET_ResponseMask = function(o) return set_to_list(rset(o)) end
    def.AddFlagToCollisionMask = function(o, f) cset(o)[f] = true; register(o) end
    def.RemoveFlagFromCollisionMask = function(o, f) cset(o)[f] = nil end
    def.ContainsCollisionFlag = function(o, f) return cset(o)[f] == true end
    def.AddFlagToResponseMask = function(o, f) rset(o)[f] = true; register(o) end
    def.RemoveFlagFromResponseMask = function(o, f) rset(o)[f] = nil end
    def.ContainsResponseFlag = function(o, f) return rset(o)[f] == true end
    def.KinematicMoveToPosition = function(o, pos) o.Position = pos end
    def.KinematicMoveToTransform = function(o, m) end
    def.OnParameterChange = function(o, ...) end
    return true
end

-- Static mesh colliders (Ramp, MeshCollision): the triangles of the entity's mesh, tested natively.
local mesh_bounds = {}
local function is_mesh(o) return o.CollisionShape == "StaticMesh" end

-- Transform arguments of a mesh collider followed by the extra query values.
local function mesh_args(o, ...)
    local p, q, s = o.Position, o.Orientation, o.Scale or Vector3_UnitScale
    return p.x, p.y, p.z, q and q.x or 0, q and q.y or 0, q and q.z or 0, q and q.w or 1, s.x, s.y, s.z, ...
end

-- Broad phase box of a mesh collider (its rotated, scaled bounding box).
local function mesh_world_box(o)
    local mesh = rawget(o, "_Mesh") or o.Mesh
    if type(mesh) ~= "string" or mesh == "" then return nil end
    local b = mesh_bounds[mesh]
    if b == nil then
        local x0, y0, z0, x1, y1, z1 = __Geom_Bounds(mesh)
        b = x0 and { x0, y0, z0, x1, y1, z1 } or false
        mesh_bounds[mesh] = b
    end
    if not b then return nil end
    local px, py, pz, qx, qy, qz, qw, sx, sy, sz = mesh_args(o)
    local minx, miny, minz, maxx, maxy, maxz = 1e30, 1e30, 1e30, -1e30, -1e30, -1e30
    for i = 0, 7 do
        local lx = (i % 2 == 0 and b[1] or b[4]) * sx
        local ly = (math.floor(i / 2) % 2 == 0 and b[2] or b[5]) * sy
        local lz = (i >= 4 and b[6] or b[3]) * sz
        local tx, ty, tz = 2 * (qy * lz - qz * ly), 2 * (qz * lx - qx * lz), 2 * (qx * ly - qy * lx)
        local wx = lx + qw * tx + (qy * tz - qz * ty)
        local wy = ly + qw * ty + (qz * tx - qx * tz)
        local wz = lz + qw * tz + (qx * ty - qy * tx)
        if wx < minx then minx = wx end
        if wx > maxx then maxx = wx end
        if wy < miny then miny = wy end
        if wy > maxy then maxy = wy end
        if wz < minz then minz = wz end
        if wz > maxz then maxz = wz end
    end
    return px + (minx + maxx) * 0.5, py + (miny + maxy) * 0.5, pz + (minz + maxz) * 0.5,
           (maxx - minx) * 0.5, (maxy - miny) * 0.5, (maxz - minz) * 0.5
end

-- World space box of a collider: cx,cy,cz, hx,hy,hz  (nil when it has no usable shape)
local function world_box(o)
    local shape = o.CollisionShape
    local pos = o.Position
    if not pos then return nil end
    if shape == "StaticMesh" then return mesh_world_box(o) end
    local sc = o.Scale or Vector3_UnitScale
    local scx, scy, scz = sc.x, sc.y, sc.z   -- (numbers: no vector is built for the scale or the size, this runs for every collider every few ticks)
    if shape == "BoundingBox" or shape == "BoundingSphere" then shape = o.BoundingBox end
    if type(shape) ~= "table" then return nil end
    local size = shape.Size
    local off = shape.Offset or Vector3_Zero
    local szx, szy, szz
    if size then szx, szy, szz = size.x, size.y, size.z
    elseif shape.Radius then szx = shape.Radius * 2; szy = szx; szz = szx
    else return nil end
    -- box sizes taken from mesh bounds already include the entity scale
    if shape.Scaled then
        -- The bounds were measured with the entity scale at that moment (often 1: models get their
        -- 0.01 scale after the ingredient set its shape); re-scale to the current entity scale.
        local used = shape.ScaleUsed
        if used then
            scx = (used.x ~= 0) and (scx / used.x) or 1
            scy = (used.y ~= 0) and (scy / used.y) or 1
            scz = (used.z ~= 0) and (scz / used.z) or 1
        else
            scx, scy, scz = 1, 1, 1
        end
    end
    -- A prop thrown by the vortex (the rolling drum, the vehicles) is moved by the bone of its "Throw" animation (MeteorAnim), an arc that
    -- is 2.9 above the track at its highest: the drum crosses the Prince on that arc, with its box above his head, and he ran through it.
    -- While the animation lives the box keeps the height of the landing place (OriginalPosition) and only follows the drum along and across the track.
    local pz = pos.z
    local meteor = rawget(o, "MeteorAnim")
    if meteor and not meteor.IsDestroyed then
        local landing = o.OriginalPosition
        if landing then pz = landing.z end
    end
    return pos.x + off.x * scx, pos.y + off.y * scy, pz + off.z * scz,
           math.abs(szx * scx) * 0.5, math.abs(szy * scy) * 0.5, math.abs(szz * scz) * 0.5
end

local function sets_of(o)
    local cs, rs = rawget(o, "_ph_cset"), rawget(o, "_ph_rset")
    if not cs then cs = flag_set(rawget(o, "_ph_CollisionFlags")); rawset(o, "_ph_cset", cs) end
    if not rs then rs = flag_set(rawget(o, "_ph_ResponseFlags")); rawset(o, "_ph_rset", rs) end
    return cs, rs
end

local function flags_overlap(a, b)
    local ac, ar = sets_of(a)
    local bc, br = sets_of(b)
    -- The Motion engine collides two bodies when the collision flags of one match the response flags of the other
    -- (the Prince's own CollisionNotifier child must not trip triggers meant for the Prince: both only share flag 0).
    for f in pairs(ac) do if br[f] then return true end end
    for f in pairs(bc) do if ar[f] then return true end end
    return false
end

-- Ray cast against the registered colliders (axis aligned boxes): used by the Prince to find the
-- ground below him (Colmap boxes, ramps, barriers).  Ground that is missing under the Prince (pits)
-- makes the game switch him to the falling state.  Returns hits sorted by distance.
function __PhysColliderCount() return #colliders end
-- (debug aid for the [STATE] Fall line: the colliders around a point of the run, nearest first, with their boxes)
function __PhysNear(x, y, z, range, max)
    local out = {}
    for _, b in ipairs(colliders) do
        if not b.IsDestroyed and rawget(b, "_ph_PhysicsEnabled") ~= false then
            local cn = b.ClassName
            if cn ~= "Prince" and cn ~= "CollisionNotifier" then
                local bx, by, bz, hx, hy, hz = world_box(b)
                if bx and math.abs(by - y) <= range + hy and math.abs(bz - z) <= 4 + hz and math.abs(bx - x) <= 3 + hx then
                    out[#out + 1] = { d = math.abs(by - y), s = string.format("%s %s box y %.1f..%.1f x %.1f..%.1f z %.1f..%.1f", tostring(cn), tostring(b.Mesh), by - hy, by + hy, bx - hx, bx + hx, bz - hz, bz + hz) }
                end
            end
        end
    end
    table.sort(out, function(a, c) return a.d < c.d end)
    local lines = {}
    for i = 1, math.min(max or 6, #out) do lines[i] = out[i].s end
    return lines
end

local NO_CULL = os.getenv("TIMERUN_NO_PHYS_CULL") ~= nil   -- (debug aid: every collider every tick, boxes never kept)
local PHYS_RANGE = NO_CULL and 1e9 or 90    -- (along the run, beyond the collider's own half length: a tick is about 2.4 units at full speed, and the farthest a trigger reacts is some tens)
local ray_list, ray_time, ray_y   -- the colliders near the Prince as __PhysicsUpdate worked them out this tick (with their boxes): the rays look at these only

function __PhysRaycast(origin, dir, length)
    local hits = {}
    if not origin or not dir then return hits end
    local ox, oy, oz = origin.x, origin.y, origin.z
    local dx, dy, dz = dir.x, dir.y, dir.z
    length = length or 1000
    local vertical = math.abs(dy) <= 0.001
    -- (only while the list is of this very moment and the ray starts near the Prince: the fortune cards' camera ray, for one, starts far away from the run, and
    -- the list of the last run would not have the cards in it)
    local list = ray_list
    if list and (os.clock() - ray_time > 0.1 or math.abs(oy - ray_y) > PHYS_RANGE) then list = nil end
    local source = list or colliders
    for _, item in ipairs(source) do
        local b, bpy
        if list then b, bpy = item[1], item[2] else b = item; local bp = b.Position; bpy = bp and bp.y end
        -- cheap rejection on the section axis first (before the flags and the class name: most colliders of a long run are far away)
        if bpy and (not vertical or math.abs(bpy - oy) < 40 + (list and item[7] or 0)) and not rawget(b, "IsDestroyed") and rawget(b, "_ph_PhysicsEnabled") ~= false and not rawget(b, "_ph_IsTrigger") then
            local skip
            if list then skip = item[9] or item[10].notifier
            else local cn = b.ClassName; skip = (cn == "Prince" or cn == "CollisionNotifier") end
            if not skip then
                do
                    local bx, by, bz, hx, hy, hz
                    if list then bx, by, bz, hx, hy, hz = item[3], item[4], item[5], item[6], item[7], item[8] else bx, by, bz, hx, hy, hz = world_box(b) end
                    if bx then
                        local hit_z
                        local tmin, tmax = 0, length
                        local ok = true
                        local nrm = { 0, 0, 0 }
                        local function slab(o, d, c, h, axis)
                            if math.abs(d) < 1e-9 then
                                if o < c - h or o > c + h then ok = false end
                            else
                                local t1, t2 = (c - h - o) / d, (c + h - o) / d
                                local near = (t1 < t2) and t1 or t2
                                local far = (t1 < t2) and t2 or t1
                                if near > tmin then tmin = near; nrm = { 0, 0, 0 }; nrm[axis] = (d > 0) and -1 or 1 end
                                if far < tmax then tmax = far end
                                if tmin > tmax then ok = false end
                            end
                        end
                        -- (The boxes of a floor touch each other exactly, and the Prince's positions are multiples of the same grid: a ray at exactly the shared
                        -- edge fell through between two boxes now and then, which made the game think he was in the air (a fall, an automatic roll on flat
                        -- ground).  The boxes are a hair wider along and across the run for the rays.)
                        slab(ox, dx, bx, hx + 0.02, 1)
                        if ok then slab(oy, dy, by, hy + 0.02, 2) end
                        if ok then slab(oz, dz, bz, hz, 3) end
                        if ok and is_mesh(b) then
                            -- the box was only the broad phase: test the triangles
                            local t, nx, ny, nz = __Geom_RayMesh(b.Mesh, mesh_args(b, ox, oy, oz, dx, dy, dz, length))
                            if t then
                                tmin = t
                                nrm = { nx, ny, nz }
                                -- Going down a ramp the surface drops away faster than the game's ground test follows when a frame is long (the jungle slopes fall
                                -- 0.4 per unit of the run, a frame on the phone is 0.5 to 0.6 units, the game accepts 0.2 under his feet): the game saw a fall and an
                                -- automatic roll at the end of a ramp.  A ramp surface up to 0.65 under his feet is the ground he stands on: the distance is the
                                -- one of a surface at his feet, the hit point stays the real surface, so the game puts him down on it (it sets his height to the hit's).
                                if dz < -0.5 and t > 0.4 and t <= 0.85 then
                                    local is_ramp = false
                                    pcall(function() is_ramp = b:HasTag("TagRamp") end)
                                    if is_ramp then
                                        hit_z = oz + dz * t
                                        tmin = 0.2
                                    end
                                end
                            else
                                ok = false
                                -- A ray that starts under the surface of a ramp (the Prince climbing stairs: the surface is higher than the ray's start, which
                                -- is just above his feet) misses it and finds the floor far below, which made the game think he was in the air (a fall, an
                                -- automatic roll).  The ramps' colliders are solid for the game: the surface just above the start counts as the hit, at distance 0.
                                if dz < -0.5 then
                                    local is_ramp = false
                                    pcall(function() is_ramp = b:HasTag("TagRamp") end)
                                    if is_ramp then
                                        local lift = 2.0
                                        local t2, nx2, ny2, nz2 = __Geom_RayMesh(b.Mesh, mesh_args(b, ox, oy, oz + lift, dx, dy, dz, lift + 0.05))
                                        if t2 then
                                            ok = true
                                            tmin = 0
                                            nrm = { nx2, ny2, nz2 }
                                            hit_z = oz + lift + dz * t2
                                        else
                                            -- The ramp meshes are built of pieces with thin slits between them (0.05 to 0.3 wide, diagonal, found in the jungle
                                            -- ones: a ray straight down through a slit finds the floor far below, the game saw a fall and rolled on the flat
                                            -- top of a ramp).  The surface a little ahead or behind the ray closes the slit.
                                            for _, off in ipairs({ 0.15, -0.15, 0.3, -0.3, 0.45, -0.45 }) do
                                                local t3, nx3, ny3, nz3 = __Geom_RayMesh(b.Mesh, mesh_args(b, ox, oy + off, oz, dx, dy, dz, length))
                                                if t3 then
                                                    ok = true
                                                    tmin = t3
                                                    nrm = { nx3, ny3, nz3 }
                                                    break
                                                end
                                            end
                                        end
                                    end
                                end
                            end
                        end
                        if ok and tmin >= 0 and tmin <= length then
                            hits[#hits + 1] = { Entity = b, Distance = tmin, HitPoint = Vector3(ox + dx * tmin, oy + dy * tmin, hit_z or (oz + dz * tmin)), Normal = Vector3(nrm[1], nrm[2], nrm[3]) }
                        end
                    end
                end
            end
        end
    end
    -- Pits are not holes in the ground: the Colmap is continuous and the TagGap boxes laid over it kill
    -- the Prince when touched (CollisionStartWithGap).  The ground probe must keep finding the floor
    -- below a pit, otherwise InAir() reports "on the ground" and a high jump ends over the gap.
    table.sort(hits, function(a, b) return a.Distance < b.Distance end)
    return hits
end

-- Entities that were destroyed stay in the renderer's registries; thousands of dead meshes piled up in a
-- long run and every frame walked them.  Compact the lists now and then.
local purge_ticks = 0
local function purge_dead(listname)
    local list = rawget(_G, listname)
    if type(list) ~= "table" then return end
    local w = 0
    local n = #list
    for r = 1, n do
        local e = list[r]
        if e ~= nil and not rawget(e, "IsDestroyed") then
            w = w + 1
            if w ~= r then list[w] = e end
        end
    end
    for i = n, w + 1, -1 do list[i] = nil end
end

-- (how many ticks the box of a collider that stays where it was put is kept: the floor, the walls, the barriers, the ramps and the triggers; the pick-ups only
-- move when the magnet pulls them)
local static_ticks = { Colmap = 10, Ramp = 10, LaneBlocker = 10, JumpBarrier = 10, RollBarrier = 10, Gap = 10, GapTiled = 10, WallSolid = 10,
    Trigger = 10, MeshCollision = 10, NoCollision = 10, FloorTiled = 10, Coin = 3, PowerUp = 3 }
local PHYS_PRECULL = NO_CULL and 1e9 or 60  -- (a collider longer than this, half of it, is not culled before its box is known)
local void_ticks, off_ticks, off_logged = 0, 0, -100
function __PhysicsUpdate(dt)
    purge_ticks = purge_ticks + 1
    if purge_ticks % 120 == 0 then purge_dead("__ActiveMeshes") end
    for i = #colliders, 1, -1 do
        if rawget(colliders[i], "IsDestroyed") then table.remove(colliders, i) end
    end
    -- The colliders of the sections the run has left behind (and those far ahead) stay in the list for a long time: in a long run there are hundreds of
    -- them, and every tick built a box and a table for each (the frame time of a phone grew with the run until the level changed).  Nothing that can
    -- touch the Prince, a pick-up or an enemy is that far from him: only the colliders within PHYS_RANGE of the Prince along the run are looked at.
    local prince_y
    for _, b in ipairs(colliders) do
        local isp = rawget(b, "_ph_isprince")
        if isp == nil then isp = (b.ClassName == "Prince"); rawset(b, "_ph_isprince", isp) end
        if isp then
            local pp = b.Position
            if pp then
                prince_y = pp.y
                -- A Prince far below every floor of the level (the friend's phone: out of a floating section, falling for ever through the red void with the run
                -- going on) is dead: the gaps kill him when he touches them, and a fall that missed them all must not go on.
                -- (a Prince beside the three lanes of the track, which only a friend's phone has seen: what he was doing is written to the log)
                if pp.x < -0.4 or pp.x > 6.3 then
                    off_ticks = off_ticks + 1
                    if off_ticks == 6 and os.clock() - off_logged > 5 then
                        off_logged = os.clock()
                        local hist = {}
                        for _, h in ipairs(rawget(b, "_stateHist") or {}) do hist[#hist + 1] = string.format("%s %.1fs ago z=%.1f", tostring(h[1]), os.clock() - h[2], h[3] or 0) end
                        print(string.format("[LANE] off the track: x=%.2f y=%.2f z=%.2f lane=%s state=%s before: %s", pp.x, pp.y, pp.z, tostring(b.CurrentLaneNo), tostring(b.CurrentState), table.concat(hist, " <- ")))
                        if __PhysNear then
                            for _, line in ipairs(__PhysNear(pp.x, pp.y, pp.z, 8, 6)) do print("[LANE]    near: " .. line) end
                        end
                    end
                else
                    off_ticks = 0
                end
                if pp.z < -25 then
                    void_ticks = void_ticks + 1
                    if void_ticks == 25 and b.OnDeath and not rawget(b, "_ph_voiddead") then
                        rawset(b, "_ph_voiddead", true)
                        print(string.format("[FALL] void death: x=%.2f y=%.2f z=%.2f", pp.x, pp.y, pp.z))
                        if __PhysNear then
                            for _, line in ipairs(__PhysNear(pp.x, pp.y, pp.z + 30, 30, 8)) do print("[FALL]    near: " .. line) end
                        end
                        pcall(b.OnDeath, b, "DeathByGap")
                    end
                else
                    void_ticks = 0
                    rawset(b, "_ph_voiddead", nil)
                end
            end
            break
        end
    end
    -- No Prince body (the quest complete scene, the menus): nothing is run into any more, and the colliders of the sections that were left only cost time.
    if not prince_y then ray_list = nil; return end
    -- Boxes of every active collider, computed once per tick (a property lookup per pair was the cost).
    local cache = {}
    local nc = 0
    local cache_of = {}
    -- Bodies by flag: two bodies only meet when the collision flags of one match the response flags of the other,
    -- so a body only has to be tested against the ones listed under its own flags.
    local by_coll, by_resp = {}, {}
    local dyn, nd = {}, 0   -- (the bodies that are notified of what they touch: the Prince, the enemies ...; the floor and the pick-ups never are)
    for _, b in ipairs(colliders) do
        if rawget(b, "_ph_PhysicsEnabled") ~= false and not rawget(b, "IsDestroyed") then
            -- The floor, the walls, the barriers, the ramps and the triggers stay where they were put: their boxes are worked out again every few ticks only
            -- (every property read of an entity is a function call, and a long run has hundreds of them), and the ones far from the Prince are passed by at once.
            local wb = rawget(b, "_ph_wb")
            -- A kept box is only good while the collider is where it was: a biome change moves the floor pieces (the friend's logs: the ground probe found a floor
            -- 6.5 below the Prince for the length of the kept box, and he fell through the new one, to roll under it for the rest of the run).  The stored position
            -- is compared with the one the entity has now (a raw read: no property call).
            if wb then
                local pr = rawget(b, "_Position")
                if pr and (pr.x ~= wb[9] or pr.y ~= wb[10] or pr.z ~= wb[11]) then wb = nil; rawset(b, "_ph_wb", nil) end
            end
            local ce
            if wb and wb[8] > purge_ticks then
                -- a kept box: its entry (the same table, with the lists of the flags it is filed under) is the one made with the box, unless the flags changed since
                if math.abs(wb[7] - prince_y) <= PHYS_RANGE + wb[5] then
                    ce = wb[12]
                    if ce and (ce[11] ~= rawget(b, "_ph_cset") or ce[12] ~= rawget(b, "_ph_rset")) then ce = nil end
                    if not ce then
                        local cs, rs = sets_of(b)
                        local info = rawget(b, "_ph_info")
                        if not info then
                            info = { prince = b.ClassName == "Prince", notifier = b.ClassName == "CollisionNotifier", pickup = b:HasTag("TagPickUp"), magnet = b:HasTag("TagPowerUpMagnet"), handler = b.OnCollisionStart ~= nil }
                            rawset(b, "_ph_info", info)
                        end
                        ce = { b, wb[7], wb[1], wb[2], wb[3], wb[4], wb[5], wb[6], info.prince, info, cs, rs, flag_list(cs), flag_list(rs) }
                        wb[12] = ce
                    end
                end
            else
                local bp = b.Position
                if bp then
                    local bpy = bp.y
                    local hold = rawget(b, "_ph_hold")
                    if hold == nil then hold = (not NO_CULL and static_ticks[b.ClassName]) or false; rawset(b, "_ph_hold", hold) end
                    local bx, by, bz, bhx, bhy, bhz = world_box(b)
                    if bx and (math.abs(bpy - prince_y) <= PHYS_RANGE + bhy or rawget(b, "_ph_isprince")) then
                        local info = rawget(b, "_ph_info")
                        if not info then
                            info = { prince = b.ClassName == "Prince", notifier = b.ClassName == "CollisionNotifier", pickup = b:HasTag("TagPickUp"), magnet = b:HasTag("TagPowerUpMagnet"), handler = b.OnCollisionStart ~= nil }
                            rawset(b, "_ph_info", info)
                        end
                        local cs, rs = sets_of(b)
                        ce = { b, bpy, bx, by, bz, bhx, bhy, bhz, info.prince, info, cs, rs, flag_list(cs), flag_list(rs) }
                        if hold then rawset(b, "_ph_wb", { bx, by, bz, bhx, bhy, bhz, bp.y, purge_ticks + hold + (nc % 4), bp.x, bp.y, bp.z, ce }) end   -- (spread: not all at the same tick)
                    elseif bx and hold then
                        rawset(b, "_ph_wb", { bx, by, bz, bhx, bhy, bhz, bp.y, purge_ticks + hold + (nc % 4), bp.x, bp.y, bp.z })   -- (out of reach: the box is kept, the entry is made when it comes near)
                    end
                end
            end
            if ce then
                nc = nc + 1
                cache[nc] = ce
                cache_of[b] = ce
                local info = ce[10]
                if info.handler and not info.pickup and not info.magnet and not rawget(b, "_ph_IsStatic") then nd = nd + 1; dyn[nd] = ce end
                local cl = ce[13]
                for k = 1, #cl do local f = cl[k]; local l = by_coll[f]; if not l then l = {}; by_coll[f] = l end; l[#l + 1] = ce end
                local rl = ce[14]
                for k = 1, #rl do local f = rl[k]; local l = by_resp[f]; if not l then l = {}; by_resp[f] = l end; l[#l + 1] = ce end
            end
        end
    end
    ray_list, ray_time, ray_y = cache, os.clock(), prince_y   -- (the ray casts of the rest of the tick look at these)
    -- The orb magnet is a CollisionNotifier whose OnCollision tells the pick-ups inside its sphere about it, so
    -- the coin can add itself to the attractor.  Done here with a real sphere test.
    for _, mce in ipairs(cache) do
        local m = mce[1]
        if mce[10].magnet then
            local shape = m.CollisionShape
            local pos = m.Position
            if type(shape) == "table" and shape.Radius and pos then
                local off = shape.Offset or Vector3_Zero
                local mx, my, mz = pos.x + off.x, pos.y + off.y, pos.z + off.z
                local r2 = shape.Radius * shape.Radius
                local touching = rawget(m, "_ph_touching")
                if not touching then touching = {}; rawset(m, "_ph_touching", touching) end
                local list = by_resp[4] or {}
                for ci = 1, #list do
                    local ce = list[ci]
                    local c = ce[1]
                    if math.abs(ce[2] - my) < shape.Radius + 2 and ce[10].pickup and not touching[c] and not c.IsDestroyed then
                        local dx, dy, dz = ce[3] - mx, ce[4] - my, ce[5] - mz
                        if dx * dx + dy * dy + dz * dz <= r2 and rawget(c, "_ph_rset") and c._ph_rset[4] then
                            touching[c] = true
                            c:OnCollisionStart(m, Vector3(ce[3], ce[4], ce[5]), Vector3(0, 0, 0))
                            rawset(c, "Active", true)   -- the magnet only moves pick-ups flagged active
                        end
                    end
                end
                for c in pairs(touching) do
                    if c.IsDestroyed or not rawget(c, "_ph_rset") or not c._ph_rset[4] then touching[c] = nil end
                end
            end
        end
    end
    for di = 1, nd do
        local ace = dyn[di]
        local a = ace[1]
        -- (the magnet is handled by the sphere test above; pick-ups are only ever notified)
        if not a.IsDestroyed then
            local ax, ay, az, ahx, ahy, ahz = ace[3], ace[4], ace[5], ace[6], ace[7], ace[8]
            if ax then
                local touching = rawget(a, "_ph_touching")
                if not touching then touching = {}; rawset(a, "_ph_touching", touching) end
                local now = {}
                local events = {}   -- start / stay notifications, delivered after the end notifications of this tick
                local a_prince = ace[9]
                local cands, seen = {}, {}
                -- (only the ones whose box is within reach along the run are candidates: most of the floor and the walls of the level are not)
                local ylim = ahy + 0.25
                local nk = 0
                local acl = ace[13]
                for ak = 1, #acl do
                    local l = by_resp[acl[ak]]
                    if l then for i = 1, #l do
                        local e = l[i]
                        local d = e[4] - ay
                        if d < 0 then d = -d end
                        if d < e[7] + ylim and not seen[e] then seen[e] = true; nk = nk + 1; cands[nk] = e end
                    end end
                end
                local arl = ace[14]
                for ak = 1, #arl do
                    local l = by_coll[arl[ak]]
                    if l then for i = 1, #l do
                        local e = l[i]
                        local d = e[4] - ay
                        if d < 0 then d = -d end
                        if d < e[7] + ylim and not seen[e] then seen[e] = true; nk = nk + 1; cands[nk] = e end
                    end end
                end
                for ci = 1, #cands do
                    local ce = cands[ci]
                    local b = ce[1]
                    -- Colliding with the Prince is reported to the other body by the Prince's own handler (it forwards
                    -- OnCollisionStart / Stay to it): delivering it here as well fired triggers twice.
                    if b ~= a and (a_prince or not ce[9]) and math.abs(ce[4] - ay) < ce[7] + ahy + 0.25 and not b.IsDestroyed and rawget(b, "_ph_PhysicsEnabled") ~= false then
                        do
                            local bx, by, bz, bhx, bhy, bhz = ce[3], ce[4], ce[5], ce[6], ce[7], ce[8]
                            if bx then
                                local dx, dy, dz = ax - bx, ay - by, az - bz
                                local px, py, pz = ahx + bhx - math.abs(dx), ahy + bhy - math.abs(dy), ahz + bhz - math.abs(dz)
                                local mhit, mnormal
                                if px > 0 and py > 0 and pz > 0 and is_mesh(b) then
                                    -- the box was only the broad phase: exact box / triangle test
                                    local cx_, cy_, cz_, nx_, ny_, nz_ = __Geom_BoxMesh(b.Mesh, mesh_args(b, ax, ay, az, ahx, ahy, ahz))
                                    if cx_ then
                                        mhit, mnormal = Vector3(cx_, cy_, cz_), Vector3(-nx_, -ny_, -nz_)
                                    else
                                        px = 0
                                    end
                                end
                                if px > 0 and py > 0 and pz > 0 and flags_overlap(a, b) then
                                    now[b] = true
                                    -- contact normal: axis of least penetration, pointing from b to a
                                    local nx, ny, nz = 0, 0, 0
                                    if px <= py and px <= pz then nx = dx >= 0 and 1 or -1
                                    elseif py <= pz then ny = dy >= 0 and 1 or -1
                                    else nz = dz >= 0 and 1 or -1 end
                                    local hit = Vector3(bx + (nx ~= 0 and (nx * bhx) or dx),
                                                        by + (ny ~= 0 and (ny * bhy) or dy),
                                                        bz + (nz ~= 0 and (nz * bhz) or dz))
                                    -- The Motion engine reports the normal as seen from the moving body, pointing at
                                    -- the other one: landing on top of a block is a Bottom_Collision (normal (0,0,-1)),
                                    -- bumping something ahead a Front_Collision (0,1,0).  Penetration axes above point
                                    -- from b to a, so the normal handed to the game is the opposite.
                                    local normal = Vector3(-nx, -ny, -nz)
                                    if mhit then hit, normal = mhit, mnormal end
                                    events[#events + 1] = { b, hit, normal, bx, by, bz, bhx, bhy, bhz }
                                end
                            end
                        end
                    end
                end
                -- Ends first: moving from one wall piece onto the next reports "end of the first" and "start of the
                -- second" in the same tick; the game keeps a single CanWallRun flag (set on a wall's start, cleared on
                -- its end), so the end has to come first or the wall run is cancelled at every joint.
                -- Also, while any other wall piece is still touched, the end of one is not reported at all: the flag
                -- would go false although the Prince is still on a wall (two pieces overlapping along a long wall),
                -- and the wall run falls after a fraction of a second.
                local wall_still_touched
                for b in pairs(touching) do
                    if not now[b] then
                        touching[b] = nil
                        if rawget(_G, "__PhysDebug") then print("[PHYS] end", tostring(a.ClassName), "<-", tostring(b.ClassName), tostring(b.Position)) end
                        if a.OnCollisionEnd and not b.IsDestroyed then
                            local skip = false
                            if b.HasTag and b:HasTag("TagWallSolid") then
                                if wall_still_touched == nil then
                                    wall_still_touched = false
                                    for x in pairs(now) do
                                        if x ~= b and not x.IsDestroyed and x.HasTag and x:HasTag("TagWallSolid") then wall_still_touched = true; break end
                                    end
                                end
                                skip = wall_still_touched
                                if skip and rawget(_G, "__PhysDebug") then print("[PHYS] wall end skipped (another wall still touched)") end
                            end
                            if not skip then a:OnCollisionEnd(b, Vector3_Zero, Vector3_Zero) end
                        end
                    end
                end
                for ei = 1, #events do
                    local ev = events[ei]
                    local b, hit, normal = ev[1], ev[2], ev[3]
                    if not b.IsDestroyed then
                        if not touching[b] then
                            touching[b] = true
                            if rawget(_G, "__PhysDebug") then
                                print("[PHYS] start", tostring(a.ClassName), "<-", tostring(b.ClassName), tostring(b.Position), "n", tostring(normal), "a", tostring(a.Position), "box", string.format("a(%.2f,%.2f,%.2f h%.2f,%.2f,%.2f) b(%.2f,%.2f,%.2f h%.2f,%.2f,%.2f)", ax, ay, az, ahx, ahy, ahz, ev[4], ev[5], ev[6], ev[7], ev[8], ev[9]))
                            end
                            if a_prince and hit_log_count < 600 and b.HasTag and not b:HasTag("TagPickUp") and not b:HasTag("TagTrigger") then
                                -- Which obstacle killed the Prince (an "invisible" one shows up here without a drawn mesh).
                                hit_log_count = hit_log_count + 1
                                local active = rawget(_G, "__ActiveMeshes")
                                local drawn = false
                                if active then for ai = 1, #active do if active[ai] == b then drawn = true; break end end end
                                local tags = {}
                                for _, t in ipairs({ "TagLaneBlocker", "TagRollBarrier", "TagJumpBarrier", "TagGap", "TagWallSolid", "TagRamp", "TagJumpPad", "TagEnemy" }) do
                                    if b:HasTag(t) then tags[#tags + 1] = t end
                                end
                                print("[HIT] Prince <-", tostring(b.ClassName), table.concat(tags, ","), "pos", tostring(b.Position), "prince", tostring(a.Position),
                                      "mesh", tostring(b.Mesh), "drawn", tostring(drawn), "visible", tostring(rawget(b, "Visible")), "normal", tostring(normal))
                            end
                            a:OnCollisionStart(b, hit, normal)
                        elseif a.OnCollisionStay then
                            a:OnCollisionStay(b, hit, normal)
                        end
                        if a.IsDestroyed then break end
                    end
                end
            end
        end
    end
end
