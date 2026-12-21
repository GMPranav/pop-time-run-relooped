-- Class overrides (the files of this folder are joined and run as one chunk, "engine/overrides"; the index is 00_index.lua):
-- The Endless popups, the Facebook loader, the endless run's clean-up ticks, the multiplier fit, and the Extra, Options and Achievements pages.
-- The Endless Run popup keeps only the score, the multiplier and PLAY: the leaderboard (the Worldwide / Friends tabs, the box with its header and the
-- "connecting" loader) and the SHARE / INVITE buttons need online services this port does not have.  The page switches parts on again when the
-- (never arriving) leaderboard answers, so this runs every few frames while the popup is shown.
local function hide_tree(e, depth)
    depth = depth or 0
    if depth > 8 then return end
    e.Visible = false
    for _, c in ipairs(e.ChildrenTransform or {}) do hide_tree(c, depth + 1) end
end
-- (the "connecting" loader of the leaderboards: the dots, the dim box and the text it makes for itself)
overrides.FacebookLoading = function(def)
    for name, fn in pairs(def) do
        if type(fn) == "function" then
            def[name] = function(self, ...)
                local r1, r2, r3 = fn(self, ...)
                pcall(hide_tree, self)
                return r1, r2, r3
            end
        end
    end
end
local endless_hide = { "BlueButton_001", "BlueButton_002", "BlueTab_002", "BlueTab_003", "InsetPanel", "BrownBase", "TempText", "ScrollGroupLeaderboard",
                       "LeaderBoardLoginPage", "GeneralMask_015", "BlueTabFeedback" }
