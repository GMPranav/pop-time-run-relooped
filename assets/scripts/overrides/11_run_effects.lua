-- Class overrides (the files of this folder are joined and run as one chunk, "engine/overrides"; the index is 00_index.lua):
-- The kill streak label and effects, the render manager, the particle classes, the time guard, the [SECTIONS] diagnostics, and the wrapper of Class()
-- that applies the overrides.
-- The "PERFECT STREAK" label plays for about two and a half seconds, but the kill streak's sword (with its flame and the counts) is taken away when the combat
-- ends, which is a moment after the last kill: the sword and the flame were gone long before the label.  While the label plays the hide waits, and it is done
-- when the label is over.  (A new streak that starts meanwhile cancels the wait: its Show replaces the hide.)
local streak_label = { left = 0, hide = nil }   -- (left: seconds of the label still to play, counted in game time)
overrides.GamePage = function(def)
    local orig_text, orig_hide, orig_show = def.OnShowHudText, def.OnKillStreakTextHide, def.OnKillStreakTextShow
    if orig_text then
        def.OnShowHudText = function(self, text, ...)
            if text == "PERFECT STREAK" then streak_label.left = 2.7 end
            return orig_text(self, text, ...)
        end
    end
    if orig_hide then
        def.OnKillStreakTextHide = function(self, ...)
            if streak_label.left > 0 then streak_label.hide = { self, orig_hide }; return end
            streak_label.hide = nil
            return orig_hide(self, ...)
        end
    end
    if orig_show then
        def.OnKillStreakTextShow = function(self, ...)
            streak_label.hide = nil
            return orig_show(self, ...)
        end
    end
