-- Boot script of LuaHost_BootGame (lua_host.cpp): fallbacks and hooks. The files of this folder are joined and run as one chunk, "engine/boot".
-- Native method prefixes, the property fallback chain, CloneTable, and the hooks (ListCodeFiles, LoadModule, SectionGeneratorBase).
    -- NOTE: "Is*" / "Has*" are deliberately NOT treated as native method prefixes.
    -- The game scripts use them as optional boolean flags (e.g. `if entity.HasAnimation`,
    -- `if o.IsAtlas`).  Returning a dummy function for a missing flag made every such
    -- check truthy (all static Flash sprites were treated as animated, ...).
    -- Debug aid: TIMERUN_LOG_STUBS=1 prints every unimplemented native method the first time it is called.
    if os.getenv and os.getenv("TIMERUN_LOG_STUBS") then rawset(_G, "__LogStubs", {}) end
    local method_prefixes = {
        "Get", "Set", "Create", "Destroy", "Register", "Unregister",
        "Update", "Start", "Stop", "Enable", "Disable", "Load", "Unload", "Add",
        "Remove", "Clear", "Reset", "Apply", "Play", "Pause", "Resume", "Send",
        "Receive", "Notify", "Trigger", "Show", "Hide", "Attach", "Detach",
        "Bind", "Unbind", "Connect", "Disconnect", "Find", "Compute", "Calculate",
        "Check", "Init", "DeInit", "On", "Raycast", "Flush", "Togger"
    }
    local function is_method_name(name)
        if type(name) ~= "string" or name == "" or name:sub(1, 1) == "_" then return false end
        if name == "TriggerTag" then return false end   -- a data field, not a native method
        for _, p in ipairs(method_prefixes) do
            if name:sub(1, #p) == p then
                return true
            end
        end
        return false
    end

    local dummy_ui_elem = {
        Visible = false,
        IsEnabled = false,
        Text = "",
        SetVisible = function() end,
        SetEnable = function() end,
        SetAlpha = function() end,
        PlayAnimation = function() end,
        StopAnimation = function() end,
        GetEntity = function() return nil end,
        Destroy = function() end,
        Update = function() end,
        OnUpdate = function() end,
        SetValues = function() end,
        SetTotalElements = function() end,
        StopBlur = function() end,
        StartBlur = function() end,
        GetIsLoading = function() return false end,
        EndLoading = function() end,
    }
    dummy_ui_elem.Content = dummy_ui_elem

    local fb_cache = setmetatable({}, { __mode = "k" })

    -- (whether a class is, or is built on, a native engine class: asked for every property a page-building entity does not have, so the answer is kept per class name;
    -- it was worked out again, with its closure, for each of the thousands of lookups of a page that is made)
    local function class_has_native(name, visited)
        if not name or type(name) ~= "string" then return false end
        if name:sub(1, 6) == "Native" or name:find("Native") or name:find("Sound") or name:find("Animation") or name:find("Camera") or name:find("Renderer") then return true end
        if name == "DeviceManager" or name == "RenderManager" or name == "iOSInputManager" or name == "TouchInputManager" or name == "AccessoryDisabler" then return true end
        visited = visited or {}
        if visited[name] then return false end
        visited[name] = true
        local defs = ClassDefinitionMap[name]
        if defs then
            for _, def in ipairs(defs) do
                if def.__BaseClassList then
                    for _, b in ipairs(def.__BaseClassList) do
                        if class_has_native(b, visited) then return true end
                    end
                end
            end
        end
        return false
    end

    local native_class_cache = {}
    local function class_is_native(cname)
        local c = native_class_cache[cname]
        if c == nil then c = class_has_native(cname) and true or false; native_class_cache[cname] = c end
        return c
    end

    local function fallback_chain(o, k)
            
                if k == "GetSubMeshCount" then return function() return 0 end
                elseif k == "GetSubMeshIdFromName" then return function() return 0 end
                elseif k == "GetSubMeshNameFromId" then return function() return "" end
                elseif k == "GetSubMeshMaterial" then return function() return {} end
                elseif k == "GetSubMeshAmbientColor" or k == "GetSubMeshDiffuseColor" or k == "GetSubMeshSpecularColor" then return function() return Color_White end
                elseif k == "GetSubMeshShininess" then return function() return 1.0 end
                elseif k == "GetSubMeshTexture" then return function() return "" end
                elseif k == "GetScreenSize" then return function(self, idx) return Vector2(640, 1136) end
                elseif k == "GetScreenPosition" then return function(self, pos) return Vector2(320, 568) end
                elseif k == "GetWorldPosition" then return function(self, screenPos, dist) return Vector3(0, 0, 0) end
                elseif k == "Screens" then return { Vector2(640, 1136) }
                elseif k == "ColorBuffer" then return { "ScreenColorBuffer" }
                elseif k == "DepthStencilBuffer" then return "ScreenDepthBuffer"
                elseif k == "RenderTarget" or k == "OutputRenderTarget" then return 0
                elseif k == "BoundingBox" then
                    return { Min = Vector3_Zero, Max = Vector3_UnitScale, Size = Vector3_UnitScale, Offset = Vector3_Zero, Center = Vector3_Zero }
                elseif k == "CollisionsReports" or k == "TriggersReports" or k == "FilteredReports" then
                    return function() return {} end
                elseif k == "EmitParticle" or k == "DiscardParticle" then
                    return function(...) end
                elseif k == "GetParticleCount" then
                    return function(...) return 0 end
                elseif k == "GetDevicePpi" then return function() return 326 end
                elseif k == "GetTouchEvents" or k == "GetTouchPressedEvents" or k == "GetTouchHeldEvents" or k == "GetTouchReleasedEvents" or k == "GetTouchCanceledEvents" or k == "GetTextInputEvents" or k == "GetKeyIdList" then
                    return function() return {} end
                elseif k == "GetTouchCount" or k == "GetTouchPressedCount" or k == "GetTouchHeldCount" or k == "GetTouchReleasedCount" or k == "GetTouchCanceledCount" then
                    return function() return 0 end
                elseif k == "GetMousePresent" or k == "IsConnected" then
                    return function() return true end
                elseif k == "GetWheelDeltaMove" then
                    return function() return 0 end
                elseif k == "GetDeltaMove" then
                    return function() return Vector2(0, 0) end
                elseif k == "GetMaxTouches" then
                    return function() return 10 end
                elseif k == "GetButtonCount" then
                    return function() return 3 end
                elseif k == "IsPressed" or k == "IsReleased" or k == "IsHeld" then
                    return function() return false end
                elseif k == "ShowLoadingDots" or k == "HideLoadingDots" or k == "ShowSplashcscreen" or k == "ShowSplashscreen" or k == "HideSplashscreen" or k == "ShowElementToAnim" or k == "HideElementToAnim" or k == "DoAnimation" then
                    return function() end
                elseif k == "ForceUpdate" then
                    -- native PakUpdatable::ForceUpdate: run the update handler once, right now
                    return function(self) if self.OnUpdate then self:OnUpdate() end end
                elseif k == "OnParameterChange" then
                    return function(...) end
                elseif k == "SetRootNode" then
                    return function(self, node) self._RootNode = node end
                elseif k == "GetRootNode" then
                    return function(self) return self._RootNode end
                elseif k == "SetReferencePose" then
                    return function(self, name) self._ReferencePose = name end
                elseif k == "GetJointsCount" then
                    return function(self) return 0 end
                elseif k == "GetParentJointId" then
                    return function(self, idx) return -1 end
                elseif k == "GetBonesTransform" then
                    return function(self, space) return make_bones_transform() end
                elseif k == "GetIndexOfJointNamed" then
                    return function(self, name) return 0 end
                elseif k == "BoneTransforms" then
                    return make_bones_transform()
                elseif k == "AddRenderGroupAfter" or k == "AddRenderGroupBefore" or k == "AddRenderGroup" or k == "RemoveRenderGroup" or k == "SetRenderGroupSortingMethod" or k == "Register" or k == "Unregister" then
                    return function(...) end
                elseif k == "GetRenderGroupSortingMethod" then
                    return function(...) return "None" end
                elseif k == "VideoCurrentTime" then return 0.0
                elseif k == "VideoCurrentFrame" then return 0
                elseif k == "VideoLoop" then return false
                elseif k == "VideoSpeedFactor" or k == "VideoVolume" then return 1.0
                elseif k == "VideoOutputTexture" then return "video_ext_tex"
                elseif k == "VideoTargetRotationMatrix" then return Matrix()
                elseif k == "VideoGetDuration" then return function() return 28.0 end
                elseif k == "VideoGetState" then return function() return "StatePlaying" end
                elseif k == "VideoGetFrameRate" then return function() return 30.0 end
                elseif k == "VideoGetFrameCount" then return function() return 840 end
                elseif k == "VideoPlay" or k == "VideoPause" or k == "VideoStop" then return function() end
                end
            
                if k == "IsDestroyed" or k == "IsDestroying" or k == "IsEnable" or k == "IsEnabled" or k == "ParentTransform" then
                    return nil
                end
            
                local cls = o.__Class
                if cls and cls.__GetterMap and cls.__GetterMap[k] ~= nil then
                    return nil
                end

                local cname = o.ClassName or (cls and cls.ClassName) or ""
                local is_native = class_is_native(cname)

                if is_native and is_method_name(k) then
                    local logged = rawget(_G, "__LogStubs")
                    local key = cname .. ":" .. k
                    local fn = function(self, ...)
                        if logged and not logged[key] then
                            logged[key] = true
                            print("[STUBCALL] " .. key)
                        end
                        return nil
                    end
                    return fn
                end
                return nil
    end

    local dummy_ui_keys = { _facebookIcon = true, _fbConnectGem = true, _connectRewardTxt = true, _fbConnectBtn = true, _UserRewardBtn = true, _UserRewardTxt = true, _inviteBtn = true, _inviteTxt = true, DailyBonusMenu = true }
    -- Hook CreateInstance with safe metatable fallback
    local orig_CreateInstance = CreateInstance
    CreateInstance = function(classArg, moduleNamespace, initialTable)
        local res = orig_CreateInstance(classArg, moduleNamespace, initialTable)
        if res and type(res) == "table" and (classArg == "DailyBonusPage" or res.ClassName == "DailyBonusPage") then
            res.HideAction = function(self)
                if self.DailyBonusMenu and type(self.DailyBonusMenu) == "table" then
                    if self.DailyBonusMenu.Destroy then
                        pcall(function() self.DailyBonusMenu:Destroy() end)
                    end
                end
                self.DailyBonusMenu = false
                if MainMenuProcess and MainMenuProcess.BlurHandler and MainMenuProcess.BlurHandler.StopBlur then
                    pcall(function() MainMenuProcess.BlurHandler:StopBlur() end)
                end
            end
        end
        if res and type(res) == "table" and res.__Class and res.__Class.__Metatable then
            local mt = res.__Class.__Metatable
            if not rawget(mt, "__safe_index_installed") then
                rawset(mt, "__safe_index_installed", true)
                local prev_index = mt.__index
                local ccache = fb_cache[mt]
                if not ccache then ccache = {}; fb_cache[mt] = ccache end
                mt.__index = __MakeSafeIndex(prev_index, function(o, k, v)
                    -- slow path: a nil result the native wrapper found neither dummy nor cached
                    local r = fallback_chain(o, k)
                    if r == nil then ccache[k] = false elseif type(r) == "function" then ccache[k] = r end
                    -- Debug aid (TIMERUN_LOG_STUBS): a name that no class defines, answered with a canned value / do-nothing function
                    local logged = rawget(_G, "__LogStubs")
                    if logged and r ~= nil and type(k) == "string" and k:sub(1, 2) ~= "__" then
                        local key = "fallback " .. tostring(o.ClassName or (o.__Class and o.__Class.ClassName)) .. ":" .. k
                        if not logged[key] then logged[key] = true; print("[STUBCALL] " .. key) end
                    end
                    return r
                end, ccache, dummy_ui_keys, dummy_ui_elem)
            end
        end
        return res
    end

    -- CloneTable: native deep copy that keeps metatables (see lua_CloneTable)
    CloneTable = __CloneTable

    -- Hook ListCodeFiles for CosmosOverrides
    local orig_ListCodeFiles = ListCodeFiles
    ListCodeFiles = function(dir)
        if (dir == "" or dir == ".") and rawget(_G, "__moduleDefDir") and rawget(_G, "__moduleDefDir") ~= "" then
            dir = __moduleDefDir
        end
        return orig_ListCodeFiles(dir)
    end

    -- Hook LoadModule to fix empty CodeFiles entries
    local orig_LoadModule = LoadModule
    LoadModule = function(desc)
        local f = type(desc) == "table" and desc.FilePath or desc
        local modDef = ModuleDefMap[f]
        if modDef and modDef.CodeFiles then
            for i, cf in ipairs(modDef.CodeFiles) do
                if cf == "" or cf == "." then
                    modDef.CodeFiles[i] = modDef._moduleDefDir
                end
            end
        end
        return orig_LoadModule(desc)
    end

    print("[HOST] === 2. Creating MainProcess ===")
    if not rawget(ClassDefinitionMap, "MainProcess") then
        MainClass {
            OnCreate = function(o)
                o:CreateEntity("ServiceManager")
            end
        }
    end
    local proc = _OnCreate()
    print("[HOST] _OnCreate() returned: " .. tostring(proc))

    print("[HOST] === 3. Loading PoPRunner/PreLoadingFlag_PC.def ===")
    LoadModuleAndFreezeUntilIsLoaded("PoPRunner/PreLoadingFlag_PC.def")
    print("[HOST] PreLoadingFlag_PC.def loaded! Starting module...")
    local inst = StartModule("PoPRunner/PreLoadingFlag_PC.def")
    print("[HOST] PreLoadingFlag_PC.def started! Returned instance: " .. tostring(inst))

    if rawget(_G, "__ForceIntro") then
        rawset(_G, "SKIP_GAMEINTRO_CINEMATIC", false)
        rawset(_G, "FORCE_GAMEINTRO_CINEMATIC", true)
    else
        rawset(_G, "SKIP_GAMEINTRO_CINEMATIC", true)
    end

    -- Hook SectionGeneratorBase to stream sections ahead reliably
    local sgDefs = rawget(ClassDefinitionMap, "SectionGeneratorBase")
    if sgDefs and sgDefs[1] then
        local sgDef = sgDefs[1]
        local orig_GNS = sgDef.GenerateNewSections
        if orig_GNS then
            sgDef.GenerateNewSections = function(self, a1, a2)
                local guard = 0
                while (#self._ActiveSections - self._CurrentSectionIndex < self.MaxSectionsAhead) and (guard < 10) do
                    guard = guard + 1
                    if #self._IncomingSections == 0 then
                        if not self.Parent.StopSectionGeneration then
                            self:GeneratePatternSets(true)
                        end
                    end
                    if #self._IncomingSections == 0 then
                        break
                    end
                    orig_GNS(self, a1, a2)
                    a1 = false
                end
                if #self._IncomingSections == 0 then
                    if not self.Parent.StopSectionGeneration then
                        self:GeneratePatternSets(true)
                    end
                end
            end
            print("[HOST] Hooked SectionGeneratorBase:GenerateNewSections to auto-stream upcoming sections!")
        end
    end

    local gwDefs = rawget(ClassDefinitionMap, "GameWorld")
    if gwDefs and gwDefs[1] then
        local gwDef = gwDefs[1]
        local orig_RGW = gwDef.RefreshGameWorld
        if orig_RGW then
            gwDef.RefreshGameWorld = function(self)
                orig_RGW(self)
                if self.SectionGenerators and self.SectionGenerators[1] then
                    self.SectionGenerators[1]:GenerateNewSections()
                end
            end
            print("[HOST] Hooked GameWorld:RefreshGameWorld to populate initial section buffer!")
        end
    end
    