endless_hide = { "BlueButton_001", "BlueButton_002", "BlueTab_002", "BlueTab_003", "ScrollGroupLeaderboard",
                 "LeaderBoardLoginPage", "GeneralMask_015", "BlueTabFeedback" }   -- (TempText is the popup's title)
local endless_tick_n = 0
-- The in-run HUD (score, orbs, rewind dial, pause button) is kept hidden while the head start offer ("BOOSTERS") is up, some seconds after a run starts: the
-- pause button is shown at once instead (the rest of the HUD still waits for the offer).
-- Watchdog for a run that crawls (the "lag until rewind" after hitting an obstacle): when the Prince is much slower than he should be for a few seconds
-- while he is running, one line says why (state, speeds, time multipliers, what he is touching, the memory and how many entities there are), and one
-- more when it is over.
local crawl_n, crawl_t, crawl_on = 0, 0, false
local function crawl_watchdog()
    crawl_n = crawl_n + 1
    if crawl_n % 30 ~= 0 then return end
    local game = MainMenuProcess and MainMenuProcess.Game
    local av = game and game.Avatar
    local menu = MainProcess and MainProcess:GetEntity("TagMenuManager")
    local page = menu and menu.CurrentPage
    if not (av and not av.IsDestroyed and page and page.PageName == "GamePage") or rawget(game, "_Pause") then crawl_t = 0; return end
    local cs, es = av.CurrentSpeed or 0, av.ExpectedSpeed or 0
    local state = rawget(av, "_CurrentState")
    local sname = state and rawget(state, "StateName") or "?"
    local slow = es > 4 and cs < es * 0.5 and sname ~= "Death" and sname ~= "Idle" and sname ~= "WeaponDraw"
    if slow then crawl_t = crawl_t + 1 else
        if crawl_on then print("[CRAWL] over: speed " .. string.format("%.2f", cs) .. " (expected " .. string.format("%.2f", es) .. ")") end
        crawl_t, crawl_on = 0, false
        return
    end
    if crawl_t >= 4 and not crawl_on then   -- about two seconds
        crawl_on = true
        local tm = game.TimeManager or (rawget(game, "Process") and game.Process.TimeManager)
        local touching = {}
        for b in pairs(rawget(av, "_ph_touching") or {}) do touching[#touching + 1] = tostring(b.ClassName) end
        print(string.format("[CRAWL] speed %.2f of %.2f state=%s y=%.2f ghost=%s safe=%s time x%s/x%s rewinding=%s touching=[%s] lua=%.1fMB", cs, es, tostring(sname),
            av.Position.y, tostring(av.Ghost), tostring(rawget(av, "_SafeMode")), tostring(tm and tm.GlobalTimeMultiplier), tostring(tm and tm.LocalTimeMultiplier),
            tostring(tm and tm._Rewinding), table.concat(touching, ","), collectgarbage("count") / 1024))
    end
end
local pause_early_n = 0
local pause_btn, pause_done = nil, false
local function pause_early_tick()
    pause_early_n = pause_early_n + 1
    if pause_early_n % 5 ~= 0 then return end
    local menu = MainProcess and MainProcess:GetEntity("TagMenuManager")
    local page = menu and menu.CurrentPage
    if not (page and page.PageName == "GamePage") then pause_btn, pause_done = nil, false; return end
    if pause_done then return end
    local game = MainMenuProcess and MainMenuProcess.Game
    local av = game and game.Avatar
    if not av or av.IsDestroyed or rawget(game, "_Pause") then return end
    if not pause_btn or pause_btn.IsDestroyed then
        pause_btn = nil
        local hud_shown = false
        for _, e in ipairs(rawget(_G, "__ActiveMeshes") or {}) do
            local id = rawget(e, "Id")
            if id == "QuestHUD" and e.Visible then hud_shown = true end
            if id == "PauseIcon" and e.ParentTransform and e.ParentTransform.SetInstanceEnable then pause_btn = e.ParentTransform end
        end
        if hud_shown then pause_done = true; return end   -- (the HUD is up: the game handles the button from here)
        if not pause_btn then return end
    end
    -- (the game switches the button on with its Enable call, which also tells it not to take the tap for a "resume")
    pause_btn:SetVisibility(true)
    pause_btn:SetInstanceEnable(true)
end
local endless_ready = false
local function endless_clean_tick()
    local menu = MainProcess and MainProcess:GetEntity("TagMenuManager")
    local page = menu and menu.CurrentPage
    local pn = page and page.PageName
    if not (pn == "EndlessPlayPopup" or pn == "EndlessPausePopup" or pn == "EndlessGameOverPopup") then endless_ready = false; return end   -- (the run's pause popup and the one at the end of a run are the same layout: HOME / RETRY in place of PLAY)
    for _, m in pairs(page) do
        local content = type(m) == "table" and rawget(m, "Content")
        if content then
            for _, name in ipairs(endless_hide) do
                local e = content:GetEntity(name)
                if e then pcall(hide_tree, e); pcall(function() e.IsEnabled = false end) end
            end
            -- the leaderboard's box and header become the picture of the "locked" popup (the three characters, FacebookConncectBg and FbConnectPrince at their
            -- sizes there).  The parts slide in with the popup: the picture is put in place when the box has come to rest (its place in the layout), not before
            local bg, prince = content:GetEntity("InsetPanel"), content:GetEntity("BrownBase")
            if bg and not endless_ready then
                local p = bg.Position2D
                if math.abs(p.x) < 0.004 and math.abs(p.y + 0.288) < 0.004 then endless_ready = true end
            end
            if endless_ready then
                if bg then
                    bg.Texture = "FacebookConncectBg"; bg.Scale2D = Vector2(1.90938, 0.559859); bg.Position2D = Vector2(0, -0.2); bg.Visible = true
                end
                if prince then
                    for _, c in ipairs(prince.ChildrenTransform or {}) do pcall(hide_tree, c) end
                    prince.Texture = "FbConnectPrince"; prince.Scale2D = Vector2(1.16875, 0.454225); prince.Position2D = Vector2(-0.19, -0.253); prince.Visible = true
                end
            else
                if bg then pcall(hide_tree, bg) end
                if prince then pcall(hide_tree, prince) end
            end
            for _, name in ipairs({ "BlueButton_001", "BlueButton_002", "BlueTab_002", "BlueTab_003" }) do   -- (a hidden button still takes taps; the slide-in sets the place again)
                local e = content:GetEntity(name)
                if e then
                    pcall(function() local p = e.Position2D; if p.x < 500 then e.Position2D = Vector2(p.x + 1000, p.y) end end)
                end
            end
        end
    end
    for _, e in ipairs(rawget(_G, "__ActiveMeshes") or {}) do   -- the loader's dots
        local id = rawget(e, "Id")
        if id == "LoadingArrow" or id == "FacebookIconLoading" then e.Visible = false end
    end
end
-- The fortune cards bought on the Upgrades page (BuyMystryScarf) are opened over the page without a page switch, and when they close the home screen comes back
-- broken (a shrunken second copy of the scene with radial streaks).  Going to the home screen through a normal page switch is what fixes it (as going to the
-- quest select and back does), so when the cards close the game goes home that way.
local cards_state, cards_wait, cards_total = nil, 0, 0
local function cards_return_tick()
    if not cards_state then return end
    if cards_state == "closed" or cards_state == "quest" or cards_state == "home" then cards_total = cards_total + 1 end   -- (the cards themselves may stay open for as long as the player likes)
    if cards_total > 900 then   -- (never stay black or wait for ever, whatever went wrong)
        cards_state, cards_total = nil, 0
        local c = rawget(_G, "__Host_SetBlackCover"); if c then c(false) end
        return
    end
    local cover = rawget(_G, "__Host_SetBlackCover")
    local mm = rawget(_G, "MainMenuProcess")
    local pg = mm and mm:GetPageByName("MysteryPage")
    local active = pg and rawget(pg, "IsActive") and true or false
    if cards_state == "opened" then
        if active then cards_state = "shown" end
    elseif cards_state == "shown" then
        if not active then cards_state = "closed"; cards_wait = 0; if cover then cover(true) end end   -- (from here the screen is black until the home screen is back)
    elseif cards_state == "closed" then
        cards_wait = cards_wait + 1
        if cards_wait >= 12 then   -- (the page that handles DONE is finished with its own switch by then)
            cards_state = "quest"; cards_wait = 0
            print("[CARDS] through the quest select")
            pcall(mm.SwitchPage, mm, { PageName = "SpiralMissionPage" })
        end
    elseif cards_state == "quest" then
        cards_wait = cards_wait + 1
        if cards_wait >= 4 then
            cards_state = "home"; cards_wait = 0
            pcall(mm.SwitchPage, mm, { PageName = "MainPage" })
        end
    elseif cards_state == "home" then
        cards_wait = cards_wait + 1
        if cards_wait >= 30 then cards_state, cards_total = nil, 0; if cover then cover(false) end end   -- (the page switch and its fade are done)
    end
end
-- The score multiplier of the run (x23, x128) is drawn at one size: with three digits it runs into the gem counter beside it.  A multiplier of three digits is
-- drawn smaller.  (The text is found once per page: the run's HUD page holds it as MultiplierText.)
local mult_fit = { page = nil, text = nil, base = nil, small = nil, tick = 0 }
local function multiplier_fit_tick()
    mult_fit.tick = mult_fit.tick + 1
    if mult_fit.tick % 6 ~= 0 then return end
    local page = MainMenuProcess and MainMenuProcess:GetPageByName("GamePage")
    if not page then mult_fit.page, mult_fit.text = nil, nil; return end
    if page ~= mult_fit.page then
        mult_fit.page, mult_fit.text, mult_fit.base, mult_fit.small = page, nil, nil, nil
        for _, sub in ipairs(rawget(page, "_SubEntityList") or {}) do
            local t = type(sub) == "table" and rawget(sub, "MultiplierText")
            if type(t) == "table" and t.FontSize ~= nil then mult_fit.text = t; mult_fit.base = t.FontSize; break end
        end
    end
    local t = mult_fit.text
    if not t or rawget(t, "IsDestroyed") or not mult_fit.base then return end
    local txt = t.Text
    if type(txt) ~= "string" then return end
    local small = #txt >= 4    -- ("x" and three digits)
    if small ~= mult_fit.small then
        mult_fit.small = small
        t.FontSize = small and math.floor(mult_fit.base * 0.75) or mult_fit.base
        t.Text = txt
    end
end
-- The settings list does not scroll: its three rows all fit, and the engine's list stays wherever a drag leaves it (a click that slips a little left the
-- Language row cut off at the top).  The engine's own switch blocks it; it is set after every update, because a press on a list that has just been
-- reset (ResetPositions) takes the block off again.  The rows' buttons take their taps themselves.
local function settings_lock_tick()
    local menu = MainProcess and MainProcess:GetEntity("TagMenuManager")
    local page = menu and menu.CurrentPage
    local list = page and page.PageName == "MenuOptionsPage" and rawget(page, "ScrollList")
    if list and remove_facebook() then list.BlockScroll, list.ResetPositions = true, false end
end
function __SideRowsTick()
    pcall(settings_lock_tick)
    pcall(edge_pinned_tick)   -- (also keeps __last_page_name)
    pcall(multiplier_fit_tick)
    if __StreakLabelTick then pcall(__StreakLabelTick) end
    pcall(crawl_watchdog)
    pcall(pause_early_tick)
    -- The run itself (its HUD, no menu page over it): none of the menu fix-ups below has anything to do there.  They scanned every mesh every sixth frame
    -- (the top bar's plus buttons), looked pages up and walked lists, about 0.4 ms of every frame on a phone.
    if rawget(_G, "__last_page_name") == "GamePage" then return end
    pcall(endless_clean_tick)
    pcall(note_pending_rests)
    pcall(place_rows_again)
    pcall(settings_clip_tick)
    pcall(cards_return_tick)
    if not remove_facebook() then return end
    if __DailyBonusTick then pcall(__DailyBonusTick) end
    if __SettingsToggleTick then pcall(__SettingsToggleTick) end
    pcall(keep_energy_full)
    pcall(plus_buttons_tick)
    local side = MainMenuProcess and MainMenuProcess:GetPageByName("SideScreen")
    local menu = side and rawget(side, "SideScreenMenu")
    local content = menu and menu.Content
    if not content then return end
    pcall(port_rows_tick, content)
end
local function strip_side_menu(content)
    local function move(row, dy)
        local names = { row.button }
        for _, n in ipairs(row.parts) do names[#names + 1] = n end
        for _, n in ipairs(names) do
            local e = content:GetEntity(n)
            if e then local p = e.Position2D; e.Position2D = Vector2(p.x, p.y + dy) end
        end
    end
    local slots = {}
    for i, row in ipairs(side_menu_rows) do
        local e = content:GetEntity(row.button)
        if not e then error("no entity " .. row.button) end
        slots[i] = e.Position2D.y
    end
    for i = 3, #side_menu_rows do move(side_menu_rows[i], slots[i - 2] - slots[i]) end
    -- (the two places under the last row: the Messages row's button and the Leaderboards row's go there, see port_rows_tick)
    config_slot_y, quit_slot_y = slots[#side_menu_rows - 1], slots[#side_menu_rows]
end

local extras_rows_removed = {
    "BlueButton_002", "TwitterIcon", "i_InstanceNode_002", "ScrollBase_01", "Creditsname", "KnowUsText",
    "BlueButton_003", "FacebookIcon", "i_InstanceNode_003", "ScrollBase_02", "FacebookNameText", "LikeUsText",
    "BlueButton_005", "ContactIcon", "i_InstanceNode_006", "ScrollBase_04", "ContactUsText", "CustomerSupportText",
    "BlueButton_006", "PrivacyIcon", "i_InstanceNode_007", "ScrollBase_05", "PrivacyPolicyText", "ConditionsText",
    "BlueButton_007", "TermsIcon", "i_InstanceNode_008", "ScrollBase_06", "RestorePurchasesText", "StorePurchasesText",
    "BlueButton_004", "FAQIcon", "i_InstanceNode_004", "ScrollBase_03", "TwitterName", "FollowUsText",
}
-- (showing a page that was built before turns all of its entities back on, so the rows are hidden again on every show)
overrides.MenuExtraPage = function(def)
    local function hide_rows(self)
        if remove_facebook() then guarded("extras", hide_entities, self.ExtraMenu.Content, extras_rows_removed) end
    end
    after(def, "LoadFlashGUI", hide_rows)
    after(def, "ShowAction", hide_rows)
end
-- The settings list is data driven: its Facebook, Notification and Restore Purchases entries go, and the nodes left over at the bottom are hidden (MenuOptionsPage, below).
overrides.SettingsOptionsScrollList = function(def)
    if not remove_facebook() then return end
    def.SettingsMenuDataList = { "Language", "Sound", "Music", "Blank", "Blank", "Blank" }   -- (no Facebook, no notifications (push services), no store purchases to restore)
    after(def, "OnLocalise", function(self)
        local language = self.SettingsMenuData.Language
        local blank = {}
        for k, v in pairs(language) do blank[k] = v end
        for _, key in ipairs({ "Heading", "SubHeading", "ToggleName", "ToggleSubHeading" }) do blank[key] = "" end   -- no texts left on the empty row
        self.SettingsMenuData.Blank = blank
    end)
    after(def, "SetEntityData", function(self, node)
        if self.SettingsMenuDataList[node.indexId] == "Blank" then node:SetVisible(false) end
    end)
    -- (the page resets its list every time it is activated: the rows are made again, the empty ones have to be hidden again, too)
    after(def, "ResetScrollListValues", function(self)
        guarded("settings", function()
            for node in self:SubEntities() do
                if self.SettingsMenuDataList[node.indexId] == "Blank" then node:SetVisible(false) end
            end
        end)
    end)
end
__pending_rests = {}
function __remember_list(def, field)
    local orig_show = def.ShowAction
    if not orig_show then return end
    def.ShowAction = function(self, ...)
        local list = rawget(self, field)
        local rest = list and rawget(list, "__rest")
        if rest then   -- (the page was shown before: put the list back)
            guarded("settings rows", function()
                print(string.format("[SCROLLMEM] before restore %s: list y=%.3f swap=%s rows: %s", field, list.LocalPosition2D.y, tostring(list._swapNumber), __rows_str(list)))
                if rest.pos then list.LocalPosition2D = rest.pos end
                for _, r in ipairs(rest.rows) do
                    r.node.indexId = r.id
                    if r.pos then r.node.Position2D = r.pos end
                end
                list._isMoving, list._touchMoved, list.stop = false, false, false
                list._moveSpeed, list._resetStep, list._swapNumber = Vector2(0, 0), 0, 0
                list._firstFrame, list.ResetPositions = true, true   -- (rows hidden/shown and clipped as when the list was made, the touch bounds measured again)
                list:ResetScrollListValues()
                __rest_again = { list = list, rest = rest, wait = 2 }   -- (placed once more when the container's position has been worked out)
                print(string.format("[SCROLLMEM] restored %s: list y=%.3f rows: %s", field, list.LocalPosition2D.y, __rows_str(list)))
            end)
        end
        local r1, r2, r3 = orig_show(self, ...)
        if not (rawget(self, field) and rawget(rawget(self, field), "__rest")) then
            __pending_rests[#__pending_rests + 1] = { page = self, field = field }   -- (noted once the list has laid out its rows: see __SideRowsTick)
        end
        return r1, r2, r3
    end
end
overrides.MenuOptionsPage = function(def)
    local function hide_blank(self)
        if not remove_facebook() then return end
        guarded("settings", function()
            local list = self.ScrollList
            for node in list:SubEntities() do
                if list.SettingsMenuDataList[node.indexId] == "Blank" then node:SetVisible(false) end
            end
        end)
    end
    for _, name in ipairs({ "ShowAction", "ActivateAction", "OnPanelUpAnimationFinished", "OnLanguageChanged", "NetworkStatusChanged" }) do
        after(def, name, hide_blank)
    end
    -- The list scrolls by moving its own container and recycles its rows while it is dragged (a row that leaves at the top comes back at the bottom with
    -- the next entry), and keeps all of it when the page is left: shown again, the list is where the player let go of it (the first row cut off).
    -- The first time the list is seen its container and rows are noted (place and number); every later time the page is shown they are put back and
    -- the motion is stopped, before the entries are filled in again.
    __remember_list(def, "ScrollList")
end


-- (the same for the achievements and the upgrades, which keep their scroll position as well)
-- The achievements page is rebuilt from its Flash layout every time it is opened (200 to 270 ms of one frame on a phone) and destroyed when it is left.  Its
-- ShowAction already reuses content that is there, so as with the Upgrades page the content is kept (hidden) when the list has not been scrolled, and the
-- page is built ahead while the main menu is idle (the prewarm below).  The progress shown is refreshed by the page's own ActivateAction.
overrides.MenuAchievementPage = function(def)
    __remember_list(def, "ScrollList")
    local orig_hide = def.HideAction
    if not orig_hide then return end
    def.HideAction = function(self, ...)
        local imp = rawget(self, "MenuAchievementPage")
        local json = imp and imp.Content and imp.Content.JSonContent
        local list = rawget(self, "ScrollList")
        local scrolled = false
        if list then
            local ok, v = pcall(function() return math.abs(list.LocalPosition2D.y) > 0.001 or (list._swapNumber or 0) ~= 0 end)
            scrolled = not ok or v
        end
        if scrolled or not json then
            self._AchHiddenCached = false
            return orig_hide(self, ...)
        end
        json:SetActive(false)
        self._AchHiddenCached = true
        pcall(function() MainMenuProcess.BlurHandler:StopBlur() end)
    end
end

