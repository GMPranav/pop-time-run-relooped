-- Logs every Avatar state change (state, CanWallRun, lane, position) to the run log as [ST].
-- Run: TimeRun_PC.exe --exec-at 1 --exec-count 1000000 --exec-file tools/debug/avatar_states.lua
-- then look at game/logs/timerun.log (lines start with the frame number).
local av = MainMenuProcess and MainMenuProcess.Game and MainMenuProcess.Game.Avatar
if av then
    local p = av.Position
    ST_LAST = ST_LAST or ""
    local s = tostring(av.CurrentState) .. " wall=" .. tostring(av.CanWallRun) .. " lane=" .. tostring(av.CurrentLaneNo)
    if s ~= ST_LAST then
        ST_LAST = s
        print(string.format("[ST] %s pos=(%.2f,%.2f,%.2f) fall=%s", s, p.x, p.y, p.z, tostring(av.FallingSpeed)))
    end
end
