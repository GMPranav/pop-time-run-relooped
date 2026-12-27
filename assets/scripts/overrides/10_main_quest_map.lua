-- Class overrides (the files of this folder are joined and run as one chunk, "engine/overrides"; the index is 00_index.lua):
-- The main page and its side tab, the connection status, the localization, building the kept pages ahead, the quest map (its nodes, the
-- sweet spot rings: QuestSweetSpotRings), the quest retry.
-- The main page and its side tab are rebuilt from their Flash layouts every time the player comes back to the main menu
-- (~100-200 ms each, in one frame).  Their content is kept (hidden) instead of destroyed, like the Upgrades page's; the
-- parts that the build did once per visit (the intro animation whose end plays the button effects) are replayed.
local main_connect_button = { "BlueButtonSmall_01", "FacebookIcon", "ConnectText", "AmountText", "GemIcon" }
overrides.MainPage = function(def)
    after(def, "ShowAction", function(self) guarded("connect reward", collect_facebook_reward, self.Process) end)
    local function hide_connect(self)
        if remove_facebook() then guarded("connect button", hide_entities, self.MainMenu.Content, main_connect_button) end
    end
    for _, name in ipairs({ "ShowAction", "ShowFacebookIcon", "ButtonActivation" }) do
        if def[name] then after(def, name, hide_connect) end
    end
    local orig_hide, orig_show = def.HideAction, def.ShowAction
    def.HideAction = function(self, ...)
        local menu = self.MainMenu
        local json = menu and menu.Content and menu.Content.JSonContent
        if not json then return orig_hide(self, ...) end
        json:SetActive(false)
        local side = MainMenuProcess:GetPageByName("SideScreen")
        if side then side:Hide(); side:Deactivate() end
        local vfx = self.Process.VfxManager
        vfx:DestroyQuestSwirlEffect()
        vfx:DestroyCharectersButtonGleamFx()
        vfx:DestroyButtonGleamFx()
        vfx:DestroyUnlockEndlessFx()
        vfx:DestroyUnlockWeeklyFx()
        self._packName = false
        self._MainHiddenCached = true
    end
    def.ShowAction = function(self, ...)
        local reuse = self._MainHiddenCached and self.MainMenu
        self._MainHiddenCached = false
        local r1, r2 = orig_show(self, ...)
        if reuse then
            pcall(function()
                self.MainMenu.Content:GetEntity("QuestButton"):SetQuestSpecificTexture()
                self._menuPanel:PlayAnimation("MainPanelAnim")   -- its end creates the quest swirl / button gleams
            end)
        end
        return r1, r2
    end
end
overrides.SideScreen = function(def)
    -- A touch outside the open tab's panel closes the tab (a touch listener asks CheckIfTouchActive).  On a wide window the tab is drawn at the left
    -- edge, beyond where the panel is in the game's own coordinates: the touch is mapped to the panel's place first (like the touches of its buttons,
    -- PakGUILayer_Touch), or every touch on the tab would count as outside and close it before the button is released.
    local orig_active = def.CheckIfTouchActive
    if orig_active then
        def.CheckIfTouchActive = function(self, touch, element, ...)
            local p = touch and touch.Position2D
            if p and __Host_HudTouchPos then
                local x, y = __Host_HudTouchPos("CommonMiddleLayer:side", p.x, p.y)
                touch = { Position2D = { x = x, y = y } }
            end
            return orig_active(self, touch, element, ...)
        end
    end
    after(def, "LoadFlashGUI", function(self)
        if remove_facebook() then guarded("side menu", strip_side_menu, self.SideScreenMenu.Content) end
    end)
    local orig_hide, orig_show = def.Hide, def.Show
    def.Hide = function(self, ...)
        local menu = self.SideScreenMenu
        local json = menu and menu.Content and menu.Content.JSonContent
        -- (an open tab is not kept: it would come back open, with the button out of step and no dimming; it is rebuilt closed)
        if not json or self.IsSideScreenOn then return orig_hide(self, ...) end
        pcall(function() MainMenuProcess.PopUpsHandler:RemovePopups() end)
        json:SetActive(false)
        self._SideHiddenCached = true
    end
    def.Show = function(self, ...)
        local reuse = self._SideHiddenCached and self.SideScreenMenu
        self._SideHiddenCached = false
        local r1, r2 = orig_show(self, ...)
        if reuse and self.IsSideScreenOn then
            -- a freshly built tab starts closed
            pcall(function() self._menuPanel:PlayAnimation("SideTabGoAnim") end)
            self.IsSideScreenOn = false
        end
        return r1, r2
    end
