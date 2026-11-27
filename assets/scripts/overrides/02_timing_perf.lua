-- Class overrides, part 2 of 11 (the files of this folder are joined and run as one chunk, "engine/overrides"; the index is 00_index.lua):
-- The coin pool (one matrix per coin), the time manager's slow motion scale, the sword trails.
-- The coins are drawn by a pool that gives the shader one matrix per coin: the camera matrix times a translation, worked out every frame.  The original builds a
-- vector, a translation matrix, the product and a matrix object for each coin (with the orb magnet, 200 coins and more: a quarter of the Lua time on the phone).
-- A translation only changes the last column of the product, so it is worked out with numbers into matrices that are kept from frame to frame.  Anything that
-- is not the usual shape goes to the original function.
overrides.CoinPoolManager = function(def)
    local orig = def.AfterCameraMatrix
    if not orig then return end
    local states = setmetatable({}, { __mode = "k" })
    def.AfterCameraMatrix = function(self, cam, vp)
        local vm = type(vp) == "table" and rawget(vp, "_m")
        local mt = rawget(_G, "Matrix_Identity") and getmetatable(Matrix_Identity)
        local lighting = MainMenuProcess and MainMenuProcess.LightingManager
        if type(vm) ~= "table" or #vm ~= 16 or not mt or not lighting or not rawget(_G, "Matrix_Zero") then return orig(self, cam, vp) end
        local ct = lighting.CurrentTime
        local t3 = 3.0 * ct
        local t4 = 1.5 * ct / TwoPi
        local coins, maxn, pools = self.Coins, self.MaximumCoinCountPerPool, self.AvailablePools
        local v1, v2, v3, v4, v5, v6, v7, v8 = vm[1], vm[2], vm[3], vm[4], vm[5], vm[6], vm[7], vm[8]
        local v9, v10, v11, v12, v13, v14, v15, v16 = vm[9], vm[10], vm[11], vm[12], vm[13], vm[14], vm[15], vm[16]
        local sin = Sin
        local idx = 1
        local key = next(coins)
        while key ~= nil do
            local pool = pools[idx]
            if pool == nil then
                pool = self:CreateEntity("CoinPool")
                pool:SetSubMeshMaterial(1, MaterialResources_GetShaderMaterial("Coin"))
                pools[idx] = pool
            end
            local glow = pool.Glow
            local st = states[pool]
            if not st then st = { mats = {}, out = {}, rots = {}, nr = 0 }; states[pool] = st end
            local mats, out, rots = st.mats, st.out, st.rots
            local i = 1
            while i <= maxn and key ~= nil do
                local p = key.Position
                local x, y = p.x, p.y
                local z = p.z + (sin(y * 0.5 + t3) + 1.0) * 0.13
                local mo = mats[i]
                if not mo then mo = setmetatable({ _m = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } }, mt); mats[i] = mo end
                local r = mo._m
                r[1] = v1; r[2] = v2; r[3] = v3; r[4] = v1 * x + v2 * y + v3 * z + v4
                r[5] = v5; r[6] = v6; r[7] = v7; r[8] = v5 * x + v6 * y + v7 * z + v8
                r[9] = v9; r[10] = v10; r[11] = v11; r[12] = v9 * x + v10 * y + v11 * z + v12
                r[13] = v13; r[14] = v14; r[15] = v15; r[16] = v13 * x + v14 * y + v15 * z + v16
                out[i] = mo
                rots[i] = t4 + key.Rotation
                i = i + 1
                key = next(coins, key)
            end
            for j = i, st.nr do rots[j] = nil end
            st.nr = i - 1
            while i <= maxn do out[i] = Matrix_Zero; i = i + 1 end
            pool.Visible = true
            pool:SetShaderParameter("u_BoneMatrices", out)
            pool:SetShaderParameter("u_Rotations", rots)
            if glow then
                glow.Visible = true
                glow:SetShaderParameter("u_BoneMatrices", out)
                glow:SetShaderParameter("u_Rotations", rots)
            end
            idx = idx + 1
        end
        while idx <= #pools do
            local pool = pools[idx]
            pool.Visible = false
            local glow = pool.Glow
            if glow then glow.Visible = false end
            idx = idx + 1
        end
    end
end

