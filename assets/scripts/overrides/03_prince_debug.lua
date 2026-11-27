-- Class overrides, part 3 of 11 (the files of this folder are joined and run as one chunk, "engine/overrides"; the index is 00_index.lua):
-- The --log-anims reports of the Prince and his attacks, the weapon animation fix (weapons play the matching clip), TIMERUN_PHASES.
-- Developer aid (--log-anims): where the Prince and an enemy are, and the boxes that touched, when they collide.
overrides.Prince = function(def)
    -- Roll / dive states are logged with the time since the last swipe or key, to tell a roll the player asked for from one the game started
    -- (a landing after a ramp, a queued input): "[STATE] Roll from GroundRun, last input 0.35 s ago (Down), y=..."
    for _, dir in ipairs({ "Up", "Down", "Left", "Right" }) do
        local name = "OnSwipe" .. dir
        local orig = def[name]
        if orig then
            def[name] = function(self, ...)
                rawset(_G, "__last_input", { os.clock(), dir })
                return orig(self, ...)
            end
        end
    end
    local orig_change = def.ChangeState
    if orig_change then
        def.ChangeState = function(self, state, ...)
            if state == "Fall" then
                -- (a Fall always ends in a roll on landing: what the ground probe saw when the Prince lost the ground)
                pcall(function()
                    local hits = __PhysRaycast and __PhysRaycast(Vector3(self.Position.x, self.Position.y, self.Position.z + 0.5), Vector3(0, 0, -1), 60) or {}
                    local parts = {}
                    for i = 1, math.min(3, #hits) do
                        local h = hits[i]
                        parts[#parts + 1] = string.format("%s %s d=%.2f", tostring(h.Entity.ClassName), tostring(h.Entity.Mesh), h.Distance)
                    end
                    print(string.format("[STATE] Fall at y=%.2f z=%.2f ground: %s", self.Position.y, self.Position.z, #parts > 0 and table.concat(parts, " | ") or "none"))
                    if __PhysNear then
                        for _, line in ipairs(__PhysNear(self.Position.x, self.Position.y, self.Position.z, 8, 7)) do print("[STATE]    near: " .. line) end
                    end
                end)
            end
            -- (the states before: what the Prince was doing when a roll started, with how long ago each began)
            do
                local hist = rawget(self, "_stateHist")
                if not hist then hist = {}; rawset(self, "_stateHist", hist) end
                hist[#hist + 1] = { state, os.clock(), self.Position and self.Position.z or 0 }
                if #hist > 4 then table.remove(hist, 1) end
            end
            if state == "Death" or state == "Hit" then   -- (the frames after a hit are traced in the log: [PERFTRACE])
                rawset(_G, "__PerfTrace", 240)
                print("[REWIND] the Prince's state is " .. state .. ": the next 240 frames are traced")
            end
            if state == "Roll" or state == "AttackRoll" or state == "DashDown" then
                pcall(function()
                    local li = rawget(_G, "__last_input")
                    local cur = rawget(self, "CurrentState")
                    local from = cur and (rawget(cur, "StateName") or cur.ClassName) or "?"
                    local hist, before = rawget(self, "_stateHist") or {}, {}
                    for i = #hist - 1, 1, -1 do before[#before + 1] = string.format("%s %.2fs ago z=%.1f", hist[i][1], os.clock() - hist[i][2], hist[i][3]) end
                    print(string.format("[STATE] %s from %s, last input %s, y=%.1f z=%.2f, before: %s", state, tostring(from),
                        li and string.format("%.2f s ago (%s)", os.clock() - li[1], li[2]) or "never", self.Position.y, self.Position.z,
                        #before > 0 and table.concat(before, " <- ") or "-"))
                end)
            end
            return orig_change(self, state, ...)
        end
    end
    after(def, "OnCollisionStart", function(self, other)
        if not rawget(_G, "__LogAnims") then return end
        pcall(function()
            if not (other and other.HasTag and other:HasTag("TagEnemy")) then return end
            local function v3(v) return v and string.format("(%.2f,%.2f,%.2f)", v.x or v.X or 0, v.y or v.Y or 0, v.z or v.Z or 0) or "nil" end
            local function box(e)
                local cs = e.CollisionShape
                if type(cs) ~= "table" then return tostring(cs) end
                return "size=" .. v3(cs.Size) .. " offset=" .. v3(cs.Offset)
            end
            print(string.format("[COMBAT] collision tick=%s state=%s prince=%s %s | enemy=%s %s scale=%s", tostring(rawget(_G, "__AnimTick")),
                tostring(self.CurrentState), v3(self.Position), box(self), v3(other.Position), box(other), v3(other.Scale)))
        end)
    end)
end

-- Developer aid (--log-anims): the attack states log what they start with (distance to the enemy, run speed) and, every
-- simulation step, how far the Prince has come and where the enemies in range are, to compare the animation with the hit.
local function log_attack_state(def, label)
    local function line(self, what)
        local ok, err = pcall(function()
            local p = self.Parent
            local combat = self.Process.GameWorld.CombatManager
            local avatar = self.Process.Avatar
            local enemies = {}
            for _, e in ipairs(combat._EnemyList or {}) do
                if not e.IsDestroyed then enemies[#enemies + 1] = string.format("%.2f", e.Position.Y - avatar.Position.Y) end
            end
            -- where the enemy skeletons' root joints are drawn (model space, in front of the entity's own position)
            local roots = {}
            for _, o in ipairs(rawget(_G, "__EdgeAnimObjects") or {}) do
                local sk, id = rawget(o, "_Skeleton"), rawget(o, "_EdgeId")
                if id and type(sk) == "string" and sk:find("enemy") and not o.IsDestroyed then
                    local px, py, pz = __Edge_Bone(id, 0, "Entity")
                    local parent = rawget(o, "Parent") or o
                    local ey = parent.Position and (parent.Position.Y - avatar.Position.Y) or 0
                    roots[#roots + 1] = string.format("%.2f:(%.2f,%.2f,%.2f)", ey, px or 0, py or 0, pz or 0)
                end
            end
            print(string.format("[COMBAT] roots=[%s]", table.concat(roots, " ")))
            print(string.format("[COMBAT] %s %s tick=%s y=%.2f speed=%.2f dist=%s progress=%s enemies=[%s]", label, what,
                tostring(rawget(_G, "__AnimTick")), avatar.Position.Y, p.CurrentSpeed or 0,
                tostring(self.AttackDistance or self.Distance), tostring(self.AccumulatedDistance), table.concat(enemies, " ")))
        end)
        if not ok then print("[COMBAT] log failed: " .. tostring(err)) end
    end
    for _, name in ipairs({ "EnterState", "UpdateState", "ExitState" }) do
        local orig = def[name]
        local what = name:gsub("State", ""):lower()
        if orig then
            def[name] = function(self, ...)
                local r1, r2 = orig(self, ...)
                if rawget(_G, "__LogAnims") then line(self, what) end
                return r1, r2
            end
        end
    end
end
-- The Prince's model plays his animations; the weapon (a model of its own, in his hand) plays the matching WeaponJumpSlash / WeaponSlide / ... that the
-- animation methods ask for right after ChangeAnimation (PlayAnimation on every weapon).  After a rewind the Prince can be put back into an attack through
-- ChangeAnimation alone: his slash plays, the weapon stays on its idle clip and its pose does not follow the hand until the next rewind (the swords of every
-- skin were off).  Whenever an attack animation is started on a model that holds weapons in the hand, the weapons are made to play theirs if they are not.
-- (ChangeAnimation is defined by AnimationBase; the check is made after the game's own call and only does something for those three animations.)
local weapon_for_attack = { AttackJump = "WeaponJumpSlash", AttackSlide = "WeaponSlide", AttackSlideSlash = "WeaponSlideSlash" }
local weapon_suffix = { WeaponJumpSlash = "_jump_slash", WeaponSlide = "_slide", WeaponSlideSlash = "_slide_slash" }
-- Debug aid (TIMERUN_PHASES=1): how long the stages of making a Flash page take, in milliseconds, inclusive, counting a method only at its outermost call.
-- `__PhaseDump()` prints and clears the table.
if os.getenv("TIMERUN_PHASES") then
    local PH = {}
    rawset(_G, "__PH", PH)
    local clock = function() return __Now() / 1000 end
    local function phase_wrap(def, names, prefix)
        for _, n in ipairs(names) do
            local f = def[n]
            if type(f) == "function" then
                local key = prefix .. "." .. n
                local depth = 0
                def[n] = function(...)
                    if depth > 0 then return f(...) end
                    depth = 1
                    local t0 = clock()
                    local r1, r2, r3 = f(...)
                    local e = PH[key]; if not e then e = { 0, 0 }; PH[key] = e end
                    e[1] = e[1] + (clock() - t0) * 1000; e[2] = e[2] + 1
                    depth = 0
                    return r1, r2, r3
                end
            end
        end
    end
    overrides.FlashExtractor = function(def) phase_wrap(def, { "GenerateFlashSymbols", "createTexturesTable", "createTexturesTableFromAtlasMaker", "createAtlasesFromAtlasMaker", "createAtlases", "createMovieClipsTable", "createKeyFramesTable", "createContainersTable", "createSymbols", "createAllSymbols", "createEntity", "OperateBatching", "OnUpdate", "SetActive", "ResetAnimations", "ResetPositions" }, "FlashExtractor") end
    overrides.GroupManager = function(def) phase_wrap(def, { "InstantiateGroups", "CreateInstanceEntities", "updateMasks" }, "GroupManager") end
    overrides.FlashImporter = function(def) phase_wrap(def, { "LoadContent", "OnUIInitialized", "GetCamera" }, "FlashImporter") end
    overrides.LevelLoader = function(def)
        phase_wrap(def, { "GenerateJsonEntities" }, "LevelLoader")
        local steps = { "DestroyAllEntities", "ComputeTokenMap", "CheckFilesExtension", "ParseDescription", "ParseLevel", "GenerateEntitiesFromLevel", "CreateLevelEntitites", "GenerateJsonEntities", "OnLevelLoaded" }
        local orig = def.LoadLevel
        def.LoadLevel = function(o)
            local t0 = clock()
            for _, st in ipairs(steps) do
                local t = clock()
                local f = o[st]; if f then f(o) else print("[PH] missing step " .. st) end
                local e = PH["LoadLevel." .. st]; if not e then e = { 0, 0 }; PH["LoadLevel." .. st] = e end
                e[1] = e[1] + (clock() - t) * 1000; e[2] = e[2] + 1
            end
            local e = PH["LoadLevel (all)"]; if not e then e = { 0, 0 }; PH["LoadLevel (all)"] = e end
            e[1] = e[1] + (clock() - t0) * 1000; e[2] = e[2] + 1
        end
    end
    rawset(_G, "__PhaseDump", function(label)
        local t = {}
        for k, e in pairs(PH) do t[#t + 1] = { k, e[1], e[2] } end
        table.sort(t, function(x, y) return x[2] > y[2] end)
        print("[PH] ==== " .. tostring(label))
        for _, e in ipairs(t) do print(string.format("[PH] %8.1f ms  x%-5d %s", e[2], e[3], e[1])) end
        for k in pairs(PH) do PH[k] = nil end
    end)
end
overrides.AnimationBase = function(def)
    local orig = def.ChangeAnimation
    if not orig then return end
    def.ChangeAnimation = function(self, name, ...)
        local r1, r2, r3 = orig(self, name, ...)
        if type(name) == "string" and weapon_for_attack[name] then
            local weapons = rawget(self, "Weapon")
            if type(weapons) == "table" and rawget(self, "ShowWeaponInHand") then
                local wname = weapon_for_attack[name]
                -- (the game asks the weapons itself right after this call: they are checked at the start of the next animation update, see __EdgeAnimUpdate)
                local pend = rawget(_G, "__WeaponChecks")
                if not pend then pend = {}; rawset(_G, "__WeaponChecks", pend) end
                pend[#pend + 1] = { model = self, weapons = weapons, wname = wname, suffix = weapon_suffix[wname] }
            end
        end
        return r1, r2, r3
    end
end
overrides.Prince_AttackJump = function(def) log_attack_state(def, "AttackJump") end
overrides.Prince_AttackRoll = function(def) log_attack_state(def, "AttackRoll") end

