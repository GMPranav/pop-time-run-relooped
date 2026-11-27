-- Class overrides, part 5 of 11 (the files of this folder are joined and run as one chunk, "engine/overrides"; the index is 00_index.lua):
-- Fixes of the settings loader, the analytics tracker and the reward screens, the rewind bar, the character shop panel, the friction and mission popups,
-- the Weekly Hunt (its week, artefacts and button) and the fortune cards' ray cast.
-- A preset / settings file the loader cannot give content for (the parser returns an empty table where the device returns
-- nothing) must leave the stored value alone.  Parsed as a leaf it stored the string "nil" for the file, and the next
-- load of a real preset into the same slot (Fortune Hunt's vortex transition: CurrentPreset) failed indexing that string.
overrides.VariableTreeLoader = function(def)
    local orig = def._ParseTable
    def._ParseTable = function(self, t, ...)
        if type(t) == "table" and t.subNodes == nil and t.type == nil and t.value == nil then return end
        return orig(self, t, ...)
    end
end

-- The analytics tracker has a handler per game event (run stopped, store visited, ...) that reads online state (the weekly hunt
-- manager, the Facebook id, the server version).  Offline that state is missing, and a failing tracker raised an error in the
-- middle of the message chain of the event it was only observing (Fortune Hunt's game over).  Tracking never matters to the game.
overrides.FlurryManager = function(def)
    for name, fn in pairs(def) do
        if type(fn) == "function" and name:match("^On.*Tracking$") then
            def[name] = function(...) pcall(fn, ...) end
        end
    end
end

-- The quest reward screen (cyan vortex, "QUEST COMPLETED +1x MULTIPLIER", "TAP TO CONTINUE") is shown when a quest is done.
-- With no character or item to unlock it hands over to the fortune cards (MysteryPage), which have a scene of their own
-- (black with green smoke): the reward screen must not stay behind the cards, where its tap text also ends up under the
-- DONE button.
-- The Daily Challenge Completed screen is made like the screens that unlock something after a quest: its page is in the middle layer (drawn over the whole
-- window, where it was in the popup layer, which only reaches the game's box), the swirl is made there, and the dimming layer is an opaque black box
-- (their ShowAction sets the texture "BigBlackBg" on it).  Without that the swirl only fills the box and the rest of a wider window is black.
overrides.DailyChallengeGratificationPage = function(def)
    pcall(function() def.SpiralFrictionMenu.GUILayer = "CommonMiddleLayer" end)
    def.PlaySpiralGratificationEffect = function(self)
        self:DestroySpiralGratificationEffect()
        if not rawget(_G, "USE_VFX") then return end
        local ok, err = pcall(function()
            local p = self.OrbTexture.Position
            rawset(self, "_spiralGratificationEffect", self:CreateEntity("PopSpartikleGroup", {
                FxPresetGroup = "FxSpiralGratification", Position = Vector3(p.x, p.y + 0.5, p.z), WarmupPeriod = 3.0,
                VisibilityFlags = { { "CommonMiddleLayer", "Overlay" } } }))
        end)
        if not ok then print("[DAILY] swirl failed: " .. tostring(err)) end
    end
    after(def, "ShowAction", function(self)
        pcall(function() self.SpiralFrictionMenu.Content:GetEntity("TransparentBg").Texture = "BigBlackBg" end)
    end)
end
-- In the bonus dimensions the rewind bar is hidden (EnableBar(false)), but the glow and the pulsing swirl around it are particle effects of their own that the bar
-- starts when the rewind becomes available (OnCoolDownEnd, OnProgressUpStarted, PlayRewindFull ...): they were left floating where the bar is.  While the bar is
-- off those effects are not started, and the ones that run are stopped.
overrides.UI_Hud_NewRewindBar = function(def)
    for _, name in ipairs({ "OnRewindPressed", "OnPrinceDeath", "PlayRewindDeathVfx" }) do
        local orig = def[name]
        if orig then
            def[name] = function(self, ...)
                rawset(_G, "__PerfTrace", 240)
                print("[REWIND] " .. name .. ": the next 240 frames are traced")
                return orig(self, ...)
            end
        end
    end
    local function bar_off(self) return rawget(self, "EnableSotBar") == false end
    local function quiet(self)
        if not bar_off(self) then return end
        for _, k in ipairs({ "_swirlParticle", "_swirlParticleRewind" }) do
            local e = rawget(self, k)
            if e and not rawget(e, "IsDestroyed") then pcall(function() e.IsEmitting = false end) end
        end
        pcall(function() if self.DestroyRewindFull then self:DestroyRewindFull() end end)
    end
    for _, name in ipairs({ "OnCoolDownStarted", "OnProgressUpStarted", "OnCoolDownEnd", "OnUpdate" }) do
        after(def, name, quiet)
    end
    local play = def.PlayRewindFull
    if play then def.PlayRewindFull = function(self, ...) if bar_off(self) then return end return play(self, ...) end end
end
overrides.QuestReward = function(def)
    after(def, "ShowAction", function(self)
        if rawget(self, "_isFortuneCard") then
            pcall(function() self.QuestRewardMenu.Content.JSonContent:SetActive(false) end)
        end
    end)
end

-- Closing the character shop panel: tolerate a missing scroll list / panel and always end up on a page.
overrides.CharactersShopUpPage = function(def)
    -- The page's Flash content is kept (hidden) when it is left: its ShowAction reuses existing content and replays the
    -- panel animation that builds the scroll list, so reopening skips the ~100-180 ms layout build.
    local orig_hide = def.HideAction
    local orig_change = def.ChangeCharacter
    def.ChangeCharacter = function(self, ...)
        unlock_all_skins()
        no_invite_requirement()
        return orig_change(self, ...)
    end
    local orig_show = def.ShowAction
    def.ShowAction = function(self, ...)
        unlock_all_skins()
        no_invite_requirement()
        -- A reopened page always starts on the Characters tab (the kept content still has the tab the player left on).
        local cb, wb, pb = rawget(self, "_characterButton"), rawget(self, "_weaponsButton"), rawget(self, "_purchaseButton")
        if cb and wb then
            cb.Texture = "BlueTabFeedback"; cb.IdleTexture = "BlueTabFeedback"
            wb.Texture = "BlueTab"; wb.IdleTexture = "BlueTab"
            if pb then pb.CurrentSetUp = "Characters" end
        end
        return orig_show(self, ...)
    end
    def.HideAction = function(self, ...)
        local menu = self.CharactersShopUpMenu
        local json = menu and menu.Content and menu.Content.JSonContent
        if not json then return orig_hide(self, ...) end
        self.IsShown = false
        json:SetActive(false)
        if MainMenuProcess.Game then MainMenuProcess.Game.ActiveGamePreset = "VortexWeatherPresetgamestart.jsv" end
        MainMenuProcess.BlurHandler:StopBlur()
    end
    def.PlayPanelDownAnimation = function(self)
        if self.ScrollList then
            pcall(function() self.ScrollList:Destroy() end)
            self.ScrollList = false
        end
        if self._menuPanel and self._menuPanel.PlayAnimation then
            pcall(function() self._menuPanel:PlayAnimation("TabDown") end)
        end
        pcall(function()
            MessageStation:SendMessage("SoundManager", "OnPlayWorldSFX", "snd_ui_swish_down")
        end)
        if self.OnPanelDownAnimationFinished then
            self:OnPanelDownAnimationFinished()
        elseif MainMenuProcess and MainMenuProcess.SwitchPage then
            MainMenuProcess:SwitchPage({ PageName = "MainPage" })
        end
    end
end

-- Friction popups that only lead to the mobile stores, real-money packs or online services: never queued.
-- Rate us ("Like the game? Give us an epic rating!"), the starter / combo / triple combo / conversion packs ("LIMITED
-- TIME OFFER!"), the gem and orb sale, the Facebook connect popup and the "SUPPORT US!" survey. The upgrade offers and the
-- "unlocked" popups are in-game and stay.
local mobile_only_popups = {
    FrictionPopUpRateUs = true, FrictionPopUpSurvey = true, FrictionPopUpFacebook = true, FrictionPopUpSale = true,
    FrictionPopUpStarterPack = true, FrictionPopUpComboPack = true, FrictionPopUpTripleComboPack = true,
    FrictionPopUpConversionPack = true,
    FrictionPopUpUpgradeSOT = true, FrictionPopUpSot = true,   -- ("upgrade your energy": the energy (Sand of Time) is not part of this port)
}
overrides.FrictionPopUpManager = function(def)
    local orig_queue = def.OnQueueFrictionPopups
    def.OnQueueFrictionPopups = function(self, name, ...)
        if mobile_only_popups[name] then return end
        return orig_queue(self, name, ...)
    end
    local orig_insert = def.InsertPopupsIntoPool
    def.InsertPopupsIntoPool = function(self, name, ...)
        if mobile_only_popups[name] then return end
        return orig_insert(self, name, ...)
    end
end

-- the mission popups (e.g. "connect to Facebook" at 50% of a quest) take the same route
overrides.MissionManager = function(def)
    local orig = def.ARMPopups
    def.ARMPopups = function(self, name, ...)
        if mobile_only_popups[name] then return end
        return orig(self, name, ...)
    end
end

-- The Weekly Hunt asks the game server for very little: the day the current week of the event started (the
-- WeeklyHuntStartTimeStamp, which the release build only takes from the server; the local default is copied in debug
-- builds only) and optional tweaks of values that all have local defaults (rewards, costs, ranges, the playlist of
-- section codes the run is built from). Without the timestamp the button shows "no internet", and when a new week
-- has begun it waits for a server refresh that never comes. Here the week starts on Monday, and a new week just
-- resets the hunt's counters and artefacts, like the server refresh would have.
-- What the game server would hand to the Weekly Hunt (rewards, costs, artefact ranges, the playlist of sections the run is built
-- from, speeds ...) is read from BaseStoreTable.WeeklyHunt*, which has local defaults.  Here the values of a hunt are set when the hunt
-- is opened:
--   * the week (Monday to Sunday, from the system date) varies the hunt: the sections of the playlist come in another order
--     (the first one stays, so a hunt always starts the same way), and the artefact targets of a new week are drawn with the week as seed;
--   * a file weekly_hunt.lua next to the game can replace any of the values (the same names as in BaseStoreTable, "WeeklyHunt..."),
--     and `Week = <number>` pins the week (for trying other weeks), `Vary = false` keeps the default playlist order.
-- See docs/WEEKLY_HUNT.md.
local weekly_defaults
local function weekly_hunt_params(base)
    if not weekly_defaults then
        weekly_defaults = {}
        for k, v in pairs(base) do
            if type(k) == "string" and k:sub(1, 10) == "WeeklyHunt" and k ~= "WeeklyHuntStartTimeStamp" then
                local copy = v
                if type(v) == "table" then copy = {}; for i, x in pairs(v) do copy[i] = x end end
                weekly_defaults[k] = copy
            end
        end
    end
    local dev = {}
    local chunk = loadfile("weekly_hunt.lua")
    if chunk then
        local ok, t = pcall(chunk)
        if ok and type(t) == "table" then dev = t else print("[WEEKLY] weekly_hunt.lua is not usable: " .. tostring(t)) end
    end
    local week = tonumber(dev.Week) or math.floor((os.time() / 86400 + 3) / 7)   -- the number of the week (they start on Mondays)
    -- the values of the week, from the defaults
    for k, v in pairs(weekly_defaults) do
        if type(v) == "table" then local copy = {}; for i, x in pairs(v) do copy[i] = x end; base[k] = copy else base[k] = v end
    end
    if dev.Vary ~= false and type(base.WeeklyHuntPlaylist) == "table" and #base.WeeklyHuntPlaylist > 2 then
        local state = (week * 2654435 + 12345) % 2147483646 + 1                      -- Park-Miller generator, seeded by the week
        local function rnd(n) state = state * 16807 % 2147483647; return state % n + 1 end
        local list = base.WeeklyHuntPlaylist
        for i = #list, 3, -1 do local j = rnd(i - 1) + 1; list[i], list[j] = list[j], list[i] end   -- (entry 1 stays)
    end
    local replaced = {}
    for k, v in pairs(dev) do
        if type(k) == "string" and k:sub(1, 10) == "WeeklyHunt" then base[k] = v; replaced[#replaced + 1] = k end
    end
    table.sort(replaced)
    print("[WEEKLY] week " .. week .. (dev.Vary == false and ", default playlist order" or ", playlist order of the week") .. (#replaced > 0 and (", from weekly_hunt.lua: " .. table.concat(replaced, ", ")) or ""))
    return week
end

-- The artefact targets of the day ("x/y" per artefact) are drawn once and saved: when that happened before the ranges were set (the manager
-- builds its values while the game starts) every target was 0 and stayed so for the rest of the day ("0/0" with check marks).  Showing the hunt
-- draws them again if one of them is missing.
overrides.WeeklyHuntManager = function(def)
    local orig = def.ShowWeeklyHuntMode
    if not orig then return end
    def.ShowWeeklyHuntMode = function(self, ...)
        local ok_targets = false
        pcall(function()
            local pan = self.ArteFactPAN
            ok_targets = type(pan) == "table"
            for i = 1, 4 do
                if not (tonumber(pan[i]) and pan[i] > 0) then ok_targets = false end
            end
            if not ok_targets then
                local base = self.Process.StoreParameters.BaseStoreTable
                local range = self.Range
                if type(range) ~= "table" then range = {}; self.Range = range end
                for i = 1, 4 do
                    if type(range[i]) ~= "table" then range[i] = {} end
                    range[i][1] = tonumber(range[i][1]) or (base.WeeklyHuntRangeLow and base.WeeklyHuntRangeLow[i]) or 5
                    range[i][2] = tonumber(range[i][2]) or (base.WeeklyHuntRangeHigh and base.WeeklyHuntRangeHigh[i]) or range[i][1]
                    if range[i][2] < range[i][1] then range[i][2] = range[i][1] end
                end
                self:GenerateArtefacts()
                self.IsWeeklyHunCompleted = false   -- (with every target 0 the hunt had counted as completed)
                print("[WEEKLY] the artefact targets were empty: drawn again")
            end
        end)
        return orig(self, ...)
    end
end

-- The two lines "Find all the artefacts to win royal rewards!" of the Weekly Hunt popup sit a little low: the second one runs into the bar below it
local function lift_hunt_subtitle(self)
    local menu = self.FortuneHuntMenu or self.FortuneHuntPause
    local content = menu and menu.Content
    local e = content and content:GetEntity("CurrentScoreText")
    if e and not rawget(e, "__lifted") then
        local p = e.Position2D
        if p then e.Position2D = Vector2(p.x, p.y + 0.02); rawset(e, "__lifted", true) end
    end
end
overrides.FortuneHuntMainPage = function(def)
    after(def, "LoadFlashGUI", function(self) pcall(lift_hunt_subtitle, self) end)
end
overrides.FortuneHuntPausePage = function(def)
    after(def, "LoadFlashGUI", function(self) pcall(lift_hunt_subtitle, self) end)
end

overrides.UI_MainMenu_WeeklyHuntButton = function(def)
    local orig = def.EnableWeeklyHuntMode
    def.EnableWeeklyHuntMode = function(self)
        local base = self.Process.StoreParameters.BaseStoreTable
        local week = weekly_hunt_params(base)
        math.randomseed(week * 7919)      -- the artefact targets of a new week are drawn from this
        if not base.WeeklyHuntStartTimeStamp then
            local now = os.time()
            local back = (os.date("*t", now).wday + 5) % 7          -- days since Monday
            local monday = os.date("*t", now - back * 86400)
            base.WeeklyHuntStartTimeStamp = { Day = monday.day, Month = monday.month }
        end
        local mgr = self.Process.WeeklyHuntManager
        local unlocked = self.Process.GameStatistics.CurrentLevel >= self.Process.PlayerjourneyManager.PlayerJourneyTable.WeeklyHuntModeUnlocked[1]
        if unlocked and mgr:LoadWeeklyHuntStart() then
            mgr:ShowWeeklyHuntMode()
            math.randomseed(os.time() + math.floor(os.clock() * 1000))
            self.Process.SaveGame:SaveTable("WeeklyHunt", "WeeklyHuntStart", { NextWeeklyHuntStart = false })
            local main = MainMenuProcess:GetPageByName("MainPage")
            if main and not main.WeeklyHuntAccessed then
                main.WeeklyHuntAccessed = true
                self:SaveWeeklyAccessed()
            end
            return
        end
        math.randomseed(os.time() + math.floor(os.clock() * 1000))
        return orig(self)
    end
end

-- The fortune cards are picked with a camera ray cast; their class never sets a physics property, so on the device
-- they registered with the physics manager when created, here they have to be registered explicitly.
overrides.MysteryCard = function(def)
    after(def, "OnCreate", function(self)
        local register = rawget(_G, "__PhysRegister")
        if register then register(self) end
    end)
end