end

-- The interrupt handler reports the (never changing) connection status to the menu every frame; the pages answer by
-- rebuilding their lists (the Upgrades list is reset and refilled ~35 times a frame, and its scroll position forgotten).
-- The status is passed on once for each page that is shown.
overrides.MainMenuProcess = function(def)
    -- The "welcome back" popup (bonus energy for a player who was away for a week) is not shown. CheckRetentionDays opens it
    -- instead of starting the usual chain of popups (the daily bonus ...), so the chain is started here.
    def.ShowRetenstionPopup = function(self)
        if self.CheckPopupPush then self:CheckPopupPush() end
    end
    local orig = def.OnCheckInternetStatus
    if not orig then return end
    def.OnCheckInternetStatus = function(self, ...)
        local menu = rawget(_G, "MainProcess") and MainProcess:GetEntity("TagMenuManager")
        local page = menu and menu.CurrentPage
        if page and rawget(self, "_OciPage") == page then return end
        rawset(self, "_OciPage", page)
        return orig(self, ...)
    end
end

-- Every text element that is created or changed asks for the characters of all localized lines (a list searched
-- linearly for each new character: ~10 ms), to hand it to the font loader; the font loader of this port bakes a
-- fixed character set and ignores the list.
overrides.LocalizationManager = function(def)
    def.GetAllCharacterRange = function() return {} end
end

-- Builds the content of the pages that keep it when they are left (the Upgrades page, the character shop), one after
-- the other while the main menu is idle, so that opening them for the first time is as cheap as the following
-- ones (called every frame by the host).
local prewarm_steps = {
    { page = "ShopPage", menu = "ShopMenu", flag = "_ShopHiddenCached" },
    { page = "CharactersShopUpPage", menu = "CharactersShopUpMenu" },
    { page = "MenuAchievementPage", menu = "MenuAchievementPage", flag = "_AchHiddenCached" },
    { page = "EndlessPlayPopup", menu = "EndlessMenu" },   -- (the popup of the Endless Run button: 480 ms of the tap on a phone)
    { page = "MenuOptionsPage", menu = "MenuOptionsPage", loaded = function(t) local m = rawget(t, "MenuOptionsPage"); return m and m.load end },   -- (the settings keep their content, and say so in `load`)
}
local idle_frames, prewarm_next = 0, 1
rawset(_G, "__IdlePrewarm", function()
    if prewarm_next > #prewarm_steps then return end
    local mm = rawget(_G, "MainMenuProcess")
    local menu = MainProcess and MainProcess:GetEntity("TagMenuManager")
    local page = menu and menu.CurrentPage
    if not (mm and page and page.PageName == "MainPage" and not menu._SwitchPageCalled) then
        idle_frames = 0
        return
    end
    -- (not while the side menu or a popup is open: building a page puts the dimming behind them out, as the step's StopBlur does for the page's own)
    local side = mm:GetPageByName("SideScreen")
    local ok, popup = pcall(function() return mm.PopUpsHandler and mm.PopUpsHandler:GetPopupDisplayed() end)
    if (side and side.IsSideScreenOn) or (ok and popup) then
        idle_frames = 0
        return
    end
    idle_frames = idle_frames + 1
    if idle_frames < 180 then return end
    idle_frames = 0
    local step = prewarm_steps[prewarm_next]
    prewarm_next = prewarm_next + 1
    local target = mm:GetPageByName(step.page)
    local built = target and (step.loaded and step.loaded(target) or (not step.loaded and target[step.menu]))
    if target and not built and target.LoadFlashGUI then
        local ok, err = pcall(function()
            target:LoadFlashGUI()
            target[step.menu].Content.JSonContent:SetActive(false)
            if step.flag then target[step.flag] = true end
            MainMenuProcess.BlurHandler:StopBlur()
        end)
        if not ok then print("[PREWARM] " .. step.page .. " failed: " .. tostring(err)) end
    end
end)

