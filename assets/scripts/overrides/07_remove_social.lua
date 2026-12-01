-- Class overrides (the files of this folder are joined and run as one chunk, "engine/overrides"; the index is 00_index.lua):
-- The soft mod RemoveFacebook: hidden entities, the side menu's rows and its Relooped Config and Quit buttons, the pages pinned to the window's edges,
-- the top bar's plus buttons, the settings lists.
-- SOFT MOD (RemoveFacebook, docs/MODS.md): the Facebook integration is taken out of the menus. The game treats the player
-- as connected (the save's "FBConnected" statistic is read as present, without writing it), the connect reward is paid
-- once, the Messages and Leaderboards rows are gone from the side menu, the Facebook row from the settings and every row but
-- "The story" from the Extras.
local function remove_facebook() return rawget(_G, "__ModRemoveFacebook") end
local function guarded(what, fn, ...)
    local ok, err = pcall(fn, ...)
    if not ok then print("[MOD] RemoveFacebook: " .. what .. " failed: " .. tostring(err)) end
end

-- A hidden button still takes taps, so a hidden entity is also moved away (once) from where the others are.
local function hide_entity(e)
    e.Visible = false
    pcall(function() e.IsEnabled = false end)
    if not rawget(e, "_FbMoved") then
        rawset(e, "_FbMoved", true)
        pcall(function() local p = e.Position2D; e.Position2D = Vector2(p.x + 1000, p.y) end)
    end
end
local function hide_entities(content, names)
    for _, name in ipairs(names) do
        local e = content:GetEntity(name)
        if e then hide_entity(e) end
    end
end

-- The side menu's rows are fixed places of the Flash layout: the rows under the removed ones move up into their places.
local side_menu_rows = {   -- top to bottom: the button the row's others follow
    { button = "BlueButtonLong_001", parts = { "DescriptionText_001", "BlueButtonLocked_001", "i_InstanceNode_001", "NotificationIcon_001", "NotificationText_001" } },
    { button = "BlueButtonLong_004", parts = { "DescriptionText_004", "BlueButtonLocked_004", "i_InstanceNode_004" } },
    { button = "BlueButtonLong_005", parts = { "DescriptionText_005", "BlueButtonLocked_005", "i_InstanceNode_005", "NotificationIcon_005", "NotificationText_005" } },
    { button = "BlueButtonLong_002", parts = { "DescriptionText_002", "i_InstanceNode_002" } },   -- Daily Bonus (a copy layer in the Flash file)
    { button = "BlueButtonLong_007", parts = { "DescriptionText_007", "BlueButtonLocked_007", "i_InstanceNode_007" } },
    { button = "BlueButtonLong_006", parts = { "DescriptionText_006", "BlueButtonLocked_006", "i_InstanceNode_006" } },
    { button = "BlueButtonLong_003", parts = { "DescriptionText_003", "BlueButtonLocked_003", "i_InstanceNode_003" } },
}
-- "Relooped Config" and "Quit": the Messages and Leaderboards rows of the side menu (their own functions are gone with the online features) are put under the
-- last row.  Relooped Config opens the launcher's settings (PC: the launcher program, Android: the app's settings screen; the game ends, the launcher starts
-- it again); Quit asks the game's own "Do you want to quit?", as Back does on the main menu.  The slide-in animation sets the parts' places on each frame,
-- so the two rows are placed (and given their text and their tap) after every frame's update.
config_slot_y, quit_slot_y = nil, nil
local function click_sound()
    pcall(function() MessageStation:SendMessage("SoundManager", "OnPlayWorldSFX", "snd_ui_blue_button_click") end)
end
local function open_launcher()
    click_sound()
    local open = rawget(_G, "__Host_OpenLauncher")
    if open then open() end
