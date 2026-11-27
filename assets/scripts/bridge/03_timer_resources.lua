-- Engine globals the port provides, part 3 of 6: The Spark2 version and diagnostics, the Timer subsystem (Timer_*), ResourcesLoading.
-- (the files of this folder are joined and run as one chunk, "engine/bridge": they share their local variables)
-- Spark2 Version & Diagnostics
function LuaSpark2_GetVersion() return "2.0.5" end
function LuaSpark2_GetRevId() return "23498" end
function LuaSpark2_CheckOverflows() end
function LuaSpark2_ReportLeaks() end
function LuaSpark2_StartRaster(...) end
function LuaSpark2_StopRaster(...) end
function LuaSpark2_SetProfilingString(...) end
function LuaSpark2_RetrieveLogs() return {} end
function LuaSpark2_PrintLog(msg) print("[LUA_LOG] " .. tostring(msg)) end
function LuaSpark2_SetRasterSystemType(...) end
function LuaSpark2_StartServer() end
function LuaSpark2_StopServer() end
function LuaSpark2_SaveRasterInfo(...) end
function LuaSpark2_EnableRasterSystem(...) end

function LuaSpark2_OnEntryInit() print("[HOST] LuaSpark2_OnEntryInit") end
function LuaSpark2_OnCreateStart() print("[HOST] LuaSpark2_OnCreateStart") end
function LuaSpark2_OnCreateEnd() print("[HOST] LuaSpark2_OnCreateEnd") end
function LuaSpark2_OnUpdateStart() end
function LuaSpark2_OnUpdateEnd() end
function LuaSpark2_OnDestroyStart() end
function LuaSpark2_OnDestroyEnd() end

-- Timer Subsystem
local sim_clock = 0
function Timer_Create() return { start = sim_clock, cur = sim_clock, prev = sim_clock } end
function Timer_Destroy(t) end
function Timer_Reset(t) t.start = sim_clock; t.cur = sim_clock; t.prev = sim_clock end
function Timer_Update(t) sim_clock = sim_clock + 1/60; t.prev = t.cur; t.cur = sim_clock end
function Timer_GetElapsedTime(t) return t.cur - t.prev end
function Timer_GetTotalTime(t) return t.cur - t.start end
function Sleep(s) end

FrameCount = 0
Dt = 1 / 60
AbsoluteTime = 0

-- ResourcesLoading Subsystem
function ResourcesLoading_RegisterFile(f) end
function ResourcesLoading_RegisterFolder(d) end
function ResourcesLoading_AddReference(f, rtype) end
function ResourcesLoading_RemoveReference(f, rtype) end
function ResourcesLoading_AddReferencesFromFolder(d) end
function ResourcesLoading_RemoveReferencesFromFolder(d) end
function ResourcesLoading_FlushLoadingQueues() end
function ResourcesLoading_GetResourceLoadingState(f) return 1 end
function ResourcesLoading_GetFolderLoadingState(d) return 1, 1 end
function ResourcesLoading_AddReferencesFromFile(f, rtype, sync) end

local orig_loadstring = loadstring
loadstring = function(str, chunkname)
    local fn, err = orig_loadstring(str, chunkname)
    if not fn then
        print(string.format("[LOADSTRING ERROR] %s (chunk: %s)", tostring(err), tostring(chunkname)))
        return function(...) end
    end
    return fn
end

function AddDllDirectory(d) end
function ResourceManager_RegisterResourceTypeAlias(a, b) end
function UbiMobileAuth_Init() end
function UbiMobileAuth_DeInit() end