-- The quest map page answers the connection status by redoing all the pictures of its nodes (the photos of the player and of friends: ChangeImages ->
-- SetImagesPosition / ChangeProfileImage / ChangeFriendImage on every node), and the status is reported to it every frame: a fifth of the Lua time of the
-- quest map on a phone (the page sat at 30 fps).  The status never changes in this port, so it is answered at most twice a second.
overrides.SpiralMissionPage = function(def)
    local orig = def.OnCheckInternetStatus
    if not orig then return end
    def.OnCheckInternetStatus = function(self, ...)
        local now = os.clock()
        local last = rawget(self, "_ociAt")
        if last and now - last < 0.5 then return end
        rawset(self, "_ociAt", now)
        return orig(self, ...)
    end
end
-- The player's marker on the quest map: the photo (PlayerImage) is scaled by the node's scaling timer when the
-- player moves to another node, and the frame holding it (UserProfileIcon, with the arrow) has to shrink and
-- grow with it; on the device they do, here the holder kept its full size and only vanished at the end.
local marker_nodes = setmetatable({}, { __mode = "k" })
overrides.QuestMapNode = function(def)
    for _, name in ipairs({ "SetImagesPosition", "StartScalingDown", "StartScalingUp" }) do
        if def[name] then
            after(def, name, function(self) marker_nodes[self] = marker_nodes[self] or false end)
        end
    end
end
rawset(_G, "__QuestMarkerSync", function()
    for node, base in pairs(marker_nodes) do
        local holder, photo = rawget(node, "UserProfileIcon"), rawget(node, "PlayerImage")
        if holder and photo and not rawget(node, "IsDestroyed") then
            if not base then
                -- remember the resting sizes the first time both are seen at rest
                local ps = photo.Scale
                if ps and ps.x > 0 then base = { holder = holder.Scale, photo = ps.x }; marker_nodes[node] = base end
            end
            if base then
                local k = photo.Scale.x / base.photo
                if k > 1 then k = 1 elseif k < 0 then
                    k = 0
                    photo.Scale = photo.Scale * 0   -- the timer runs past zero: the photo must not come back mirrored
                end
                holder.Scale = base.holder * k
            end
        end
    end
end)