end
-- Mod CarpetFollowsFeet (docs/MODS.md): on the cave carpet ride the rider's pose and the carpet's flying loop are the same length and play in step, but the
-- feet leave the cloth by up to 17 cm (and dip into it) on the way round.  After the game has placed the carpet at the rider (every tick, called after the
-- before-render callbacks), the carpet is moved up or down so that the lowest sole rests on the cloth.  Only the carpet moves: not the rider, the collisions or
-- the camera.  All heights are in the models' own units (cm).
do
    local SOLE = { BipPrince_L_Foot = 9.4, BipPrince_R_Foot = 9.4, BipPrince_L_Toe0 = 0.8, BipPrince_R_Toe0 = 0.8 }   -- (height of the joint above the sole)
    -- the cloth of com_prince_carpet in its bind pose along the run (y, height), and its three moving joints (id, y, bind height)
    local CLOTH = { { -85, 13.9 }, { -5, 4.3 }, { 35, -0.8 }, { 75, -8.8 } }
    local JOINTS = { { 4, -84.7, 11.5 }, { 2, -5.2, 9.5 }, { 3, 75.0, -14.7 } }
    local MAX_SHIFT, MAX_STEP = 30, 4   -- (cm: the most the carpet is moved, and by how much in one tick)

    local function along(points, y)
        if y <= points[1][1] then return points[1][2] end
        for i = 2, #points do
            local a, b = points[i - 1], points[i]
            if y <= b[1] then return a[2] + (b[2] - a[2]) * (y - a[1]) / (b[1] - a[1]) end
        end
        return points[#points][2]
    end

    -- how far the lowest sole is above the cloth (negative: inside it), or nil when the bones cannot be read
    local function sole_above_cloth(body, carpet)
        local moved = {}
        for i, j in ipairs(JOINTS) do
            local bone = carpet:GetBoneTransform(j[1], "Entity")
            if not bone then return nil end
            moved[i] = { j[2], bone.Position.z - j[3] }
        end
        local lowest
        for name, sole in pairs(SOLE) do
            local bone = body:GetBoneTransformByName(name, "Entity")
            if not bone then return nil end
            local p = bone.Position
            local gap = p.z - sole - (along(CLOTH, p.y) + along(moved, p.y))
            if not lowest or gap < lowest then lowest = gap end
        end
        return lowest
    end

    rawset(_G, "__CarpetFollowFeet", function()
        if not rawget(_G, "__ModCarpetFollowsFeet") then return end
        local mm = rawget(_G, "MainMenuProcess")
        local game = mm and mm.Game
        local world = game and not game.IsDestroyed and game.GameWorld
        local sequences = world and world.SequenceManager
        local ride = sequences and sequences.CurrentSequence
        if not ride or ride.IsDestroyed then return end
        local carpet = rawget(ride, "FakeCarpet")
        if not carpet or carpet.IsDestroyed or carpet.CurrentAnimation ~= "Flying" or ride.PrinceDeathVFX then return end
        local rider = ride.Character
        local body = rider and not rider.IsDestroyed and rider.Avatar
        if not body or body.IsDestroyed then return end
        local at, placed, scale = rider.Position, carpet.Position, carpet.Scale
        -- only a carpet the game keeps at the rider (the ride itself) is moved
        if math.abs(placed.x - at.x) > 0.01 or math.abs(placed.y - at.y) > 0.01 or math.abs(placed.z - at.z) > 0.6 then return end
        local gap = sole_above_cloth(body, carpet)
        if not gap then return end
        local want = math.max(-MAX_SHIFT, math.min(MAX_SHIFT, gap))
        local shift = rawget(carpet, "_feetShift") or 0
        shift = shift + math.max(-MAX_STEP, math.min(MAX_STEP, want - shift))
        rawset(carpet, "_feetShift", shift)
        carpet.Position = Vector3(at.x, at.y, at.z + shift * scale.z)
    end)
end

-- Mod DahakaLightningDepth (docs/MODS.md): the lightning of the home screen is one billboard that stands still while Dahaka's hands move.  The particle
-- renderer asks this for the point of his right grip, in world coordinates, and draws the end of the bolt there.  The grip is inside the curl of the
-- fingers: from the back of the hand (the middle of the hand joint and the roots of three fingers) a little way toward the same point of the other hand,
-- which the palm faces, and a little down.
do
    local PARTS = { "Hand", "Finger0", "Finger1", "Finger2" }
    local TOWARD_OTHER, DOWN = 0.08, 0.15   -- (a share of the way to the other hand; world units)
    local found = nil
    local function back_of_hand(dahaka, side)
        local x, y, z = 0, 0, 0
        for _, part in ipairs(PARTS) do
            local p = __Edge_WorldPosition(dahaka, "BipDahaka " .. side .. " " .. part)
            if p.x == 0 and p.y == 0 and p.z == 0 then return end   -- (a joint that is not there)
            x, y, z = x + p.x, y + p.y, z + p.z
        end
        return x / #PARTS, y / #PARTS, z / #PARTS
    end
    rawset(_G, "__DahakaPalm", function()
        local dahaka = found
        if not dahaka or dahaka.IsDestroyed or dahaka.Visible == false then
            dahaka = nil
            for _, e in ipairs(__ActiveMeshes or {}) do
                if rawget(e, "_EdgeId") and not e.IsDestroyed and e.Mesh == "com_char_dahaka_cine" and e.Visible ~= false then dahaka = e; break end
            end
            found = dahaka
        end
        if not dahaka then return end
        local rx, ry, rz = back_of_hand(dahaka, "R")
        local lx, ly, lz = back_of_hand(dahaka, "L")
        if not rx or not lx then return end
        local f = TOWARD_OTHER
        return rx + (lx - rx) * f, ry + (ly - ry) * f, rz + (lz - rz) * f - DOWN
    end)
end

-- The white flame ring that bursts around the sword when a streak is completed lasts a fraction of a second, the label next to it two and a half: it is played
-- slowed down, as if it were filmed slower (its emitters count the time of their updates scaled: `_ts`, below).
local RING_SLOW = 5.5   -- (a ring shows from about 0.14 s to 0.45 s of its life at its own speed: 5.5 times slower is from 0.8 s to 2.5 s, inside the 2.7 s of the label)
local function mark_ring(group, ts)
    local seen = {}
    local function walk(e, d)
        if type(e) ~= "table" or seen[e] or d > 4 then return end
        seen[e] = true
        rawset(e, "_ts", ts)
        for _, c in ipairs(rawget(e, "_SubEntityList") or {}) do walk(c, d + 1) end
    end
    walk(group, 0)
end
overrides.VFXManager = function(def)
    local orig = def.PlayAnimKillStreakEffect
    if not orig then return end
    def.PlayAnimKillStreakEffect = function(self, ...)
        local r1, r2 = orig(self, ...)
        pcall(function()
            local g = rawget(self, "_feedbackAnimKillStreak")
            if g and not rawget(g, "IsDestroyed") then
                mark_ring(g, 1.0 / RING_SLOW)
                local born = rawget(_G, "__ring_clock") or 0
                rawset(g, "_born", born)
                rawset(_G, "__ring_watch", g)
            end
        end)
        return r1, r2
    end
end
-- (the emitters' own update: the Dt they read is scaled while they update)
local function slow_updates(def)
    -- The ring emitter shoots three ring sprites within a third of a second: at its own speed they melt into one burst, slowed down they are three rings one
    -- after the other.  A slowed emitter makes one.
    local spawn = def.Spawn
    if spawn then
        def.Spawn = function(o, ...)
            if rawget(o, "_ts") then
                if rawget(o, "_spawned") then return end
                rawset(o, "_spawned", true)
            end
            return spawn(o, ...)
        end
    end
    local orig = def.OnUpdate
    if not orig then return end
    def.OnUpdate = function(o, ...)
        local ts = rawget(o, "_ts")
        if ts and ts ~= 1.0 then
            local d = rawget(_G, "Dt")
            rawset(_G, "Dt", d * ts)
            local ok, err = pcall(orig, o, ...)
            rawset(_G, "Dt", d)
            if not ok then error(err, 0) end
            return
        end
        return orig(o, ...)
    end
end
-- The spawn of an emitter, with the numbers as they are: the original builds a table, about ten vectors and a metatable-heavy chain of calls per particle
-- (the jungle's leaves and fireflies: a sixth of the Lua time on the phone) to hand twelve numbers to the native module.  Same random draws, same values;
-- an emitter class that has its own GenerateSpawnValues / Emit keeps the original path.
local function fast_spawn(def)
    local spawn0, gen0, emit0 = def.Spawn, def.GenerateSpawnValues, def.Emit
    local emit_flat = rawget(_G, "__Particles_EmitFlat")
    if not (spawn0 and gen0 and emit0 and emit_flat) then return end
    local sqrt = math.sqrt
    def.Spawn = function(o)
        if o.GenerateSpawnValues ~= gen0 or o.Emit ~= emit0 or o.EmitParticle == nil then return spawn0(o) end
        local sc = __ParticleScale   -- (adaptive density, src/main.cpp: below 1 while the run is too slow for 60 fps)
        if sc and sc < 1 and Random() > sc then return end
        local stats = __SpawnStats   -- (debug aid: a script sets this to a table to count the spawns of each preset)
        if stats then local k = o.FxPreset or "?"; local e = stats[k]; if not e then e = { 0, 0 }; stats[k] = e end; e[1] = e[1] + 1; e[2] = e[2] + (o.LifeBase or 0) end
        local pb, pv = o.PositionBase, o.PositionVariation
        local life = o.LifeBase + (1 - 2 * Random()) * o.LifeVariation
        local px = pb.x + (1 - 2 * Random()) * pv.x
        local py = pb.y + (1 - 2 * Random()) * pv.y
        local pz = pb.z + (1 - 2 * Random()) * pv.z
        local dx, dy, dz
        if o.IsDirected then
            local d = o.DirectionBase:RandomConicDeviant(o.DirectionSpreadAngle, o._DirectionPerpendicular)
            dx, dy, dz = d.x, d.y, d.z
        else
            dx, dy, dz = 0.5 - Random(), 0.5 - Random(), 0.5 - Random()
        end
        local l = sqrt(dx * dx + dy * dy + dz * dz)
        if l > 0 then dx, dy, dz = dx / l, dy / l, dz / l end
        local vel = o.StartSpeedBase + (1 - 2 * Random()) * o.StartSpeedVariation
        local sb, sv = o.ScaleOriginBase, o.ScaleOriginVariation
        local r = 1 - 2 * Random()
        local sox, soy = sb.x + r * sv.x, sb.y + r * sv.y
        sb, sv = o.ScaleAmplitudeBase, o.ScaleAmplitudeVariation
        r = 1 - 2 * Random()
        local sax, say = sb.x + r * sv.x, sb.y + r * sv.y
        if o.ScaleUniform then soy, say = sox, sax end
        local rot_o = o.RotationOriginBase + (1 - 2 * Random()) * o.RotationOriginVariation
        local rot_a = o.RotationAmplitudeBase + (1 - 2 * Random()) * o.RotationAmplitudeVariation
        emit_flat(o, px, py, pz, vel * dx, vel * dy, vel * dz, sox - sax, soy - say, rot_o - rot_a, sax * 2, say * 2, rot_a * 2, life)
    end
end
-- The render manager's own update calls BeforeRender of every registered element, and the host calls it again for all of them after the physics (lua_host.cpp,
-- "call_before_render"): every element had it twice a frame (about three hundred of them on a run's HUD).  The later call is the one that stays: it sees the
-- positions of the whole tick.
overrides.RenderManagerBase = function(def)
    def.OnUpdate = function(o) end
end
overrides.Spartikles = slow_updates
overrides.NewEditableSpartikles = function(def)
    fast_spawn(def)
    slow_updates(def)
end
overrides.EditableSpartikles = function(def)
    fast_spawn(def)
    slow_updates(def)
end
-- A run that starts in slow motion (the weekly hunt, now and then; leaving the app and coming back fixed it): the time manager's global multiplier was left below 1
-- by the run before (a slow-down that was still going when it ended).  A run starts at normal speed, and a slow-down that lasts for ever is not one.
local time_guard = { page = nil, ticks = 0, slow = 0 }
local function time_guard_tick()
    local mm = rawget(_G, "MainMenuProcess")
    local game = mm and rawget(mm, "Game")
    local tm = game and rawget(game, "TimeManager")
    local page = rawget(_G, "__last_page_name")
    if not tm or rawget(tm, "IsDestroyed") then return end
    local dt = tonumber(rawget(_G, "Dt")) or (1 / 60)
    if page ~= time_guard.page then time_guard.page, time_guard.ticks, time_guard.slow = page, 0, 0 end
    -- After a rewind the time manager eases the speed back from a standstill (RewindRecoverEnable) by the time since RewindRecoverStartTime: leave the run in the
    -- middle of that and the next run counts from a smaller AbsoluteTime, which is before that start: the ease never begins and the run is in slow motion until the clock
    -- catches up (the hunt, now and then; a restart of the app cleared it).  A recovery that starts in the future is stale.
    if rawget(tm, "RewindRecoverEnable") then
        local now = tonumber(rawget(_G, "AbsoluteTime"))
        local start = tonumber(rawget(tm, "RewindRecoverStartTime"))
        if now and start and start > now + 0.05 then
            print(string.format("[TIME] a rewind recovery from the run before (start %.1f, clock %.1f): cleared", start, now))
            tm.RewindRecoverEnable = false
            tm.GlobalTimeMultiplier = 1
        end
    end
    -- (the page of a weekly hunt run is FortuneHuntHUDPage, not GamePage)
    if page ~= "GamePage" and page ~= "FortuneHuntHUDPage" then return end
    time_guard.ticks = time_guard.ticks + 1
    if rawget(tm, "_Rewinding") then time_guard.slow = 0; return end
    local av = rawget(game, "Avatar")
    local watched = { { tm, "GlobalTimeMultiplier" }, { tm, "LocalTimeMultiplier" }, { av, "TimeMultiplier" } }
    local slowest = 1
    for _, w in ipairs(watched) do
        local o, k = w[1], w[2]
        local v = o and tonumber(o[k])
        if v and v < slowest then slowest = v end
    end
    if time_guard.ticks == 20 then
        for _, w in ipairs(watched) do
            local o, k = w[1], w[2]
            local v = o and tonumber(o[k])
            if v and math.abs(v - 1) > 0.01 then
                print(string.format("[TIME] the run started in slow motion (%s = %.3f): back to normal", k, v))
                o[k] = 1
            end
        end
        return
    end
    if slowest < 0.95 then
        time_guard.slow = time_guard.slow + dt
        if time_guard.slow > 8 then
            for _, w in ipairs(watched) do
                local o, k = w[1], w[2]
                local v = o and tonumber(o[k])
                if v and v < 0.95 then
                    print(string.format("[TIME] slow motion for 8 s (%s = %.3f): back to normal", k, v))
                    o[k] = 1
                end
            end
            time_guard.slow = 0
        end
    else
        time_guard.slow = 0
    end
end
function __StreakLabelTick()
    pcall(time_guard_tick)
    -- (debug: how long the ring lives, at the speed it is played)
    local w = rawget(_G, "__ring_watch")
    rawset(_G, "__ring_clock", (rawget(_G, "__ring_clock") or 0) + (tonumber(rawget(_G, "Dt")) or (1 / 60)))
    if w and (rawget(w, "IsDestroyed") or not next(rawget(w, "_SubEntityList") or {})) then
        print(string.format("[STREAK] ring lived %.2f s", (rawget(_G, "__ring_clock") or 0) - (rawget(w, "_born") or 0)))
        rawset(_G, "__ring_watch", nil)
    end
    if streak_label.left > 0 then streak_label.left = streak_label.left - (tonumber(rawget(_G, "Dt")) or (1 / 60)) end
    local h = streak_label.hide
    if h and streak_label.left <= 0 then
        streak_label.hide = nil
        pcall(h[2], h[1])
    end
end

-- [SECTIONS] diagnostics: how far ahead the generated sections are when the Prince crosses a boundary.  "Changing Section faster than Section Generation"
-- (the next section does not exist yet: its objects pop in late) is logged next to this state.  (A line for each crossing with fewer than MaxSectionsAhead - 1
-- sections ahead or none incoming, and one in 25 otherwise: two ahead of three is the usual state.)
overrides.SectionGeneratorBase = function(def)
    -- Sections are made one at a time, about 18 frames apart, while a run starts: right after the run loaded the road ahead was missing and grew in front of
    -- the Prince.  (The boot script's own hook for this never ran: the class is not defined yet when it looks.)  All the sections that are due are made at once.
    local orig_gns = def.GenerateNewSections
    if orig_gns then
        def.GenerateNewSections = function(self, a1, a2)
            local r1, r2, r3 = orig_gns(self, a1, a2)
            local guard = 0
            while guard < 6 and self._ActiveSections and self._IncomingSections and #self._IncomingSections > 0
                  and (#self._ActiveSections - (self._CurrentSectionIndex or 0)) < (self.MaxSectionsAhead or 0) do
                guard = guard + 1
                orig_gns(self, false, a2)
            end
            return r1, r2, r3
        end
    end
    local orig = def.ChangeToNextSection
    if not orig then return end
    local crossings, last_clock = 0, os.time()
    def.ChangeToNextSection = function(self, ...)
        local r1, r2, r3 = orig(self, ...)
        pcall(function()
            crossings = crossings + 1
            local active, idx, incoming = #self._ActiveSections, self._CurrentSectionIndex or 0, #self._IncomingSections
            local ahead, maxn = active - idx, self.MaxSectionsAhead or 0
            if ahead < maxn - 1 or incoming == 0 or crossings % 25 == 0 then
                local now = os.time()
                local cur = self._ActiveSections[idx]
                print(string.format("[SECTIONS] crossed #%d ahead=%d/%d incoming=%d stop=%s since_last=%ds section=%s",
                    crossings, ahead, maxn, incoming, tostring(self.Parent and self.Parent.StopSectionGeneration), now - last_clock, tostring(cur and cur.SectionName)))
            end
            last_clock = os.time()
        end)
        return r1, r2, r3
    end
end

local applied = {}
__ClassOverridesApplied = applied
local original_Class = Class
Class = function(def, ...)
    if type(def) == "table" then
        local ov = overrides[def.ClassName]
        if ov then
            ov(def)
            applied[def.ClassName] = (applied[def.ClassName] or 0) + 1
        end
    end
    return original_Class(def, ...)
end
