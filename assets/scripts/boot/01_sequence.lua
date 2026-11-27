-- NOTE: the files of this folder are joined in file name order and run as ONE chunk, "engine/boot" (src/runtime/lua_scripts.h).
-- A 'local' declared in one file is visible in the files after it (and counts toward the chunk's limit of 200 locals); a global is a global of the whole game.
-- Name a new local so that it does not hide one of an earlier file.
--
-- Boot script of LuaHost_BootGame (lua_host.cpp): boot sequence. The files of this folder are joined and run as one chunk, "engine/boot".
-- The boot sequence: require of the class system's entry points, the filtered boot log, the ModuleDefMap hook, default bone tables.

    print("[HOST] === 1. Requiring __ClassSystem/EntryPoints ===")
    require("__ClassSystem/EntryPoints")
    print("[HOST] EntryPoints loaded! Calling Spark2_Init()...")
    Spark2_Init()
    print("[HOST] Spark2_Init() completed successfully!")
    assert(loadstring(__ClassOverridesSource, "=engine/overrides"))()

    -- Filtered log: suppress high-volume routine boot noise, surface errors/warnings
    local _log_suppress_patterns = {
        "StartServiceWithName", "Finished Service Manager",
        "service .+ has %d+ references",
        "Register media folders for module",
        "Preprocessing code files for module",
        "Registering class ",
        "%-%-%-%-", -- separator lines
    }
    -- Per-asset loading chatter: only with --verbose
    local _log_verbose_patterns = {
        "^Loading media folders for module", "^Loading flash ", "^Creating RenderGroups",
        "^PARSED %%s from LUA", "^Loading code files for module", "^Loading media type", "^Parsing JSON",
        "^Injecting class", "^Process .+ start", "^_GUI/Media$",
    }
    -- Messages repeat with only numbers changing; show the first few of each kind, count the rest
    -- (reported by LuaHost_ReportState at exit as "[SUMMARY] N hidden").
    local _log_seen, _log_hidden = {}, {}
    __LogHidden = _log_hidden
    local function log_repeat_ok(tag, msg)
        local key = tag .. msg:gsub("%d+%.?%d*", "#"):sub(1, 90)
        local n = (_log_seen[key] or 0) + 1
        _log_seen[key] = n
        if n <= 4 then return true end
        _log_hidden[key] = n - 4
        return false
    end
    local real_log = function(...)
        local parts = {}
        for i = 1, select("#", ...) do
            parts[i] = tostring(select(i, ...))
        end
        local msg = table.concat(parts, " ")
        for _, pat in ipairs(_log_suppress_patterns) do
            if msg:find(pat) then return end
        end
        if not __Verbose then
            for _, pat in ipairs(_log_verbose_patterns) do
                if msg:find(pat) then return end
            end
            if not log_repeat_ok("LOG ", msg) then return end
        end
        print("[LUA_LOG] " .. msg)
    end
    -- Keep an error logger that still filters the known-harmless class-system duplicate warnings
    local real_error_log = function(...)
        local parts = {}
        for i = 1, select("#", ...) do
            parts[i] = tostring(select(i, ...))
        end
        local msg = table.concat(parts, " ")
        -- Suppress known-harmless Spark2 class system messages:
        --   1. Duplicate class declarations when both a platform .def and Common.def load same classes
        --   2. "Bad element at integer index" = annotation tables falling through when AnnotationManager
        --      is absent (FINAL build mode strips the #ifndef FINAL annotation handler in ClassSystem.lua)
        --   3. Private property override warnings from our NativeXxx stubs that pre-declare those methods
        if msg:find("declare class .+ twice") or msg:find("You may want to use __override") then return end
        if msg:find("Bad element at integer index") then return end
        if msg:find("trying to override private property") then return end
        -- The Lua PostEffect classes allocate render targets; post processing is native (postfx.cpp)
        if msg:find("RenderTargetTexture not implemented") or msg:find("CreateDepthStencilBuffer not implemented") then return end
        if not log_repeat_ok("ERR ", msg) then return end
        print("[LUA_ERR] " .. msg)
    end
    LogMessage = real_log
    LogLoading = real_log
    LogWarning = real_log
    LogError = real_error_log
    Debug = real_log
    PrintLine = real_log

    -- Intercept ModuleDefMap writes
    local real_map = ModuleDefMap
    local proxy_map = setmetatable({}, {
        __index = real_map,
        __newindex = function(t, k, v)
            real_map[k] = v
        end
    })
    ModuleDefMap = proxy_map

    local function make_default_bone()
        return {
            Position = Vector3_Zero,
            Orientation = Quaternion_Identity,
            Scale = Vector3_UnitScale
        }
    end

    local function make_bones_transform()
        local t = {}
        local mt = {
            __index = function(tbl, k)
                return make_default_bone()
            end
        }
        return setmetatable(t, mt)
    end