-- Mod QuestSweetSpotRings (docs/MODS.md): the spots of a vortex-thrown barrier where a jump or a slide turns into the parkour move (the stylish animation with
-- its slow-motion camera) are marked on the ground by a ring in the endless run, and not at all in a quest (the game's own code skips the ring when the game mode is
-- the quest mode).  In a quest every listed lane is a spot (an endless run has one, picked by chance), and a lane is the only one for some barriers (the floating
-- islands' ones, the skeleton slide, the desert jump), where the player cannot know it.  With the mod each spot of a quest has its ring too; the ring of the lane
-- where the move is done turns green and the others go out.  (The red ring of a wrong swipe stays out: in a quest a swipe in a lane that works is not a mistake.)
overrides.ParkourSweetSpot = function(def)
    local function quest_rings()
        if not rawget(_G, "__ModQuestSweetSpotRings") then return false end
        local gs, gc = rawget(_G, "GameSettings"), rawget(_G, "GameConstants")
        return gs ~= nil and gc ~= nil and gc.GameModes ~= nil and gs.GameMode == gc.GameModes.QuestMode
    end
    local function ring(self, preset)
        return self:CreateEntity("PoPSpartikles", { FxPreset = preset, Position = self.SweetSpotPos, Scale = Vector3(1, 1, 1), WarmupPeriod = 2.0 })
    end
    local function kill(v)
        if v and not rawget(v, "IsDestroyed") then pcall(v.Destroy, v) end
    end
    local create = def.OnCreateAfterSubEntities
    if create then
        def.OnCreateAfterSubEntities = function(self, ...)
            local r1, r2 = create(self, ...)
            if quest_rings() and not self.SweetSpotVFX then
                local ok, v = pcall(ring, self, "FxSweetSpot")
                if ok then self.SweetSpotVFX = v end
            end
            return r1, r2
        end
    end
    local stay = def.OnCollisionStay
    if stay then
        def.OnCollisionStay = function(self, other, ...)
            if not quest_rings() then return stay(self, other, ...) end
            local current = self.SweetSpotVFX
            local was = other and other.CheckPrinceParkour
            self.SweetSpotVFX = false   -- (the original's red-ring branch only acts on a ring that is there)
            local r1, r2 = stay(self, other, ...)
            if other and other.CheckPrinceParkour and not was then
                kill(current)
                local ok, v = pcall(ring, self, "FxSweetSpotGreen")
                self.SweetSpotVFX = ok and v or false
                local parent = self.Parent
                local list = parent and rawget(parent, "PrkourEntitiesList")
                if type(list) == "table" then
                    for _, s in ipairs(list) do
                        if s ~= self and not rawget(s, "IsDestroyed") then
                            kill(s.SweetSpotVFX)
                            s.SweetSpotVFX = false
                        end
                    end
                end
            elseif not self.SweetSpotVFX then
                self.SweetSpotVFX = current
            end
            return r1, r2
        end
    end
end

-- Retry does nothing for quests whose data has no IncreaseSpeedFactor: the quest class falls back to `false`, and
-- ChangeSpeedIncreaseFactor then adds the retry step to that boolean and aborts.  A quest without a factor starts at 0.
overrides.QuestManager = function(def)
    -- The quest table ends with a placeholder (quest 100: no world, no play list: the map says "coming soon" after quest 99).  Finishing 99 counted on to
    -- 100, which the map showed as a quest and which could be started, and a 101 after that: every update then failed in IsCurrentQuest (no touch, no pause,
    -- no rewind) and the saved number stopped the next start on the splash screen (SetSavedQuestID).  The number stays at the last quest that has a world
    -- (the map's marker has nowhere to advance to), in the save as well: a save that holds a larger one is read back as that quest.
    local function clamp(self)
        local queue = self.QuestQueue
        local last = queue and #queue or 0
        while last > 0 and not (queue[last] and queue[last]._StartDim) do last = last - 1 end
        local id = tonumber(self.CurrentQuestID)
        if last > 0 and id and id > last then
            print(string.format("[QUEST] quest %d has no world: stays at %d", id, last))
            self.CurrentQuestID = last
        end
    end
    for _, name in ipairs({ "SaveQuestID", "SetSavedQuestID" }) do
        local f = def[name]
        if f then
            def[name] = function(self, ...)
                clamp(self)
                return f(self, ...)
            end
        end
    end
    local orig = def.ChangeSpeedIncreaseFactor
    if not orig then return end
    def.ChangeSpeedIncreaseFactor = function(self, ...)
        local menu = rawget(_G, "MainMenuProcess")
        local stats = menu and menu.QuestStatistics
        if stats and type(stats.IncreaseSpeedFactor) ~= "number" then stats.IncreaseSpeedFactor = 0 end
        return orig(self, ...)
    end
end

