-- Boot script of LuaHost_BootGame (lua_host.cpp): native class stubs. The files of this folder are joined and run as one chunk, "engine/boot".
-- Auto-stubs for the native class definitions the scripts expect (the engine's native classes, their methods and properties).
    -- Auto-stub missing native class definitions
    rawset(_G, "__ActiveMeshes", {})
    rawset(_G, "__ActiveCameras", {})
    rawset(_G, "__ActiveOverlays", {})
    -- The native renderer normally forwards these values to GPU uniforms.  Keep
    -- their latest values available to the fixed-function PC renderer as well,
    -- so effects whose vertex work is emulated on the CPU (notably Quest Map
    -- bending) use the same data as the original game.
    rawset(_G, "__RenderShaderParameters", {})
    local in_stub = {}
    setmetatable(ClassDefinitionMap, {
        __index = function(t, k)
            if in_stub[k] or type(k) ~= "string" or (k:sub(1, 6) ~= "Native" and k ~= "NativeGeeaRenderManager" and k ~= "NativeDeviceManager") then return nil end
            in_stub[k] = true
            local stubDef = {
                ClassName = k,
                __strict = false,
                __TagSet = {},
                __BaseClassList = {},
                __SubClassList = {},
                __NamedSubClassList = {},
                __InstanceTableSet = {},
                __StaticTableSet = {},
                __OverrideSet = {},
                __ModuleNamespace = "__Spark2",
            }
            if k == "NativeGeeaRenderManager" then
                stubDef.GetScreenSize = function(o, idx) return Vector2(640, 1136) end
                stubDef.SetScreenSize = function(o, sz) o.Screens = { sz } end
                stubDef.Screens = { Vector2(640, 1136) }
                stubDef.GET_VSync = function(o) return true end
                stubDef.SET_VSync = function(o, v) end
                stubDef.__OverrideSet["GET_VSync"] = true
                stubDef.__OverrideSet["SET_VSync"] = true
                stubDef.VSync = true
                stubDef.GPUName = "PC Direct3D"
                stubDef.ContextString = "Direct3D11"
                stubDef.IsFontLoaded = function() return false end
                stubDef.LoadFont = function() return false end
                stubDef._RegisteredBeforeRenderList = {}
                -- Every GUI entity registers here when created and unregisters when destroyed (thousands when a
                -- menu page is built or closed).  _BeforeRenderSet maps an entity to its slot in the list; removal
                -- only blanks the slot (a stand-in with a no-op BeforeRender, so every loop over the list keeps
                -- working) and the list is compacted once enough slots are dead, instead of scanning it for
                -- every removal.
                local dead_entry = { BeforeRender = function() end, IsDeadBeforeRenderSlot = true }
                stubDef.RegisterBeforeRender = function(o, m)
                    local list = o._RegisteredBeforeRenderList
                    if not list then list = {}; o._RegisteredBeforeRenderList = list end
                    local set = rawget(o, "_BeforeRenderSet")
                    if not set then
                        set = {}
                        for i, v in ipairs(list) do set[v] = i end
                        rawset(o, "_BeforeRenderSet", set)
                        rawset(o, "_BeforeRenderDead", 0)
                    end
                    if set[m] then return end
                    local n = #list + 1
                    list[n] = m
                    set[m] = n
                end
                stubDef.UnregisterBeforeRender = function(o, m)
                    local list = o._RegisteredBeforeRenderList
                    if not list then return end
                    local set = rawget(o, "_BeforeRenderSet")
                    if not set then
                        set = {}
                        for i, v in ipairs(list) do set[v] = i end
                        rawset(o, "_BeforeRenderSet", set)
                        rawset(o, "_BeforeRenderDead", 0)
                    end
                    local idx = set[m]
                    if not idx then return end
                    set[m] = nil
                    if list[idx] ~= m then return end
                    list[idx] = dead_entry
                    rawset(o, "_BeforeRenderDead", rawget(o, "_BeforeRenderDead") + 1)
                end
                -- Called once per frame by the host between the loops over the list (never while one is running).
                rawset(_G, "__CompactBeforeRender", function(o)
                    local dead = rawget(o, "_BeforeRenderDead")
                    local list = o._RegisteredBeforeRenderList
                    if not dead or dead < 256 or not list then return end
                    local n = #list
                    if dead * 2 <= n then return end
                    local set = rawget(o, "_BeforeRenderSet")
                    local w = 0
                    for r = 1, n do
                        local v = list[r]
                        if v ~= dead_entry then
                            w = w + 1
                            list[w] = v
                            set[v] = w
                        end
                    end
                    for r = w + 1, n do list[r] = nil end
                    rawset(o, "_BeforeRenderDead", 0)
                end)
                stubDef.RegisterAfterRender = function(o, m) end
                stubDef.UnregisterAfterRender = function(o, m) end
                stubDef.SetGlobalShaderParameter = function(o, shader_or_name, name_or_value, maybe_value)
                    local name, value
                    -- Spark2 accepts either (parameter, value) or
                    -- (shader, parameter, value).  The parameter is global in
                    -- both cases from the renderer's perspective.
                    if maybe_value == nil then
                        name, value = shader_or_name, name_or_value
                    else
                        name, value = name_or_value, maybe_value
                    end
                    if type(name) == "string" then
                        __RenderShaderParameters[name] = value
                    end
                    -- (shader, parameter, value) form: also keep it per shader.  Several
                    -- shaders share parameter names (u_Color, ...) with different values.
                    if maybe_value ~= nil and type(shader_or_name) == "string" and type(name) == "string" then
                        local per_shader = rawget(_G, "__ShaderGlobals")
                        if not per_shader then per_shader = {}; rawset(_G, "__ShaderGlobals", per_shader) end
                        local t = per_shader[shader_or_name]
                        if not t then t = {}; per_shader[shader_or_name] = t end
                        t[name] = value
                    end
                end
            elseif k == "NativeDeviceManager" then
                stubDef.GetDeviceModel = function(o) return "PC" end
                stubDef.GetDeviceName = function(o) return "PC" end
                stubDef.GetOSVersion = function(o) return "Windows" end
                stubDef.RegisterGUILayer = function(o, layer) end
                stubDef.UnregisterGUILayer = function(o, layer) end
            elseif k == "NativeiOSInputManager" then
                stubDef.GetTouchEvents = function(o, id)
                    return Host_GetTouchEvents()
                end
                stubDef.GetTouchPressedEvents = function(o, id)
                    local all = Host_GetTouchEvents()
                    local res = {}
                    for _, ev in ipairs(all) do
                        if ev.State == "Pressed" then table.insert(res, ev) end
                    end
                    return res
                end
                stubDef.GetTouchHeldEvents = function(o, id)
                    local all = Host_GetTouchEvents()
                    local res = {}
                    for _, ev in ipairs(all) do
                        if ev.State == "Moved" then table.insert(res, ev) end
                    end
                    return res
                end
                stubDef.GetTouchReleasedEvents = function(o, id)
                    local all = Host_GetTouchEvents()
                    local res = {}
                    for _, ev in ipairs(all) do
                        if ev.State == "Released" then table.insert(res, ev) end
                    end
                    return res
                end
                stubDef.GetTouchCanceledEvents = function(o, id) return {} end
                stubDef.GetTouchCount = function(o, id) return #Host_GetTouchEvents() end
                stubDef.GetTouchPressedCount = function(o, id) return #stubDef.GetTouchPressedEvents(o, id) end
                stubDef.GetTouchHeldCount = function(o, id) return #stubDef.GetTouchHeldEvents(o, id) end
                stubDef.GetTouchReleasedCount = function(o, id) return #stubDef.GetTouchReleasedEvents(o, id) end
                stubDef.GetTouchCanceledCount = function(o, id) return 0 end
                stubDef.GetMaxTouches = function(o, id) return 10 end
                stubDef.GetMousePresent = function(o) return true end
                stubDef.GetWheelDeltaMove = function(o, id) return 0 end
                stubDef.GET_TouchUpdateTime = function(o) return os.clock() end
                stubDef.TouchUpdateTime = os.clock()
            elseif k == "NativeMouseInputManager" then
                stubDef.GetButtonCount = function(o, id) return 3 end
                stubDef.IsPressed = function(o, id, b) return false end
                stubDef.IsReleased = function(o, id, b) return false end
                stubDef.IsHeld = function(o, id, b) return false end
                stubDef.IsConnected = function(o, id) return true end
                stubDef.GetWheelDeltaMove = function(o, id) return Vector2(0, 0) end
                stubDef.GetDeltaMove = function(o, id) return Vector2(0, 0) end
            elseif k == "NativeKeyboardInputManager" then
                stubDef.GetTextInputEvents = function(o, id) return {} end
                stubDef.GetKeyIdList = function(o, id) return {} end
                stubDef.IsPressed = function(o, id, k) return false end
                stubDef.IsReleased = function(o, id, k) return false end
                stubDef.IsHeld = function(o, id, k) return false end
                stubDef.IsConnected = function(o, id) return true end
            elseif k == "NativeMotionPhysicsManager" then
                local physics_props = {
                    "Gravity", "TimeMultiplier", "MaxTimeSlice", "FixedTimeSlice",
                    "UseFixedTimeSlice", "UseCollisionCallback", "SkipCollisionReports",
                    "UseTriggerCallback", "SkipTriggerReports", "ActiveCollisionsCount"
                }
                for _, p in ipairs(physics_props) do
                    stubDef["GET_" .. p] = function(o) return 0 end
                    stubDef["SET_" .. p] = function(o, v) end
                    stubDef.__OverrideSet["GET_" .. p] = true
                    stubDef.__OverrideSet["SET_" .. p] = true
                end
                stubDef.GET_Gravity = function(o) return Vector3(0, -9.81, 0) end
                stubDef.GET_TimeMultiplier = function(o) return 1.0 end
                stubDef.GET_UseFixedTimeSlice = function(o) return false end
                stubDef.GET_UseCollisionCallback = function(o) return false end
                stubDef.CollisionsReports = function(o) return {} end
                stubDef.TriggersReports = function(o) return {} end
                stubDef.FilteredReports = function(o) return {} end
                local defaultGroundEntity = {
                    HasTag = function(self, tag) return false end,
                    ClassName = "Ground",
                    T_Func_Breakable = false
                }
                stubDef.Raycast = function(o, origin, dir, length)
                    if rawget(_G, "__PhysRaycast") then return __PhysRaycast(origin, dir, length) end
                    if dir and dir.z then
                        local gz = 1.75
                        if origin and origin.z and origin.z < 1.0 then
                            gz = 0.0
                        end
                        if dir.z < -0.5 and length and length > 0 and origin and origin.z then
                            local dist = (origin.z - gz) / (-dir.z)
                            if dist >= 0 and dist <= length then
                                local hit = {
                                    Entity = defaultGroundEntity,
                                    HitPoint = Vector3(origin.x + dir.x * dist, origin.y + dir.y * dist, gz),
                                    Distance = dist,
                                    Normal = Vector3(0, 0, 1)
                                }
                                return { hit }
                            end
                        elseif dir.z > 0.5 and length and length > 0 and origin and origin.z then
                            local dist = (gz - origin.z) / dir.z
                            if dist >= 0 and dist <= length then
                                local hit = {
                                    Entity = defaultGroundEntity,
                                    HitPoint = Vector3(origin.x + dir.x * dist, origin.y + dir.y * dist, gz),
                                    Distance = dist,
                                    Normal = Vector3(0, 0, -1)
                                }
                                return { hit }
                            end
                        end
                    end
                    return {}
                end
                stubDef.Spherecast = function(o, ...) return {} end
            elseif k == "NativeParticleEmitter" then
                -- Backed by the native particle module (src/render/particles.cpp).
                stubDef.OnCreateAfterSetters = function(o) end
                stubDef.CreateEmitter = function(o) end
                stubDef.Simulate = function(o) __Particles_Simulate(o) end
                stubDef.OnUpdate = function(o) __Particles_Simulate(o) end
                stubDef.Emit = function(o, ...) end
                stubDef.EmitParticle = function(o, data) __Particles_Emit(o, data) end
                -- Native one-shot burst (coin pick-ups, hit sparks...): `count` particles with the preset's
                -- usual random attributes, all starting at `position` (same as VFXTest PoPSpartikles).
                stubDef.BurstParticlesAtPosition = function(o, count, position)
                    for _ = 1, (count or 0) do
                        local values = o:GenerateSpawnValues()
                        if position then values.position = position end
                        o:Emit(values)
                    end
                end
                stubDef.DiscardParticle = function(o, index) __Particles_Discard(o, index) end
                stubDef.GetParticleCount = function(o) return __Particles_Count(o) end
                stubDef.SetValue = function(o, name, value) __Particles_SetValue(o, name, value) end
                stubDef.GetValue = function(o, name) return __Particles_GetValue(o, name) end
                stubDef.Register = function(o) end
                stubDef.GetDeletedParticles = function(o) return __Particles_Deleted(o) end
                stubDef.OnDeadParticle = function(o, ...) end
            elseif k == "NativeParticleRenderer" then
                stubDef.OnCreateAfterSubEntities = function(o) end
                stubDef.CreateRenderer = function(o) end
                stubDef.RebuildMesh = function(o) end
                stubDef.OnUpdate = function(o) end
                stubDef.GetGeometryResourceId = function(o) return "box" end
                stubDef.GetParticleCount = function(o) return __Particles_Count(o) end
                stubDef.EmitParticle = function(o, data) __Particles_Emit(o, data) end
                stubDef.DiscardParticle = function(o, index) __Particles_Discard(o, index) end
                stubDef.Register = function(o) end
                stubDef.Mesh = "box"
            elseif k == "NativeParticleSystem" then
                stubDef.nodes = {}
            elseif k == "NativePakGeeaOverlay" then
                local overlay_props = {
                    "Color", "Texture", "Visible", "ZOrder", "VisibilityFlags",
                    "Blending", "Orientation2D", "Scale2D", "Position2D"
                }
                for _, p in ipairs(overlay_props) do
                    local key = "_" .. p
                    stubDef["GET_" .. p] = function(o) return rawget(o, key) or 0 end
                    stubDef["SET_" .. p] = function(o, v)
                        rawset(o, key, v)
                        if not o._in_active_overlays then
                            o._in_active_overlays = true
                            table.insert(__ActiveOverlays, o)
                        end
                    end
                    stubDef.__OverrideSet["GET_" .. p] = true
                    stubDef.__OverrideSet["SET_" .. p] = true
                end
                stubDef.GET_Visible = function(o) return o._Visible ~= false end
                stubDef.SET_Visible = function(o, v)
                    o._Visible = v
                    if not o._in_active_overlays then
                        o._in_active_overlays = true
                        table.insert(__ActiveOverlays, o)
                    end
                end
                stubDef.GET_Color = function(o) return o._Color or Color_White end
                stubDef.GET_Scale2D = function(o) return o._Scale2D or Vector2_UnitScale end
                stubDef.GET_Position2D = function(o) return o._Position2D or Vector2_Zero end
                stubDef.GET_Orientation2D = function(o) return o._Orientation2D or 0 end
            elseif k == "NativePakGeeaMesh" then
                local mesh_props = {
                    Mesh = "", Visible = true, ZOrder = 0, TransformMatrix = Matrix(),
                    VisibilityFlags = {{"DefaultScene", "Opaque"}},
                    Color = Color_White, AmbientColor = Color_White, DiffuseColor = Color_White,
                    SpecularColor = Color_White, Shininess = 1.0, Lighting = false, Blending = "Alpha",
                    TransparentSorting = true, DepthFunc = "Always", DepthWrite = false,
                    TextureFillMode = "Stretch", RealPixelSize = true, Texture = "",
                    BoundingSphere = { Center = Vector3_Zero, Radius = 1.0 },
                    BoundingBox = { Min = Vector3_Zero, Max = Vector3_UnitScale, Size = Vector3_UnitScale, Offset = Vector3_Zero, Center = Vector3_Zero }, TriMesh = {},
                }
                -- (properties whose first read stores the default in the entity: the render gather reads them for every mesh every frame, and a field that
                -- was never set went through the class system and this getter each time -- the biggest single cost of the Lua tick on the phone.  The value is
                -- the same one the getter returns, so nothing can tell the difference.)
                local keep_unset = { BoundingSphere = true, BoundingBox = true, TriMesh = true, TransformMatrix = true }
                for prop, def_val in pairs(mesh_props) do
                    local key = "_" .. prop   -- built once: these getters run for every mesh property read
                    local cache_default = not keep_unset[prop]
                    stubDef["GET_" .. prop] = function(o)
                        local v = rawget(o, key)
                        if v ~= nil then return v end
                        if cache_default then rawset(o, key, def_val) end
                        return def_val
                    end
                    stubDef["SET_" .. prop] = function(o, v)
                        rawset(o, key, v)
                        if not o._in_active_meshes then
                            o._in_active_meshes = true
                            table.insert(__ActiveMeshes, o)
                        end
                    end
                    stubDef.__OverrideSet["GET_" .. prop] = true
                    stubDef.__OverrideSet["SET_" .. prop] = true
                end
                -- World transform of the mesh entity (native: composed from Position/Orientation/Scale);
                -- scripts use it to place effects on skeleton bones (e.g. the coin pick-up burst).
                -- Setting TransformMatrix places the mesh (scripts compose parent * local matrices, e.g. the
                -- vortex parts): decompose it into Position / Orientation / Scale, which the renderer reads.
                local base_set_tm = stubDef.SET_TransformMatrix
                stubDef.SET_TransformMatrix = function(o, m)
                    base_set_tm(o, m)
                    local e = type(m) == "table" and rawget(m, "_m")
                    if not e then return end
                    local function len(a, b, c) return math.sqrt(a*a + b*b + c*c) end
                    local sx, sy, sz = len(e[1], e[5], e[9]), len(e[2], e[6], e[10]), len(e[3], e[7], e[11])
                    if sx < 1e-8 or sy < 1e-8 or sz < 1e-8 then return end
                    o.Position = Vector3(e[4], e[8], e[12])
                    -- Orientation / Scale are *not* overwritten: scripts compose the matrix from their own
                    -- Orientation / Scale (the skybox: M(Position, Orientation, Scale) * rotation), so writing
                    -- the result back made it compound every frame and the sky spun.  The renderer reads the
                    -- decomposed matrix from _tmRender instead.
                    local q = Quaternion_FromAxes(Vector3(e[1]/sx, e[5]/sx, e[9]/sx), Vector3(e[2]/sy, e[6]/sy, e[10]/sy), Vector3(e[3]/sz, e[7]/sz, e[11]/sz))
                    rawset(o, "_tmRender", { q.x, q.y, q.z, q.w, sx, sy, sz })
                end
                stubDef.GET_TransformMatrix = function(o)
                    return Matrix_FromPositionOrientationScale(o.Position or Vector3_Zero, o.Orientation or Quaternion_Identity, o.Scale or Vector3_UnitScale)
                end
                -- Mesh bounds scaled by the entity (what the Motion boxes are built from).
                stubDef.GET_BoundingBox = function(o)
                    local mesh = rawget(o, "_Mesh") or o.Mesh
                    local x0, y0, z0, x1, y1, z1
                    if type(mesh) == "string" and mesh ~= "" then x0, y0, z0, x1, y1, z1 = __Geom_Bounds(mesh) end
                    local sc = o.Scale or Vector3_UnitScale
                    if not x0 then
                        return { Min = Vector3_Zero, Max = Vector3_UnitScale, Size = Vector3_UnitScale, Offset = Vector3_Zero, Center = Vector3_Zero, Scaled = true }
                    end
                    local c = Vector3((x0 + x1) * 0.5 * sc.x, (y0 + y1) * 0.5 * sc.y, (z0 + z1) * 0.5 * sc.z)
                    return { Min = Vector3(x0 * sc.x, y0 * sc.y, z0 * sc.z), Max = Vector3(x1 * sc.x, y1 * sc.y, z1 * sc.z),
                             Size = Vector3((x1 - x0) * math.abs(sc.x), (y1 - y0) * math.abs(sc.y), (z1 - z0) * math.abs(sc.z)),
                             Offset = c, Center = c, Scaled = true, ScaleUsed = Vector3(sc.x, sc.y, sc.z) }
                end
                -- Quad meshes (sprites, GUI elements) have exactly one sub mesh: PakAtlasSprite.TextureResource
                -- stores a plain (non-atlas) texture by looping over the sub meshes.
                stubDef.GetSubMeshCount = function(o) local m = rawget(o, "_Mesh") or o.Mesh; return (m == "gui_sprite" or m == "sprite") and 1 or 0 end
                stubDef.GetSubMeshIdFromName = function(o, name) return 0 end
                stubDef.GetSubMeshNameFromId = function(o, id) return "" end
                stubDef.SetMeshShaderParameter = function(o, name, value) local params = rawget(o, "_shaderParams"); if not params then params = {}; rawset(o, "_shaderParams", params) end; params[name] = value end
                stubDef.SetShaderParameter = function(o, name, value)
                    -- Remember per-mesh shader overrides (text fill/outline colors etc.);
                    -- the renderer reads these when drawing.
                    local params = rawget(o, "_shaderParams")
                    if not params then params = {}; rawset(o, "_shaderParams", params) end
                    params[name] = value
                end
                -- (name, source entity): the shadow volume mesh takes the Prince's skinning matrices; the renderer follows
                -- the source's skeleton instance
                stubDef.CopyShaderParameter = function(o, ...)
                    local args, name, src = { ... }, nil, nil
                    for i = 1, select("#", ...) do
                        local a = args[i]
                        if type(a) == "string" and not name then name = a elseif type(a) == "table" and not src then src = a end
                    end
                    if name == "u_BoneMatrices" and src then rawset(o, "__BoneSource", src) end
                end
                stubDef.GetMaterial = function(o) return o._Material or "" end
                -- An entity given a registered shader-material table back (SetFog does it to particle emitters) keeps naming that
                -- material.  Sprites are left as they were: they draw their Texture with the sprite blending, and the named
                -- material (the tutorial arrows' additive one) would change how they look.
                local function material_value(o, m)
                    if type(m) ~= "table" then return m end
                    local mesh = rawget(o, "_Mesh") or o.Mesh
                    if mesh == "sprite" or mesh == "gui_sprite" then return m end
                    return __MaterialNameOf(m) or m
                end
                stubDef.SetMaterial = function(o, m) o._Material = material_value(o, m) end
                -- The "Material" property setter lands here; keep table materials (the video screen's
                -- {ShaderName="video_ext", u_Diffuse="video_ext_tex"}) for the renderer.
                stubDef.__SetMaterial = function(o, i, m) if i == 0 and (type(m) == "table" or type(m) == "string") then o._Material = material_value(o, m) end end
                stubDef.GetSubMeshMaterial = function(o, i) return (o._subMeshMatNames and o._subMeshMatNames[i]) or "" end
                stubDef.SetSubMeshMaterial = function(o, i, m) o._subMeshMatNames = o._subMeshMatNames or {}; o._subMeshMatNames[i] = material_value(o, m) end   -- (a shader material table: its name, as SetMaterial does; the coin glow said so)
                stubDef.GetSubMeshAmbientColor = function(o, i) return o._AmbientColor or Color_White end
                stubDef.GetSubMeshDiffuseColor = function(o, i) return o._DiffuseColor or Color_White end
                stubDef.GetSubMeshSpecularColor = function(o, i) return o._SpecularColor or Color_White end
                stubDef.GetSubMeshShininess = function(o, i) return o._Shininess or 1.0 end
                stubDef.GetSubMeshTexture = function(o, i) return (o._subMeshTextures and o._subMeshTextures[i]) or "" end
                stubDef.SetSubMeshTexture = function(o, i, tex) o._subMeshTextures = o._subMeshTextures or {}; o._subMeshTextures[i] = tex end
                stubDef.SetMesh = function(o, ...) end
            elseif k == "NativePakGeeaFrustum" or k == "NativePakGeeaSceneRenderer" or k == "NativePakGeeaCamera" then
                local cam_props = {
                    AspectRatio = 640 / 1136, CameraOrthoWindowSize = Vector2(2, 3.55),
                    FovY = 60 * math.pi / 180, NearClipDistance = 0.1, FarClipDistance = 1000.0,
                    HeadOffset = Vector3_Zero, ScreenPlaneDistance = 1.0, ViewMatrix = Matrix(),
                    ProjectionMatrix = Matrix(), AutoAspectRatio = true, CameraProjectionType = "Perspective",
                    CameraEnabled = true, ViewportRectangle = Vector4(0, 0, 1, 1), BackColor = Color_Black,
                    GlobalAmbientColor = Color_White, AutoClearColor = true, AutoClearDepth = true,
                    AutoClearStencil = false, AutoResolveMultisampling = false, AutoGenerateMipmaps = false,
                    RenderTarget = 0, VisibilityFlag = "", RenderingPriority = 0,
                    ColorBuffer = { "ScreenColorBuffer" },
                }
                for prop, def_val in pairs(cam_props) do
                    local key = "_" .. prop
                    stubDef["GET_" .. prop] = function(o)
                        local v = rawget(o, key)
                        if v ~= nil then return v end
                        return def_val
                    end
                    stubDef["SET_" .. prop] = function(o, v)
                        rawset(o, key, v)
                        if not o._in_active_cameras then
                            o._in_active_cameras = true
                            table.insert(__ActiveCameras, o)
                        end
                    end
                    stubDef.__OverrideSet["GET_" .. prop] = true
                    stubDef.__OverrideSet["SET_" .. prop] = true
                end
                -- An unset VisibilityFlag means the default scene/layer of the projection type.
                stubDef.GET_VisibilityFlag = function(o)
                    local v = o._VisibilityFlag
                    if v ~= nil and v ~= "" then return v end
                    if o._CameraProjectionType == "Orthographic" then return "DefaultLayer" end
                    return "DefaultScene"
                end
                stubDef.GET_ProjectionMatrix = function(o)
                    local v = o._ProjectionMatrix
                    if v ~= nil then return v end
                    local fov_y = o._FovY or (60.0 * math.pi / 180.0)
                    local near_c = o._NearClipDistance or 0.1
                    local far_c = o._FarClipDistance or 1000.0
                    if far_c < 3500.0 and o.VisibilityFlag ~= "QuestMapLayer" then far_c = 3500.0 end
                    local aspect = o._AspectRatio or (640.0 / 1136.0)
                    if o._CameraProjectionType == "Orthographic" then
                        local sz = o._CameraOrthoWindowSize or Vector2(2, 3.55)
                        local hw = sz.x * 0.5
                        local hh = sz.y * 0.5
                        return Matrix_FromElements(
                            1.0 / hw, 0, 0, 0,
                            0, 1.0 / hh, 0, 0,
                            0, 0, -2.0 / (far_c - near_c), -(far_c + near_c) / (far_c - near_c),
                            0, 0, 0, 1.0
                        )
                    else
                        local ymax = near_c * math.tan(fov_y * 0.5)
                        local xmax = ymax * aspect
                        local m00 = near_c / xmax
                        local m11 = near_c / ymax
                        local m22 = -(far_c + near_c) / (far_c - near_c)
                        local m23 = -(2.0 * far_c * near_c) / (far_c - near_c)
                        return Matrix_FromElements(
                            m00, 0, 0, 0,
                            0, m11, 0, 0,
                            0, 0, m22, m23,
                            0, 0, -1.0, 0
                        )
                    end
                end
                stubDef.GET_ViewMatrix = function(o)
                    local v = o._ViewMatrix
                    if v ~= nil then return v end
                    local pos = o.Position or Vector3_Zero
                    local rot = o.Orientation or Quaternion_Identity
                    local rx = Matrix_FromElements(
                        1,  0,  0, 0,
                        0,  0,  1, 0,
                        0, -1,  0, 0,
                        0,  0,  0, 1
                    )
                    local inv_rot = rot:Inverse()
                    local rot_m = inv_rot:ToMatrix()
                    local trans_m = Matrix_FromElements(
                        1, 0, 0, -pos.x,
                        0, 1, 0, -pos.y,
                        0, 0, 1, -pos.z,
                        0, 0, 0, 1
                    )
                    return rx * (rot_m * trans_m)
                end
                stubDef.DrawText2D = function(o, ...) end
                stubDef.DrawLine = function(o, ...) end
                stubDef.DrawCircle = function(o, ...) end
                stubDef.DrawArc = function(o, ...) end
                stubDef.SetRenderingPriority = function(o, p) o._RenderingPriority = p end
                stubDef.GetRenderingPriority = function(o) return o._RenderingPriority or 0 end
                stubDef.AddRenderGroupAfter = function(o, newGroup, afterGroup)
                    o._renderGroups = o._renderGroups or {}
                    table.insert(o._renderGroups, newGroup)
                end
                stubDef.AddRenderGroupBefore = function(o, newGroup, beforeGroup)
                    o._renderGroups = o._renderGroups or {}
                    table.insert(o._renderGroups, newGroup)
                end
                stubDef.AddRenderGroup = function(o, group)
                    o._renderGroups = o._renderGroups or {}
                    table.insert(o._renderGroups, group)
                end
                stubDef.RemoveRenderGroup = function(o, group)
                    if o._renderGroups then
                        for i, g in ipairs(o._renderGroups) do
                            if g == group then table.remove(o._renderGroups, i); break end
                        end
                    end
                end
                stubDef.SetRenderGroupSortingMethod = function(o, group, method)
                    o._renderGroupSorting = o._renderGroupSorting or {}
                    o._renderGroupSorting[group] = method
                end
                stubDef.GetRenderGroupSortingMethod = function(o, group)
                    return (o._renderGroupSorting and o._renderGroupSorting[group]) or "None"
                end
                stubDef.GetScreenPosition = function(o, pos) return Vector2(320, 568) end
                stubDef.GetWorldPosition = function(o, screenPos, dist) return Vector3(0, 0, 0) end
                local get_cam_ray = function(o, pos2d)
                    if rawget(o, "_CameraProjectionType") ~= "Orthographic" then
                        -- Perspective camera (the fortune cards): a ray from the camera through the touched point.
                        -- pos2d is in [-1, 1] (y up); the camera looks along its +Y, with +X right and +Z up.
                        local fov = o.FovY or o._FovY or (60.0 * math.pi / 180.0)
                        local aspect = o.AspectRatio or o._AspectRatio or (640.0 / 1136.0)
                        local t = math.tan(fov * 0.5)
                        local local_dir = Vector3((pos2d and pos2d.x or 0) * t * aspect, 1, (pos2d and pos2d.y or 0) * t)
                        local len = math.sqrt(local_dir.x * local_dir.x + local_dir.y * local_dir.y + local_dir.z * local_dir.z)
                        local dir = (o.Orientation or Quaternion_Identity) * Vector3(local_dir.x / len, local_dir.y / len, local_dir.z / len)
                        return o.Position or Vector3_Zero, dir
                    end
                    local ortho_sz = o.CameraOrthoWindowSize or Vector2(2, 3.55)
                    local cam_pos = o.Position or Vector3_Zero
                    local wx = cam_pos.x + (pos2d and pos2d.x or 0) * (ortho_sz.x * 0.5)
                    local wz = cam_pos.z + (pos2d and pos2d.y or 0) * (ortho_sz.y * 0.5)
                    local wy = cam_pos.y + 10.0
                    return Vector3(wx, wy, wz), Vector3(0, -1, 0)
                end
                stubDef.GetCameraRay = get_cam_ray
                stubDef.DoCameraRay = get_cam_ray
                -- Cameras are BeforeRender listeners (they hand the view-projection matrix to
                -- RegisterAfterCameraMatrix clients such as the CoinPoolManager).
                stubDef.Register = function(o)
                    local rm = MainProcess and MainProcess.GetEntity and MainProcess:GetEntity("TagRenderManager")
                    if rm and rm.RegisterBeforeRender then rm:RegisterBeforeRender(o) end
                end
                stubDef.Unregister = function(o)
                    local rm = MainProcess and MainProcess.GetEntity and MainProcess:GetEntity("TagRenderManager")
                    if rm and rm.UnregisterBeforeRender then rm:UnregisterBeforeRender(o) end
                end
            elseif k == "NativeFreetypeManager" then
                stubDef.GetFontInfo = function(o, ...) return NativeFreetypeManager:GetFontInfo(...) end
                stubDef.LoadFont = function(o, ...) return NativeFreetypeManager:LoadFont(...) end
                stubDef.UnloadFontTextures = function(o, ...) return NativeFreetypeManager:UnloadFontTextures(...) end
                stubDef.UnloadFont = function(o, ...) return NativeFreetypeManager:UnloadFont(...) end
                stubDef.GetTextMesh = function(o, ...) return NativeFreetypeManager:GetTextMesh(...) end
            elseif k == "NativePakGeeaSoundStreamingEmitter" or k == "NativePakGeeaSoundEmitter" or k == "NativePakGeeaSoundEmitter3D" then
                -- Backed by the software mixer in src/audio/audio.cpp (__Audio_* functions).
                -- The voice handle lives in o._Voice; State is derived from the mixer, so one-shots
                -- report "Stop" again once they finished (the game's emitter pools rely on that).
                local is3d = (k == "NativePakGeeaSoundEmitter3D")
                local function spatial(o)
                    if not is3d then return 1.0, 0.0 end
                    local lp, ep = rawget(_G, "__AudioListenerPos"), o._Values and o._Values.Position
                    if not lp or not ep then return 1.0, 0.0 end
                    local dx, dy, dz = ep.x - lp.x, ep.y - lp.y, ep.z - lp.z
                    local d = math.sqrt(dx * dx + dy * dy + dz * dz)
                    local g = 1.0 / (1.0 + math.max(0, d - 5.0) / 15.0)
                    return math.max(g, 0.15), math.max(-1.0, math.min(1.0, dx / 10.0))
                end
                local function live_update(o)
                    local v = rawget(o, "_Voice")
                    if not v then return end
                    local vals = o._Values
                    local g, p = spatial(o)
                    __Audio_SetParams(v, (vals.Volume or 1.0) * g, vals.Pitch or 1.0, p, vals.Loop and true or false)
                end
                stubDef.OnParameterChange = function(o, what)
                    if what == "Volume" or what == "Pitch" or what == "Loop" or what == "Position" then live_update(o) end
                end
                stubDef.Play = function(o)
                    local vals = o._Values
                    local name = vals and vals.Sound
                    if type(name) ~= "string" or name == "" then return end
                    local old = rawget(o, "_Voice")
                    if old then __Audio_Stop(old, 0) end
                    local g, p = spatial(o)
                    local delay = rawget(o, "Delay")
                    local ch = o.ChannelId
                    rawset(o, "_Voice", __Audio_Play(name, (vals.Volume or 1.0) * g, vals.Pitch or 1.0,
                        vals.Loop and true or false, p, type(delay) == "number" and delay or 0,
                        type(ch) == "string" and ch or (vals.Type or "")))
                end
                stubDef.Stop = function(o)
                    local v = rawget(o, "_Voice")
                    if v then __Audio_Stop(v, 0); rawset(o, "_Voice", nil) end
                end
                stubDef.Pause = function(o) local v = rawget(o, "_Voice"); if v then __Audio_Pause(v) end end
                stubDef.Resume = function(o) local v = rawget(o, "_Voice"); if v then __Audio_Resume(v) end end
                stubDef.OnDestroy = function(o)
                    local v = rawget(o, "_Voice")
                    if v then __Audio_Stop(v, 0); rawset(o, "_Voice", nil) end
                end
                stubDef.GET_State = function(o)
                    local v = rawget(o, "_Voice")
                    return v and __Audio_State(v) or "Stop"
                end
                stubDef.SET_State = function(o, v) end
                stubDef.__OverrideSet["GET_State"] = true
                stubDef.__OverrideSet["SET_State"] = true
                stubDef.IsPlaying = function(o) return stubDef.GET_State(o) == "Play" end
                stubDef.GetDuration = function(o) local v = rawget(o, "_Voice"); return v and __Audio_Duration(v) or 0.0 end
                stubDef.GetTime = function(o) local v = rawget(o, "_Voice"); return v and __Audio_Time(v) or 0.0 end
                stubDef.SetTime = function(o, t) local v = rawget(o, "_Voice"); if v then __Audio_SetTime(v, t) end end
                stubDef.GetVolume = function(o) return o._Values and o._Values.Volume or 1.0 end
                stubDef.SetVolume = function(o, v) o.Volume = v end
                stubDef.FadeOut = function(o, secs)
                    local v = rawget(o, "_Voice")
                    if v then __Audio_Stop(v, secs or 0.5); rawset(o, "_Voice", nil) end
                end
            elseif k == "NativePakGeeaSoundListener3D" then
                stubDef.OnParameterChange = function(o, what, v)
                    if what == "Position" and v then rawset(_G, "__AudioListenerPos", { x = v.x, y = v.y, z = v.z }) end
                end
            elseif k == "NativeGeeaSoundManager" then
                stubDef.OnParameterChange = function(o, ...) end
                stubDef.GetMasterVolume = function(o) return __Audio_GetMaster() end
                stubDef.SetMasterVolume = function(o, v) __Audio_SetMaster(v) end
                stubDef.Mute = function(o, m) __Audio_Mute(m ~= false) end
                stubDef.IsMuted = function(o) return __Audio_IsMuted() end
            elseif k == "NativePakMotionCollision" then
                __PhysicsDefineStub(k, stubDef)
            elseif k:sub(1, 10) == "NativeEdge" then
                __EdgeDefineStub(k, stubDef)
            elseif k == "NativeVideoPlayer" then
                -- Backed by the Media Foundation player in src/runtime/video_player.cpp.
                local video_props = {
                    VideoName = "", VideoOutputTexture = "video_ext_tex", VideoLoop = false,
                    VideoSpeedFactor = 1.0, VideoVolume = 1.0, VideoTargetRotationMatrix = Matrix(),
                }
                for prop, def_val in pairs(video_props) do
                    stubDef["GET_" .. prop] = function(o)
                        local v = rawget(o, "_" .. prop)
                        if v ~= nil then return v end
                        return def_val
                    end
                    stubDef["SET_" .. prop] = function(o, v) rawset(o, "_" .. prop, v) end
                    stubDef.__OverrideSet["GET_" .. prop] = true
                    stubDef.__OverrideSet["SET_" .. prop] = true
                end
                local function open_video(o)
                    local name = rawget(o, "_VideoName")
                    local dur = nil
                    if type(name) == "string" and name ~= "" then dur = __Video_Open(name) end
                    rawset(o, "_VideoDuration", dur or 0)
                    rawset(o, "_VideoOpen", dur ~= nil)
                end
                stubDef.SET_VideoName = function(o, v) rawset(o, "_VideoName", v); open_video(o) end
                stubDef.VideoPlay = function(o)
                    if not rawget(o, "_VideoOpen") then open_video(o) end
                    if rawget(o, "_VideoOpen") then
                        __Video_Play()
                        rawset(_G, "__VideoActive", o)
                    elseif o.OnVideoFinish then
                        -- no decodable video: behave as if it ended at once so the game flow continues
                        o:OnVideoFinish()
                    end
                end
                stubDef.VideoPause = function(o) if rawget(o, "_VideoOpen") then __Video_Pause() end end
                stubDef.VideoStop = function(o)
                    if rawget(o, "_VideoOpen") then __Video_Stop() end
                    if rawget(_G, "__VideoActive") == o then rawset(_G, "__VideoActive", nil) end
                end
                stubDef.VideoGetState = function(o) return rawget(o, "_VideoOpen") and __Video_State() or "StateStopped" end
                stubDef.VideoGetDuration = function(o) return rawget(o, "_VideoDuration") or 0 end
                stubDef.VideoGetFrameRate = function(o) return 30.0 end
                stubDef.VideoGetFrameCount = function(o) return math.floor((rawget(o, "_VideoDuration") or 0) * 30) end
                stubDef.GET_VideoCurrentTime = function(o) return rawget(o, "_VideoOpen") and __Video_Time() or 0.0 end
                stubDef.__OverrideSet["GET_VideoCurrentTime"] = true
                stubDef.GET_VideoCurrentFrame = function(o) return math.floor((rawget(o, "_VideoOpen") and __Video_Time() or 0.0) * 30) end
                stubDef.__OverrideSet["GET_VideoCurrentFrame"] = true
            end

            -- Debug aid: TIMERUN_LOG_STUBS=calls counts the calls of every hand-written native method (reported at exit).
            if os.getenv and os.getenv("TIMERUN_LOG_STUBS") == "calls" then
                local counts = rawget(_G, "__StubCalls")
                if not counts then counts = {}; rawset(_G, "__StubCalls", counts) end
                for name, fn in pairs(stubDef) do
                    if type(fn) == "function" then
                        local key = k .. ":" .. name
                        stubDef[name] = function(...)
                            counts[key] = (counts[key] or 0) + 1
                            return fn(...)
                        end
                    end
                end
            end

            rawset(t, k, { stubDef })
            in_stub[k] = nil
            return rawget(t, k)
        end
    })