end
local function ask_quit()
    click_sound()
    -- the side menu is closed first (its tab's own button), so that none of its rows takes a tap beside the popup
    local side = MainMenuProcess and MainMenuProcess:GetPageByName("SideScreen")
    if side and side.IsSideScreenOn then side.SideScreenMenu.Content:GetEntity("MenuButton"):OnButtonReleased() end
    local main = MainMenuProcess and MainMenuProcess:GetPageByName("MainPage")
    if main then main:OnHandleBackKey() end
end
-- the row with the number `row` (of the layout's entity names) is drawn at the height y, like the last row of the game's own
local function port_row(content, row, y, text, font_size, action)
    local rb, rt = content:GetEntity("BlueButtonLong_003"), content:GetEntity("DescriptionText_003")
    local b, t = content:GetEntity("BlueButtonLong_" .. row), content:GetEntity("DescriptionText_" .. row)
    if not (y and rb and rt and b and t) then return end
    local visible = rb.Visible and true or false
    b.Position2D = Vector2(rb.Position2D.x, y)
    t.Position2D = Vector2(rt.Position2D.x, y - (rb.Position2D.y - rt.Position2D.y))
    if b.Visible ~= visible then b.Visible = visible end
    if t.Visible ~= visible then t.Visible = visible end
    pcall(function() b.IsEnabled = visible end)
    if not rawget(b, "__port_row_ready") then
        rawset(b, "__port_row_ready", true)
        rawset(b, "OnButtonReleased", function(self) action() end)
        pcall(function() t.LineWrap = false end)
        if font_size then pcall(function() t.FontSize = font_size end) end
        pcall(function() t:SetText(text) end)
    end
    for _, n in ipairs({ "BlueButtonLocked_", "NotificationIcon_", "NotificationText_" }) do
        local e = content:GetEntity(n .. row)
        if e and e.Visible then e.Visible = false end
    end
    local ri, i = content:GetEntity("i_InstanceNode_003"), content:GetEntity("i_InstanceNode_" .. row)
    if ri and i then
        i.Position2D = Vector2(ri.Position2D.x, y + (ri.Position2D.y - rb.Position2D.y))
        if i.Visible ~= ri.Visible then i.Visible = ri.Visible end
    end
end
local function port_rows_tick(content)
    port_row(content, "001", config_slot_y, "RELOOPED CONFIG", 19, open_launcher)
    port_row(content, "004", quit_slot_y, "QUIT", nil, ask_quit)
end
-- The slide-in animation of the side menu sets the visibility and the absolute position of every part again on each frame, which brings the
-- game's own state of the two rows back while it runs (called by the host, see LuaHost_Tick).
-- The credits and the fortune cards have their buttons at the bottom edge: while such a page is shown the renderer pins its layer to the
-- edges of the window like the HUD (touches are mapped back by the same rule).
local edge_pages = { CreditPage = true, FortuneCardPage = true, MysteryChestPage = true, MysteryPage = true }
local edge_was, sky_was, sides_was = false, false, false
local edge_scan, edge_cards = 0, false
local function edge_pinned_tick()
    local setter = rawget(_G, "__Host_SetEdgePinned")
    if not setter then return end
    local main = rawget(_G, "MainProcess")
    local menu = main and main:GetEntity("TagMenuManager")
    local page = menu and menu.CurrentPage
    local pname = page and page.PageName
    if pname ~= rawget(_G, "__last_page_name") then rawset(_G, "__last_page_name", pname); print("[PAGE] " .. tostring(pname)) end
    local on = page and edge_pages[page.PageName] or false
    -- (after a quest the fortune cards are shown by the quest reward page itself: its Done / Try Again buttons are at the bottom edge, too)
    if not on and page and (pname == "QuestCompleteGratificationPage" or pname == "QuestRewardPage" or pname == "QuestReward") then
        on = rawget(page, "_isFortuneCard") and true or false
        if not on then   -- (or the card scene's buttons are among the parts drawn: looked for now and then)
            edge_scan = (edge_scan or 0) + 1
            if edge_scan % 8 == 1 then
                edge_cards = false
                for _, e in ipairs(rawget(_G, "__ActiveMeshes") or {}) do
                    local id = rawget(e, "Id")
                    if type(id) == "string" and (id:find("PoPMysteryChest", 1, true) == 1 or id:find("MysteryCard", 1, true) == 1 or id == "ScrollBaseDone" or id == "FortuneCards") then edge_cards = true; break end
                end
            end
            on = edge_cards or false
            if on and edge_scan % 60 == 1 then   -- (where the card scene's buttons are and in which layer: for the log)
                local out = {}
                for _, e in ipairs(rawget(_G, "__ActiveMeshes") or {}) do
                    local id = rawget(e, "Id")
                    if type(id) == "string" and (id:find("BlueButton") == 1 or id:find("GemButton") == 1 or id:find("ScrollBase") == 1) and #out < 10 then
                        local fl = rawget(e, "_VisibilityFlags")
                        local f = {}
                        if type(fl) == "table" then for k, v in pairs(fl) do f[#f + 1] = tostring(type(k) == "number" and v or k) end end
                        local pz = e.Position and e.Position.z or 0
                        out[#out + 1] = string.format("%s[%s] z=%.2f", id, table.concat(f, "/"), pz)
                    end
                end
                print("[EDGE] buttons: " .. table.concat(out, " ; "))
            end
            if not on and edge_scan % 120 == 1 then   -- (what the card scene's parts are called: for the log, until the scan above finds them)
                local names = {}
                for _, e in ipairs(rawget(_G, "__ActiveMeshes") or {}) do
                    local id = rawget(e, "Id")
                    if type(id) == "string" and (id:find("Mystery") or id:find("Retry") or id:find("Done") or id:find("Card") or id:find("Fortune")) and #names < 12 then names[#names + 1] = id end
                end
                if #names > 0 then print("[EDGE] reward page parts: " .. table.concat(names, " ")) end
            end
        end
        if not on then
            local mm = rawget(_G, "MainMenuProcess")
            for _, n in ipairs({ "QuestRewardPage", "QuestReward" }) do
                local ok, pg = pcall(function() return mm and mm:GetPageByName(n) end)
                if ok and pg and rawget(pg, "_isFortuneCard") then on = true end
            end
        end
    end
    if not on then   -- (the fortune cards bought on the Upgrades page open over that page: the page in front is still the Upgrades, but their buttons are at the bottom edge, too)
        local mm = rawget(_G, "MainMenuProcess")
        local ok, mp = pcall(function() return mm and mm:GetPageByName("MysteryPage") end)
        if ok and mp and rawget(mp, "IsActive") then on = true end
    end
    local sky = page and (page.PageName == "QuestCompleteGratificationPage" or page.PageName == "QuestFailedGratificationPage" or page.PageName == "HighScoreGratificationPage") or false
    -- (the quest map and the credits: their Back button goes to the bottom left corner; the value is the layer the button is on)
    local sides = pname == "SpiralMissionPage" and "CommonLayer" or pname == "CreditPage" and "CommonMiddleLayer" or false
    if on ~= edge_was or sky ~= sky_was or sides ~= sides_was then if on ~= edge_was then print("[EDGE] pinned " .. tostring(on) .. " on " .. tostring(pname)) end edge_was = on; sky_was = sky; sides_was = sides; setter(on, sky, sides) end
end
-- The top bar keeps only the gems and the orbs with their counts: the "+" buttons (refill energy, buy gems, buy orbs: shops of real-money
-- packs), the energy (icon, count, timer) and the panel with the brown holders behind them are taken out.  (The bar is built from a layout
-- file: its parts are found by their names among the active meshes, now and then; the game switches some of them on again, so they are
-- switched off every frame.)
local top_bar_hidden = {
    BuyButton_001 = true, BuyButton_002 = true, BuyButton_003 = true,
    BuyButtonFeedback_001 = true, BuyButtonFeedback_002 = true, BuyButtonFeedback_003 = true,
    TopPanel = true, EnergyIcon = true, MinusOne = true, PlusOne = true, PlayEnergy = true,
    TimerText = true, SandRoseCountText = true, EnergyTimerBase = true, InfiniteEnergy = true,
}
local top_bar_found = {}
-- what stays of the bar (the gems and the orbs with their counts) is moved to the top right corner, with some room to the edges
-- (the counts grow to the right from their icon: the room left is for 6 digits in each, the orbs end at the right edge, the gems follow just before them)
local top_right = { GemIcon = 0.27, TotalGemText = 0.27, CrystalIcon = 0.11, TotalCrystalText = 0.11 }
local TOP_RIGHT_DY = -0.03
local top_right_found, top_right_base = {}, setmetatable({}, { __mode = "k" })
local plus_tick = 0
-- (other pages have a "GemIcon" too, e.g. the price of the Try Again button of the fortune cards: only the top bar, which has a "TopPanel", is moved)
local function in_top_bar(e)
    local node = e.ParentTransform
    for _ = 1, 3 do
        if not node then return false end
        for _, c in ipairs(node.ChildrenTransform or {}) do
            if rawget(c, "Id") == "TopPanel" then return true end
        end
        node = node.ParentTransform
    end
    return false
end
-- (the active meshes are the ones the last frame drew: a part of a new page would show for a frame at the layout's place.  The parts are
-- also looked up in the tree of the HUD page, from the moment the page exists)
local hud_walked
local function register_top_bar_parts(root)
    local seen = {}
    local function walk(e, d)
        if type(e) ~= "table" or seen[e] or d > 9 then return end
        seen[e] = true
        local id = rawget(e, "Id")
        if top_right[id] and not top_right_found[e] and in_top_bar(e) then top_right_found[e] = top_right[id] end
        if top_bar_hidden[id] then top_bar_found[e] = true end
        for _, c in ipairs(rawget(e, "_SubEntityList") or {}) do walk(c, d + 1) end
        for _, c in ipairs(e.ChildrenTransform or {}) do walk(c, d + 1) end
    end
    walk(root, 0)
    for k, v in pairs(root) do if type(v) == "table" and k ~= "Process" and k ~= "_Parent" then walk(v, 1) end end
end
local function plus_buttons_tick()
    plus_tick = plus_tick + 1
    local hud = MainMenuProcess and MainMenuProcess:GetPageByName("HUDCommon")
    if hud and hud ~= hud_walked then hud_walked = hud; pcall(register_top_bar_parts, hud) end
    local scanning = plus_tick % 6 == 1
    if scanning then
        for _, e in ipairs(__ActiveMeshes or {}) do
            local ok, id = pcall(function() return rawget(e, "Id") end)
            if ok and top_right[id] and not top_right_found[e] and in_top_bar(e) then top_right_found[e] = top_right[id] end
            if ok and top_bar_hidden[id] then
                top_bar_found[e] = true
                -- (the texts are not among the meshes themselves: they are found below the same parent)
                local function walk(node, depth)
                    for _, c in ipairs(node.ChildrenTransform or {}) do
                        if top_bar_hidden[rawget(c, "Id")] then top_bar_found[c] = true end
                        if top_right[rawget(c, "Id")] then top_right_found[c] = top_right[rawget(c, "Id")] end
                        if depth < 3 then walk(c, depth + 1) end
                    end
                end
                local par = e.ParentTransform
                if par then walk(par, 0) end
            end
        end
    end
    for e, dx in pairs(top_right_found) do
        if rawget(e, "IsDestroyed") then top_right_found[e] = nil
        else
            local p = e.Position2D
            local base = top_right_base[e]
            if p then
                if not base then base = { x = p.x, y = p.y }; top_right_base[e] = base end
                local want_x, want_y = base.x + dx, base.y + TOP_RIGHT_DY
                if math.abs(p.x - want_x) > 1e-5 or math.abs(p.y - want_y) > 1e-5 then
                    e.Position2D = Vector2(want_x, want_y)
                    pcall(e._UpdateWorldPosition, e)   -- (the world position is only marked dirty: the frame would draw the old place)
                end
            end
        end
    end
    for e in pairs(top_bar_found) do
        if rawget(e, "IsDestroyed") then top_bar_found[e] = nil
        else
            e.Visible = false
            pcall(function() e.IsEnabled = false end)   -- (not moved away: the parts below it in the layout follow their parent)
        end
    end
end
-- Starting a run takes one unit of energy: with the mod on the counter is kept full, so it never goes down (and there is nothing to wait for).
local energy_tick = 0
local function keep_energy_full()
    energy_tick = energy_tick + 1
    if energy_tick % 30 ~= 0 then return end   -- (twice a second is plenty: it only changes when a run starts)
    local s = MainMenuProcess and MainMenuProcess.SotHandles
    if not s then return end
    local total = rawget(s, "_TotalSotAmount")
    if total and rawget(s, "_CurrentSotAmount") ~= total then rawset(s, "_CurrentSotAmount", total) end
end
-- The clip area of the settings list is only set while the page is active, after the panel has slid up: until then the list is clipped where
-- the page was last (the first row cut off while the panel rises, and for good on a slow phone).  While the page is shown it follows the panel.
local clip_lists = { MenuOptionsPage = "ScrollList", MenuAchievementPage = "ScrollList", ShopPage = "InstanceUpgradeScroll" }
local function settings_clip_tick()
    local menu = MainProcess and MainProcess:GetEntity("TagMenuManager")
    local page = menu and menu.CurrentPage
    local field = page and clip_lists[page.PageName]
    if not field then return end
    local list, mask = rawget(page, field), rawget(page, "_scrollMask")
    if not (list and mask) then return end
    list:SetScrollArea(mask)
    list:SetTouchArea(mask)
    -- (the rows are clipped to the mask once, when the list is made: shown again while the panel is still sliding up, they were clipped lower than
    -- the panel ends up, and the first row was cut off)
    if rawget(list, "ScissorArea") then list:ApplyScissorAreaOnChildren() end
end
-- The pause popup and the game over popup of the endless run are made from the same Flash layout (EndlessRun.json, about 480 entities: 400 to 500 ms of one frame
-- on a phone) every time they are shown, and destroyed when they are left.  Their ShowAction reuses content that is there, so the content is kept (hidden) instead,
-- and the two texts that are read from the run when the page is made (the score and the orbs collected) are set again when it is shown again.  The page's own
-- HideAction does the rest (the leaderboards, the blur, the loader): only the destroying of the menu is held back, and the field that points to it put back.
local function keep_flash_menu(def, field, refresh, also)
    local orig_hide, orig_show = def.HideAction, def.ShowAction
    if not (orig_hide and orig_show) then return end
    def.HideAction = function(self, ...)
        local menu = rawget(self, field)
        local json = type(menu) == "table" and not rawget(menu, "IsDestroyed") and menu.Content and menu.Content.JSonContent
        if not json then return orig_hide(self, ...) end
        rawset(menu, "Destroy", function(m) pcall(function() json:SetActive(false) end) end)
        -- (the other parts the page made with its content, the leaderboards: the page's code goes on reading them while the content exists)
        local kept = {}
        for _, f in ipairs(also or {}) do
            local e = rawget(self, f)
            if type(e) == "table" and not rawget(e, "IsDestroyed") then
                kept[f] = e
                rawset(e, "Destroy", function() end)
            end
        end
        local ok, r1, r2, r3 = pcall(orig_hide, self, ...)
        rawset(menu, "Destroy", nil)
        rawset(self, field, menu)
        for f, e in pairs(kept) do rawset(e, "Destroy", nil); rawset(self, f, e) end
        if not ok then error(r1, 0) end
        return r1, r2, r3
    end
    def.ShowAction = function(self, ...)
        local had = rawget(self, field)
        local r1, r2, r3 = orig_show(self, ...)
        if had and refresh then
            local ok, err = pcall(refresh, self)
            if not ok then print("[MENUKEEP] refresh failed: " .. tostring(err)) end
        end
        return r1, r2, r3
    end
end
local function refresh_endless_run_texts(self)
    local content = self.EndlessMenu.Content
    local score = self.Process:GetEntity("TagScoreManager").GameScore
    content:GetEntity("ScoreText").Text = score
    local hud = self.Process:GetPageByName("GamePage").Hud
    content:GetEntity("MultiplierText_003").Text = hud.CrystalTxt:GetCurrentCollectedCrystals()
end
-- (the popup before a run: the best score and the multiplier, read when it is made)
local function refresh_endless_play_texts(self)
    local content = self.EndlessMenu.Content
    content:GetEntity("ScoreText").Text = self.Process:GetEntity("TagScoreManager").GameHighScore
    content:GetEntity("MultiplierText_002").Text = "x" .. self.Process.GameStatistics.GameXP
end
overrides.EndlessPlayPopup = function(def) keep_flash_menu(def, "EndlessMenu", refresh_endless_play_texts, { "WorldWideLeaderboard", "FriendsLeaderboard" }) end
overrides.EndlessPausePopup = function(def) keep_flash_menu(def, "EndlessMenu", refresh_endless_run_texts, { "WorldWideLeaderboard", "FriendsLeaderboard" }) end
overrides.EndlessGameOverPopup = function(def) keep_flash_menu(def, "EndlessMenu", refresh_endless_run_texts, { "WorldWideLeaderboard", "FriendsLeaderboard" }) end