-- The original engine advances the skeletal animations (and physics) from inside the TimeManager's update, with the Dt
-- that the global time multiplier has scaled: slow motion (perfect streak, rush, rewind slow-down) slows them. Here
-- the host advances them from its own tick, with the unscaled step, so the multiplier is handed over: the host
-- scales its step by __SimTimeScale (lua_host.cpp, LuaHost_Tick).
-- (A rewind that lags is traced in the log: when it starts the next 240 frames are timed ([PERFTRACE]) and the Lua profile runs for 90 frames: [LUAPROF] rewind.)
overrides.TimeManager = function(def)
    local prof_left = 0
    after(def, "OnUpdate", function(self)
        rawset(_G, "__SimTimeScale", (not self._Rewinding and self.GlobalTimeMultiplier) or 1)
        if prof_left > 0 then
            prof_left = prof_left - 1
            if prof_left == 0 and __LuaProfStop then
                print("[LUAPROF] rewind, 90 frames")
                __LuaProfStop(25)
            end
        end
    end)
    local start = def.StartRewind
    if start then
        def.StartRewind = function(self, ...)
            rawset(_G, "__PerfTrace", 240)
            print("[REWIND] StartRewind: the next 240 frames are traced")
            if prof_left == 0 and __LuaProfStart then prof_left = 90; __LuaProfStart() end
            return start(self, ...)
        end
    end
end

-- The sword trails (white streaks along the weapon during attacks) are meshes that the game rebuilds every frame
-- (GeometryResources_SetGeometry in spark2_bridge.cpp). --log-anims reports what they do.
overrides.SwordTrail = function(def)
    local orig_sample = def.Sample
    if orig_sample then
        local logged = 0
        def.Sample = function(self, a, b, ...)
            if rawget(_G, "__LogAnims") and logged < 12 then
                logged = logged + 1
                local p = self.Parent
                local function v3(v) return v and string.format("(%.2f,%.2f,%.2f)", v.x, v.y, v.z) or "nil" end
                print(string.format("[TRAIL] sample %d: a=%s b=%s dist=%.3f parent=%s edge=%s parentpos=%s tm=%s vis=%s parentvis=%s",
                    self.CurrentSample or -1, v3(a), v3(b), self.Distance or 0, tostring(p and p.ClassName), tostring(p and rawget(p, "_EdgeId")),
                    v3(p and p.Position), tostring(p and rawget(p, "_tmRender") ~= nil), tostring(self.Visible), tostring(p and p.Visible)))
                print(string.format("[TRAIL]   own: pos=%s scale=%s tm=%s", v3(self.Position), v3(self.Scale), tostring(self.TransformMatrix)))
                local tm = p and rawget(p, "_tmRender")
                local id = p and rawget(p, "_EdgeId")
                local joints = {}
                if id then
                    for j = 0, math.min(__Edge_BoneCount(id) - 1, 3) do
                        local px, py, pz = __Edge_Bone(id, j, "Entity")
                        joints[#joints + 1] = string.format("%d:(%.1f,%.1f,%.1f)", j, px, py, pz)
                    end
                end
                print(string.format("[TRAIL]   tm=%s scale=%s mesh=%s joints=[%s] a-parent=%s", tm and string.format("q(%.2f,%.2f,%.2f,%.2f) s(%.4f,%.4f,%.4f)", tm[1], tm[2], tm[3], tm[4], tm[5], tm[6], tm[7]) or "nil",
                    v3(p and p.Scale), tostring(p and p.Mesh), table.concat(joints, " "),
                    (a and p and p.Position) and v3(Vector3(a.x - p.Position.x, a.y - p.Position.y, a.z - p.Position.z)) or "nil"))
            end
            return orig_sample(self, a, b, ...)
        end
    end
    local orig = def.BeforeRender
    if not orig then return end
    local calls, errors = 0, 0
    def.BeforeRender = function(self, ...)
        if not rawget(_G, "__LogAnims") then return orig(self, ...) end
        calls = calls + 1
        local ok, err = pcall(orig, self, ...)
        if not ok and errors < 5 then errors = errors + 1; print("[TRAIL] BeforeRender failed: " .. tostring(err)) end
        if self.CurrentSample ~= rawget(self, "_logSample") then
            rawset(self, "_logSample", self.CurrentSample)
            if self.CurrentSample == 1 then print(string.format("[TRAIL] %s started: visible=%s material=%s", tostring(self.MeshName), tostring(self.Visible), tostring(self.Material))) end
        end
    end
end

