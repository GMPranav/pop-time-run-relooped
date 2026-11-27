-- NOTE: the files of this folder are joined in file name order and run as ONE chunk, "engine/edge_anim" (src/runtime/lua_scripts.h).
-- A 'local' declared in one file is visible in the files after it (and counts toward the chunk's limit of 200 locals); a global is a global of the whole game.
-- Name a new local so that it does not hide one of an earlier file.
--
-- Lua side of the Edge animation runtime: the NativeEdge* classes of the Spark2 engine
-- (animation nodes, leaf players, the PakEdgeAnimation skeleton owner).  Node state lives in
-- the Lua entities; the heavy lifting (decoding, blending, skinning matrices) happens in
-- src/render/skeletal.cpp through the __Edge_* functions.

local KIND_LEAF, KIND_LINEAR, KIND_ADDITIVE = 1, 2, 3

local edge_objects = {}
rawset(_G, "__EdgeAnimObjects", edge_objects)

-- The kind is fixed by the node's class; o.EdgeIsLeaf goes through the whole class chain, so cache it
-- (nodes are ticked for every animated entity every frame).
local function node_kind(o)
    local k = rawget(o, "_EdgeKind")
    if k then return k end
    if o.EdgeIsLeaf then k = KIND_LEAF
    elseif o.EdgeIsAdditive then k = KIND_ADDITIVE
    else k = KIND_LINEAR end
    rawset(o, "_EdgeKind", k)
    return k
end

local function clamp01(v) if v < 0 then return 0 elseif v > 1 then return 1 end return v end

-- Propagates the owning PakEdgeAnimation entity to every node of a tree.
local function bind_tree(node, owner)
    if type(node) ~= "table" then return end
    rawset(node, "_EdgeOwner", owner)
    local subs = rawget(node, "_Subnodes")
    if subs then for _, s in ipairs(subs) do bind_tree(s, owner) end end
end

local function leaf_info(o)
    local name = rawget(o, "_Animation")
    if name ~= rawget(o, "_edgeInfoName") then
        rawset(o, "_edgeInfoName", name)
        local d, fps, nf = nil, nil, nil
        if type(name) == "string" and name ~= "" then d, fps, nf = __Edge_AnimInfo(name) end
        rawset(o, "_edgeDur", d or 0)
        rawset(o, "_edgeFps", fps or 30)
        rawset(o, "_edgeFrames", nf or 0)
    end
    return rawget(o, "_edgeDur"), rawget(o, "_edgeFps"), rawget(o, "_edgeFrames")
end

local function leaf_rate(o)
    local dur = leaf_info(o)
    local speed = rawget(o, "_AnimationSpeed") or 1.0
    local ov = rawget(o, "_AnimationDurationOverride")
    if ov and ov > 0 and dur and dur > 0 then speed = speed * (dur / ov) end
    return speed
end

local function tick_node(o, dt)
    local kind = node_kind(o)
    if kind == KIND_LEAF then
        if rawget(o, "_State") ~= "Play" then return end
        local dur = leaf_info(o)
        local t = (rawget(o, "_AnimationTime") or 0) + dt * leaf_rate(o)
        if dur > 0 then
            if t >= dur then
                if rawget(o, "_Loop") then
                    t = t % dur
                else
                    t = dur
                    rawset(o, "_State", "Stop")
                    rawset(o, "_edgeEnded", true)
                end
            elseif t < 0 then
                if rawget(o, "_Loop") then t = t % dur else t = 0; rawset(o, "_State", "Stop") end
            end
        end
        rawset(o, "_AnimationTime", t)
        if rawget(o, "_edgeEnded") then
            rawset(o, "_edgeEnded", nil)
            if o.OnAnimationEnd then o:OnAnimationEnd() end
        end
    else
        local subs = rawget(o, "_Subnodes")
        if subs then for _, s in ipairs(subs) do tick_node(s, dt) end end
    end
end

local function build_node(o)
    local kind = node_kind(o)
    local n = { k = kind, w = rawget(o, "_Weight") or 1.0 }
    if kind == KIND_LEAF then
        n.a = rawget(o, "_Animation")
        n.t = rawget(o, "_AnimationTime") or 0
    else
        local c = {}
        local subs = rawget(o, "_Subnodes")
        if subs then
            for _, s in ipairs(subs) do
                if rawget(s, "_Enable") ~= false and (rawget(s, "_Weight") or 1.0) > 0 then c[#c + 1] = build_node(s) end
            end
        end
        n.c = c
    end
    return n
end

-- (the pose of every bone as a table, made when asked for: the game's FasterQueryableAnimation asked for the whole skeleton of every animated model once a
-- frame and then read a few bones of it -- about 560 bones and 2000 small tables a frame in a menu, a third of the Lua time there.  Each bone is made on
-- its first read, from the pose of that moment.)
local lazy_bone_mt = {
    __index = function(t, j)
        if type(j) ~= "number" then return nil end
        local px, py, pz, qx, qy, qz, qw, sx, sy, sz = __Edge_Bone(rawget(t, "__id"), j, rawget(t, "__space"))
        if not px then return nil end
        local e = { Position = Vector3(px, py, pz), Orientation = Quaternion(qw, qx, qy, qz), Scale = Vector3(sx, sy, sz) }
        rawset(t, j, e)
        return e
    end
}
local function bone_table(owner, space)
    local id = owner and rawget(owner, "_EdgeId")
    local t = {}
    if not id then return t end
    t.__id = id
    t.__space = space
    return setmetatable(t, lazy_bone_mt)
end

local function one_bone(owner, j, space)
    local id = owner and rawget(owner, "_EdgeId")
    if not id or j == nil or j < 0 then
        return { Position = Vector3_Zero, Orientation = Quaternion_Identity, Scale = Vector3_UnitScale }
    end
    local px, py, pz, qx, qy, qz, qw, sx, sy, sz = __Edge_Bone(id, j, space)
    if not px then return { Position = Vector3_Zero, Orientation = Quaternion_Identity, Scale = Vector3_UnitScale } end
    return { Position = Vector3(px, py, pz), Orientation = Quaternion(qw, qx, qy, qz), Scale = Vector3(sx, sy, sz) }
end

local function defprop(def, name, getter, setter)
    def["GET_" .. name] = getter
    def["SET_" .. name] = setter
    def.__OverrideSet["GET_" .. name] = true
    def.__OverrideSet["SET_" .. name] = true
end

-- Members shared by all animation node classes (leaf players, branches, generic nodes).
local function define_node(def, kind)
    if kind == KIND_LEAF then def.EdgeIsLeaf = true elseif kind == KIND_ADDITIVE then def.EdgeIsAdditive = true end
    defprop(def, "Enable", function(o) return rawget(o, "_Enable") ~= false end, function(o, v) rawset(o, "_Enable", v) end)
    defprop(def, "Loop", function(o) return rawget(o, "_Loop") == true end, function(o, v) rawset(o, "_Loop", v and true or false) end)
    defprop(def, "ParentNode", function(o) return rawget(o, "_ParentNode") end, function(o, p) rawset(o, "_ParentNode", p) end)
    defprop(def, "Weight", function(o) local w = rawget(o, "_Weight"); if w == nil then return 1.0 end return w end,
        function(o, w) rawset(o, "_Weight", w) end)
    def.__OverrideSet["GET_IsPlaying"] = true
    def.__OverrideSet["GET_IsPaused"] = true
    def.__OverrideSet["GET_IsStopped"] = true
    def.GET_IsPlaying = function(o)
        if node_kind(o) == KIND_LEAF then return rawget(o, "_State") == "Play" end
        local subs = rawget(o, "_Subnodes")
        if subs then for _, s in ipairs(subs) do if s.IsPlaying then return true end end end
        return false
    end
    def.GET_IsPaused = function(o) return rawget(o, "_State") == "Pause" end
    def.GET_IsStopped = function(o)
        if node_kind(o) == KIND_LEAF then local s = rawget(o, "_State"); return s == nil or s == "Stop" end
        return not o.IsPlaying and not o.IsPaused
    end

    local function each_node(o, fn)
        fn(o)
        local subs = rawget(o, "_Subnodes")
        if subs then for _, s in ipairs(subs) do each_node(s, fn) end end
    end
    def.Play = function(o) each_node(o, function(n) if node_kind(n) == KIND_LEAF then rawset(n, "_State", "Play") end end) end
    def.Resume = def.Play
    def.Pause = function(o) each_node(o, function(n) if node_kind(n) == KIND_LEAF and rawget(n, "_State") == "Play" then rawset(n, "_State", "Pause") end end) end
    def.Stop = function(o) each_node(o, function(n) if node_kind(n) == KIND_LEAF then rawset(n, "_State", "Stop"); rawset(n, "_AnimationTime", 0) end end) end
    def.Reset = function(o) each_node(o, function(n) if node_kind(n) == KIND_LEAF then rawset(n, "_AnimationTime", 0) end end) end

    -- tree structure (1-based like the Lua tree helpers expect)
    def.GetSubnodeCount = function(o) local s = rawget(o, "_Subnodes"); return s and #s or 0 end
    def.GetSubnode = function(o, i) local s = rawget(o, "_Subnodes"); return s and s[i] end
    def.AddSubnode = function(o, sub, weight)
        local subs = rawget(o, "_Subnodes")
        if not subs then subs = {}; rawset(o, "_Subnodes", subs) end
        subs[#subs + 1] = sub
        rawset(sub, "_ParentNode", o)
        if weight ~= nil then rawset(sub, "_Weight", weight) end
        bind_tree(sub, rawget(o, "_EdgeOwner"))
    end
    def.RemoveSubnode = function(o, sub)
        local subs = rawget(o, "_Subnodes")
        if subs then
            for i, s in ipairs(subs) do
                if s == sub then table.remove(subs, i); break end
            end
        end
        rawset(sub, "_ParentNode", nil)
    end
    def.DeleteSubnode = def.RemoveSubnode
    def.NormalizeSubnodes = function(o)
        local subs = rawget(o, "_Subnodes")
        if not subs then return end
        local sum = 0
        for _, s in ipairs(subs) do sum = sum + (rawget(s, "_Weight") or 1.0) end
        if sum > 0 then
            for _, s in ipairs(subs) do rawset(s, "_Weight", (rawget(s, "_Weight") or 1.0) / sum) end
        end
    end
    def.NormalizeSubnodesExcept = function(o, except)
        local subs = rawget(o, "_Subnodes")
        if not subs then return end
        local keep = (except and rawget(except, "_Weight")) or 0
        local sum = 0
        for _, s in ipairs(subs) do if s ~= except then sum = sum + (rawget(s, "_Weight") or 1.0) end end
        local target = 1.0 - keep
        if target < 0 then target = 0 end
        if sum > 0 then
            for _, s in ipairs(subs) do
                if s ~= except then rawset(s, "_Weight", (rawget(s, "_Weight") or 1.0) / sum * target) end
            end
        end
    end
    def.SetWeightAndNormalizeParent = function(o, w)
        w = clamp01(w)
        rawset(o, "_Weight", w)
        local parent = rawget(o, "_ParentNode")
        if parent then parent:NormalizeSubnodesExcept(o) end
    end

    -- pose queries (the pose is owned by the PakEdgeAnimation entity the tree is bound to)
    def.GetBonesTransform = function(o, space) return bone_table(rawget(o, "_EdgeOwner"), space or "Entity") end
    def.GetBoneTransform = function(o, j, space) return one_bone(rawget(o, "_EdgeOwner"), j, space or "Entity") end
    def.GetBoneTransformByName = function(o, name, space)
        local owner = rawget(o, "_EdgeOwner")
        local id = owner and rawget(owner, "_EdgeId")
        return one_bone(owner, id and __Edge_FindJoint(id, name) or -1, space or "Entity")
    end
    def.GetIndexOfJointNamed = function(o, name)
        local owner = rawget(o, "_EdgeOwner")
        local id = owner and rawget(owner, "_EdgeId")
        return id and __Edge_FindJoint(id, name) or -1
    end
end

local function define_leaf(def)
    defprop(def, "Animation", function(o) return rawget(o, "_Animation") end, function(o, v) rawset(o, "_Animation", v) end)
    defprop(def, "AnimationDuration", function(o)
            local ov = rawget(o, "_AnimationDurationOverride")
            if ov then return ov end
            local d = leaf_info(o)
            return d and d > 0 and d or 1.0
        end,
        function(o, v) rawset(o, "_AnimationDurationOverride", v) end)
    defprop(def, "AnimationSpeed", function(o) return rawget(o, "_AnimationSpeed") or 1.0 end, function(o, v) rawset(o, "_AnimationSpeed", v) end)
    defprop(def, "AnimationTime", function(o) return rawget(o, "_AnimationTime") or 0.0 end,
        function(o, v)
            local d = leaf_info(o)
            if v < 0 then v = 0 end
            if d > 0 and v > d then v = d end
            rawset(o, "_AnimationTime", v)
        end)
    defprop(def, "AnimationFrame", function(o)
            local _, fps = leaf_info(o)
            return math.floor((rawget(o, "_AnimationTime") or 0) * fps + 0.5)
        end,
        function(o, v)
            local _, fps = leaf_info(o)
            rawset(o, "_AnimationTime", v / fps)
        end)
    def.__OverrideSet["GET_AnimationState"] = true
    def.GET_AnimationState = function(o) return rawget(o, "_State") or "Stop" end
    def.__OverrideSet["GET_NumberFrames"] = true
    def.GET_NumberFrames = function(o) local _, _, nf = leaf_info(o); return nf end
end

function __EdgeDefineStub(k, def)
    if k == "NativeEdgeAnimationLeaf" or k == "NativeEdgeAnimationPose" then
        define_node(def, KIND_LEAF)
        define_leaf(def)
    elseif k == "NativeEdgeAnimationLinearBlendingBranch" or k == "NativeEdgeAnimationBranch" or k == "NativeEdgeAnimationSequentialBranch" then
        define_node(def, KIND_LINEAR)
        def.__OverrideSet["GET_SubnodeList"] = true
        def.GET_SubnodeList = function(o)
            local s = rawget(o, "_Subnodes")
            if not s then s = {}; rawset(o, "_Subnodes", s) end
            return s
        end
    elseif k == "NativeEdgeAnimationAdditiveBranch" then
        define_node(def, KIND_ADDITIVE)
        def.__OverrideSet["GET_SubnodeList"] = true
        def.GET_SubnodeList = function(o)
            local s = rawget(o, "_Subnodes")
            if not s then s = {}; rawset(o, "_Subnodes", s) end
            return s
        end
    elseif k == "NativeEdgeAnimationNode" then
        define_node(def, KIND_LINEAR)
    elseif k == "NativeEdgePakEdgeAnimation" then
        local function set_skeleton(o, name)
            local old = rawget(o, "_EdgeId")
            -- Assigning the skeleton the entity already has (the scripts do it on every PlayAnimation) must not throw
            -- the pose away: a new instance is in its bind pose until the next animation update, and was drawn like that.
            if old and rawget(o, "_Skeleton") == name then return end
            if old then __Edge_FreeInstance(old); rawset(o, "_EdgeId", nil); rawset(o, "__EdgeInst", nil) end
            rawset(o, "_Skeleton", name)
            if type(name) == "string" and name ~= "" then
                local id = __Edge_NewInstance(name)
                if id then
                    rawset(o, "_EdgeId", id)
                    rawset(o, "__EdgeInst", id)
                    if not rawget(o, "_edgeRegistered") then
                        rawset(o, "_edgeRegistered", true)
                        edge_objects[#edge_objects + 1] = o
                    end
                end
            end
            local root = rawget(o, "_RootNode")
            if root then bind_tree(root, o) end
            -- A different skeleton assigned mid-frame (after this frame's animation update) would also be drawn in
            -- its bind pose once: pose it from the current tree right away.
            local id = rawget(o, "_EdgeId")
            if id and root then __Edge_Eval(id, build_node(root), rawget(o, "_PreventMove")) end
        end
        defprop(def, "Skeleton", function(o) return rawget(o, "_Skeleton") or "" end, set_skeleton)
        local function set_root(o, node)
            rawset(o, "_RootNode", node)
            bind_tree(node, o)
            if not rawget(o, "_edgeRegistered") and rawget(o, "_EdgeId") then
                rawset(o, "_edgeRegistered", true)
                edge_objects[#edge_objects + 1] = o
            end
        end
        defprop(def, "RootNode", function(o) return rawget(o, "_RootNode") end, set_root)
        def.SetRootNode = set_root
        def.GetRootNode = function(o) return rawget(o, "_RootNode") end
        -- (frame, ...): jump the animations that are playing to a frame.  The scripts call it right after Play() on a
        -- node with frame 0, to restart it: Play() alone leaves a finished clip at its last frame, where it stops again.
        def.SetAnimationAt = function(o, frame)
            local function seek(n)
                if node_kind(n) == KIND_LEAF then
                    if rawget(n, "_State") == "Play" then
                        local _, fps = leaf_info(n)
                        rawset(n, "_AnimationTime", (frame or 0) / (fps or 30))
                    end
                    return
                end
                local subs = rawget(n, "_Subnodes")
                if subs then for _, s in ipairs(subs) do seek(s) end end
            end
            local root = rawget(o, "_RootNode")
            if root then seek(root) end
        end
        defprop(def, "PreventAnimFromMoving", function(o) return rawget(o, "_PreventMove") == true end,
            function(o, v) rawset(o, "_PreventMove", v and true or false) end)
        defprop(def, "MagicBox", function(o) return rawget(o, "_PreventMove") == true end,
            function(o, v) rawset(o, "_PreventMove", v and true or false) end)
        def.__OverrideSet["GET_SkeletonFileName"] = true
        def.__OverrideSet["SET_SkeletonFileName"] = true
        def.GET_SkeletonFileName = function(o) return (rawget(o, "_Skeleton") or "") .. ".skel_v2" end
        def.SET_SkeletonFileName = function(o, v) end
        def.SetReferencePose = function(o, name) rawset(o, "_ReferencePose", name) end
        def.GetJointsCount = function(o) local id = rawget(o, "_EdgeId"); return id and __Edge_BoneCount(id) or 0 end
        def.GetParentJointId = function(o, idx) local id = rawget(o, "_EdgeId"); return id and __Edge_Parent(id, idx) or -1 end
        def.GetIndexOfJointNamed = function(o, name) local id = rawget(o, "_EdgeId"); return id and __Edge_FindJoint(id, name) or -1 end
        def.GetBonesTransform = function(o, space) return bone_table(o, space or "Entity") end
        def.GetBoneTransform = function(o, j, space) return one_bone(o, j, space or "Entity") end
        def.GetBoneTransformByName = function(o, name, space)
            local id = rawget(o, "_EdgeId")
            return one_bone(o, id and __Edge_FindJoint(id, name) or -1, space or "Entity")
        end
        -- World position of a point given in the space of a bone (the sword trails: the weapon's blade ends). The bone's
        -- model-space matrix places it in the skeleton, the entity's own transform in the world (a matrix handed to
        -- SetTransformMatrix is kept decomposed in _tmRender).
        local function rotate(qx, qy, qz, qw, x, y, z)
            local tx, ty, tz = 2 * (qy * z - qz * y), 2 * (qz * x - qx * z), 2 * (qx * y - qy * x)
            return x + qw * tx + (qy * tz - qz * ty), y + qw * ty + (qz * tx - qx * tz), z + qw * tz + (qx * ty - qy * tx)
        end
        local function world_position(o, bone, offset)
            local id = rawget(o, "_EdgeId")
            local j = (id and type(bone) == "string") and __Edge_FindJoint(id, bone) or -1
            if j < 0 then return Vector3(0, 0, 0) end
            local px, py, pz, qx, qy, qz, qw, sx, sy, sz = __Edge_Bone(id, j, "Entity")
            offset = offset or Vector3_Zero
            -- (the offsets are in the units of the model, whatever scale the bone itself carries: Elika's orb bone has 17)
            local lx, ly, lz = rotate(qx, qy, qz, qw, offset.x, offset.y, offset.z)
            lx, ly, lz = lx + px, ly + py, lz + pz
            local eqx, eqy, eqz, eqw, esx, esy, esz
            local tm = rawget(o, "_tmRender")
            if tm then
                eqx, eqy, eqz, eqw, esx, esy, esz = tm[1], tm[2], tm[3], tm[4], tm[5], tm[6], tm[7]
            else
                local q, s = o.Orientation or Quaternion_Identity, o.Scale or Vector3_UnitScale
                eqx, eqy, eqz, eqw, esx, esy, esz = q.x, q.y, q.z, q.w, s.x, s.y, s.z
            end
            local wx, wy, wz = rotate(eqx, eqy, eqz, eqw, lx * esx, ly * esy, lz * esz)
            local pos = o.Position or Vector3_Zero
            return Vector3(pos.x + wx, pos.y + wy, pos.z + wz)
        end
        def.GetWorldPosition = world_position
        rawset(_G, "__Edge_WorldPosition", world_position)   -- ShopPrinceWeapon takes it from here (class_overrides); the animated classes that mix in FasterQueryableAnimation have their own
        def.Play = function(o) end
        def.Stop = function(o) end
        def.Pause = function(o) end
        def.Resume = function(o) end
    elseif k == "NativeEdgeAnimationManager" then
        def.Update = function(o, dt) end
        def.RegisterAnimationTree = function(o, tree) end
        def.UnregisterAnimationTree = function(o, tree) end
    end
end

-- Developer aid (--log-anims): one line per animation that has played on a leaf node, when it is replaced: the owner,
-- the animation, its length in the file, the speed it ran at and how many simulation steps (1/60 s) it was playing.
local anim_tick = 0
local function log_leaf_play(o, owner)
    local kind = node_kind(o)
    if kind == KIND_LEAF then
        local name = rawget(o, "_Animation")
        local rec = rawget(o, "_logRec")
        local playing = rawget(o, "_State") == "Play"
        if rec and (rec.name ~= name or not playing) then
            print(string.format("[ANIM] %s %s dur=%.3f speed=%.3f steps=%d (%.3fs) at tick %d", tostring(rec.owner), tostring(rec.name), rec.dur or 0, rec.rate or 1, rec.steps, rec.steps / 60, anim_tick))
            rawset(o, "_logRec", nil)
            rec = nil
        end
        if playing and name and name ~= "" then
            if not rec then
                rec = { name = name, owner = owner, dur = leaf_info(o), rate = leaf_rate(o), steps = 0 }
                rawset(o, "_logRec", rec)
            end
            rec.steps = rec.steps + 1
            rec.rate = leaf_rate(o)
        end
    else
        local subs = rawget(o, "_Subnodes")
        if subs then for _, s in ipairs(subs) do log_leaf_play(s, owner) end end
    end
end

-- Debug aid (TIMERUN_WEAPON_MARKERS=1, drawn by the renderer): the points a Prince's weapon is placed from, as a flat list x, y, z, r, g, b
function __WeaponMarkers()
    local out = {}
    local function add(x, y, z, r, g, b) out[#out + 1] = x; out[#out + 1] = y; out[#out + 1] = z; out[#out + 1] = r; out[#out + 1] = g; out[#out + 1] = b end
    for i = 1, #edge_objects do
        local o = edge_objects[i]
        local ws = rawget(o, "Weapon")
        if type(ws) == "table" and #ws > 0 and rawget(o, "ShowWeaponInHand") and not o.IsDestroyed and o.Visible then
            local p = o.Position
            add(p.x, p.y, p.z, 1, 1, 1)
            for _, w in ipairs(ws) do
                if w.Visible and not w.IsDestroyed then
                    local bone = w.PrinceWpnAttachBone
                    if bone and __Edge_WorldPosition then
                        local h = __Edge_WorldPosition(o, bone, Vector3_Zero)
                        add(h.x, h.y, h.z, 0, 1, 0)
                    end
                    local wp = w.Position
                    add(wp.x, wp.y, wp.z, 1, 0, 0)
                    local id, tm = rawget(w, "_EdgeId"), rawget(w, "_tmRender")
                    if id and tm and __Edge_BoneCount(id) > 1 then
                        local bx, by, bz = __Edge_Bone(id, 1, "Entity")
                        local function rot(qx, qy, qz, qw, x, y, z)
                            local tx, ty, tz = 2 * (qy * z - qz * y), 2 * (qz * x - qx * z), 2 * (qx * y - qy * x)
                            return x + qw * tx + (qy * tz - qz * ty), y + qw * ty + (qz * tx - qx * tz), z + qw * tz + (qx * ty - qy * tx)
                        end
                        local rx, ry, rz = rot(tm[1], tm[2], tm[3], tm[4], bx * tm[5], by * tm[6], bz * tm[7])
                        add(wp.x + rx, wp.y + ry, wp.z + rz, 0.2, 0.4, 1)
                    end
                end
            end
        end
    end
    return out
end

-- Advances every animation tree and refreshes the skinning matrices (called once per frame).
-- the weapon's animation node to play for the weapon clip that goes with a Prince clip (char_animclip_<x>_weapon_<this> / wpn_animclip_<x>_weapon_<this>)
local weapon_node_for = { trailing = "WeaponTrailing", slide = "WeaponSlide", slide_slash = "WeaponSlideSlash", jump_slash = "WeaponJumpSlash" }
function __EdgeAnimUpdate(dt)
    anim_tick = anim_tick + 1
    -- An attack animation was started on a model that holds weapons (00_index.lua, AnimationBase): the weapons must be playing theirs by now
    local checks = rawget(_G, "__WeaponChecks")
    if checks and #checks > 0 then
        for i = #checks, 1, -1 do
            local c = checks[i]
            checks[i] = nil
            pcall(function()
                if c.model.IsDestroyed then return end
                for _, w in ipairs(c.weapons) do
                    -- (a weapon keeps the node it plays in currentNode; its animation is named wpn_animclip_prince<N>_weapon<M>_<jump_slash | slide | slide_slash | trailing>)
                    local node = rawget(w, "currentNode") or w.currentNode
                    local cur = node and (rawget(node, "Animation") or rawget(node, "_Animation"))
                    if type(cur) == "string" and not w.IsDestroyed and cur:sub(-#c.suffix) ~= c.suffix then
                        if rawget(_G, "__LogAnims") then print(string.format("[WEAPON] sync: a weapon was not playing %s, tick=%s", c.wname, tostring(anim_tick))) end
                        w:PlayAnimation(c.wname, c.model.CurrentAnimationSpeed or 1.0, false)
                    end
                end
            end)
        end
    end
    local log_anims = rawget(_G, "__LogAnims")
    if log_anims then rawset(_G, "__AnimTick", anim_tick) end
    -- A weapon in the hand plays the clip that matches the Prince's (char_animclip_<x> / wpn_animclip_<x>), started together with it and from then on at the
    -- same time.  A rewind puts the Prince's clip back to the time it had while the weapon's goes on: its sword is off his hand until the next clip starts.
    -- The weapon's clip is set to the Prince's time when they differ.
    for i = 1, #edge_objects do
        local o = edge_objects[i]
        local ws = rawget(o, "Weapon")
        -- The weapons of the Prince of a run are drawn with the world's bend and twist, like the Prince himself (the level's curvature and slope move both the same way).
        -- The weapon class gives its weapons neutral values (the shop and the menu have no bend, and the world's values left over from a run pulled a weapon off its
        -- hand there): in a run those are taken away, or the weapon stays where the straight world has it while his hand moves with the bend, and the sword is off the
        -- hand by an amount that changes with the curve of the level.
        if type(ws) == "table" and o.ClassName == "PrinceAnimation" then
            for _, w in ipairs(ws) do
                if not rawget(w, "_bendCleared") then
                    local sp = rawget(w, "_shaderParams")
                    if sp then sp.u_BendParameters = nil; sp.u_TwistPosition = nil end
                    rawset(w, "_bendCleared", true)
                end
            end
        end
        if type(ws) == "table" and #ws > 0 and rawget(o, "ShowWeaponInHand") and not o.IsDestroyed then
            local ok, pn = pcall(function() return o.CurrentNode end)
            local pa = ok and type(pn) == "table" and rawget(pn, "_Animation")
            if type(pa) == "string" and pa:sub(1, 14) == "char_animclip_" and rawget(pn, "_State") == "Play" then
                -- (the weapon's clip of the same move: wpn_animclip_<prince>_weapon[_<n>]_<move>, with the number of the weapon for the second and third of a character)
                local pid = pa:match("^char_animclip_(prince%d+)_weapon_")
                local move = pa:match("_weapon_([a-z_]+)$")
                local function matches(cur)
                    return type(cur) == "string" and pid ~= nil and move ~= nil and cur:find("^wpn_animclip_" .. pid .. "_weapon") ~= nil and cur:sub(-(#move + 1)) == "_" .. move
                end
                local tp = rawget(pn, "_AnimationTime") or 0
                -- The weapon must be on the clip that matches the Prince's: a rewind can put him back into a run (or an attack) without the request the game makes to
                -- the weapon, which then stays in the last pose of its previous clip (a slide's: the sword hung down) until the next request.
                local nodename = weapon_node_for[pa:match("_weapon_([a-z_]+)$") or ""]
                -- A Prince who runs with the weapon clip (char_animclip_<x>_weapon_trailing) holds his sword: if it is hidden for a while (after a revive the game does
                -- not show it again until the next fight starts), it is shown, as when a fight starts.
                if nodename then
                    for _, w in ipairs(ws) do
                        if w.Visible == false and not w.IsDestroyed and nodename == "WeaponTrailing" then
                            local n = (rawget(w, "_hiddenTicks") or 0) + 1
                            rawset(w, "_hiddenTicks", n)
                            if n == 12 then
                                if log_anims then print(string.format("[WEAPON] shown again: the Prince runs with his weapon clip but the sword was hidden, tick=%d", anim_tick)) end
                                pcall(function() w:ShowWeaponOnCombatStart() end)
                            end
                        else
                            rawset(w, "_hiddenTicks", 0)
                        end
                    end
                end
                if nodename then
                    for _, w in ipairs(ws) do
                        local wn0 = rawget(w, "currentNode")
                        local cur0 = type(wn0) == "table" and rawget(wn0, "_Animation")
                        if not matches(cur0) and not w.IsDestroyed then
                            if log_anims then print(string.format("[WEAPON] clip sync: a weapon was on %s while the Prince plays %s, tick=%d", tostring(cur0), pa, anim_tick)) end
                            pcall(function() w:PlayAnimation(nodename, o.CurrentAnimationSpeed or 1.0, nodename == "WeaponTrailing") end)
                        end
                    end
                end
                for _, w in ipairs(ws) do
                    local wn = rawget(w, "currentNode")
                    if type(wn) == "table" and matches(rawget(wn, "_Animation")) and rawget(wn, "_State") == "Play" then
                        local tw = rawget(wn, "_AnimationTime") or 0
                        if math.abs(tp - tw) > 0.03 then
                            if log_anims then print(string.format("[WEAPON] time sync: %s at %.3f, the Prince's at %.3f, tick=%d", tostring(rawget(wn, "_Animation")), tw, tp, anim_tick)) end
                            rawset(wn, "_AnimationTime", tp)
                        end
                    end
                end
            end
        end
    end
    for i = #edge_objects, 1, -1 do
        local o = edge_objects[i]
        if o.IsDestroyed then
            local id = rawget(o, "_EdgeId")
            if id then __Edge_FreeInstance(id) end
            rawset(o, "_EdgeId", nil)
            rawset(o, "__EdgeInst", nil)
            table.remove(edge_objects, i)
        else
            local id = rawget(o, "_EdgeId")
            local root = rawget(o, "_RootNode")
            if id and root then
                tick_node(root, dt)
                if log_anims then log_leaf_play(root, tostring(rawget(o, "_Skeleton"))) end
                __Edge_Eval(id, build_node(root), rawget(o, "_PreventMove"))
            end
        end
    end
end
