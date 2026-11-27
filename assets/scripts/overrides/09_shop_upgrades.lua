-- Class overrides, part 9 of 11 (the files of this folder are joined and run as one chunk, "engine/overrides"; the index is 00_index.lua):
-- Power-ups, the characters' names, the fortune cards' energy cards, the upgrade list and bars, the crystal treasury, the mini shop, the daily bonus,
-- the share buttons of the run end screens, the reward for connecting.
-- The quest collectibles (petals, totems, keys) are made one fifth bigger when a power-up is initialised (Scale = Scale + Scale * 0.2): when an entity
-- is initialised again (the track sections are recycled), that compounds, and the item grows with every use.  The size it was made with is kept
-- and put back before the next initialisation.
overrides.PowerUp = function(def)
    local orig = def.OnInitialize
    if not orig then return end
    def.OnInitialize = function(self, ...)
        local base = rawget(self, "__baseScale")
        if base then
            local s = self.Scale
            if s and (math.abs(s.x - base[1]) > 1e-4) then print(string.format("[POWERUP] scale %.2f back to %.2f", s.x, base[1])) end
            self.Scale = Vector3(base[1], base[2], base[3])
        else
            local s = self.Scale
            if s then rawset(self, "__baseScale", { s.x, s.y, s.z }) end
            __powerup_logs = (__powerup_logs or 0) + 1
            if __powerup_logs <= 6 then print(string.format("[POWERUP] first init %s scale %.2f", tostring(rawget(self, "Mesh")), s and s.x or -1)) end
        end
        return orig(self, ...)
    end
end

-- The names of the last four characters are placeholders in the game's own list ("THE CHAR8", "THE CHAR9", "THE CHAR10", and the Rogue again for the
-- seventh): quests that need one of them ("GET 360 ORBS WITH THE CHAR8", "SELECT THE CHAR8 FROM THE CHARACTER STORE") showed them.  The names are the
-- ones of the localisation file (ME_TXT3_00026 ... 00039: the Lost Soul, the Forest Spirit, the Warrior, the Immortal).
overrides.GameConstants = function(def)
    local list = def.CharacterList
    if type(list) == "table" then
        local names = { [7] = "THE LOST SOUL", [8] = "THE FOREST SPIRIT", [9] = "THE WARRIOR", [10] = "THE IMMORTAL" }
        for i, n in pairs(names) do list[i] = n end
    end
end

-- The energy cards (FIRST BLOOM, FINAL BLOOM) are out of the fortune cards' pool: runs do not use energy in this port, so the cards would give nothing.
-- The pools lose them (the game itself leaves the last card of the Low and High pools out while Super Vitality is active, so each keeps one spare entry),
-- and the cards the game shows next to the chosen one are not drawn from them either (their availability is kept down before every draw).
local energy_cards = { InstantRefill = true, LargeInstantRefill = true }
local function without_energy_cards(rules)
    if not rules then return end
    for _, pool_name in ipairs({ "LC", "HC" }) do
        local pool = rules.RewardListPools and rules.RewardListPools[pool_name]
        if pool and not rawget(pool, "__no_energy") then
            local kept = {}
            for _, entry in ipairs(pool) do if not energy_cards[entry.CardId] then kept[#kept + 1] = entry end end
            for i = #pool, 1, -1 do pool[i] = nil end
            for _, entry in ipairs(kept) do pool[#pool + 1] = entry end
            for _, entry in ipairs(kept) do pool[#pool + 1] = entry end   -- (each twice: the same chances, and the last entry the game may skip is a copy)
            rawset(pool, "__no_energy", true)
        end
    end
    for id in pairs(energy_cards) do
        local card = rules.RewardListText and rules.RewardListText[id]
        if card then card.Availability = -100 end
    end
end
overrides.FortuneCardRuleSets = function(def)
    after(def, "OnCreateAfterSubEntities", function(self) guarded("fortune cards", without_energy_cards, self) end)
    after(def, "UpdateAllFortuneCardAvailability", function(self) guarded("fortune cards", without_energy_cards, self) end)
end
overrides.FortuneCardScene = function(def)
    for name, fn in pairs(def) do
        if type(fn) == "function" and (name == "SelectFortuneCards" or name == "ResetCards" or name == "OnCardEventComplete") then
            def[name] = function(self, ...)
                guarded("fortune cards", function() without_energy_cards(self.Parent and self.Parent.FortuneCardRuleSets or self.FortuneCardRuleSets) end)
                return fn(self, ...)
            end
        end
    end
end

-- The Upgrades list loses SUPER VITALITY and ENERGY (energy is not used up in this port).  Each row of the list is a node of its own, made for one
-- entry of the list's sequence: the two nodes are put away and the rows below them move up into their places.
local function without_energy_rows(list)
    local seq = list.ScrollListSequence
    local drop = {}
    for i, name in ipairs(seq or {}) do if name == "SuperVItalityShop" or name == "EnergyShop" then drop[i] = true end end
    local nodes = {}
    for node in list:SubEntities() do nodes[#nodes + 1] = node end
    if #nodes < 2 then return end
    table.sort(nodes, function(a, b) return (a.indexId or 0) < (b.indexId or 0) end)
    local step = nodes[1].Position2D.y - nodes[2].Position2D.y   -- (the distance of two rows)
    for _, node in ipairs(nodes) do
        if not rawget(node, "__rows_moved") then
            rawset(node, "__rows_moved", true)
            local up = 0
            for i in pairs(drop) do if i < (node.indexId or 0) then up = up + 1 end end
            if drop[node.indexId or 0] then
                pcall(hide_tree, node)
                pcall(function() node.IsEnabled = false end)
                pcall(function() local p = node.Position2D; node.Position2D = Vector2(p.x + 1000, p.y) end)
            elseif up > 0 then
                local p = node.Position2D
                node.Position2D = Vector2(p.x, p.y + step * up)
            end
        end
    end
end
-- The BUY ORBS / BUY GEMS popups (shown when the player lacks one of the two) sold packs for real money, priced by the app store.  Here they are an
-- exchange between the two currencies: a pack of orbs costs gems and a pack of gems costs orbs, at the rate the game's own packs have (every tier of
-- the real-money packs gives 175 orbs per gem).
local ORBS_PER_GEM = 175
local function pack_price(button_type, amount)   -- (button type 0: a pack of orbs, paid in gems; 1: a pack of gems, paid in orbs)
    if button_type == 0 then return math.ceil(amount / ORBS_PER_GEM), "GEMS" end
    return amount * ORBS_PER_GEM, "ORBS"
end
overrides.CrystalTreasuryScrollList = function(def)
    local orig = def.SetEntityData
    def.SetEntityData = function(self, node, ...)
        local r1, r2 = orig(self, node, ...)
        pcall(function()
            local btn = node:GetEntity("GreenButton_001")
            local amount = btn.Premium
            if (btn.ButtonType == 0 or btn.ButtonType == 1) and type(amount) == "number" then
                local price, unit = pack_price(btn.ButtonType, amount)
                btn.Cost = price
                local txt = node:GetEntity("PackagePriceText")
                txt.Text = tostring(price)
                txt.FontSize = #txt.Text > 6 and 17 or 22
                -- the price is the number with the currency's icon before it (the picture of the video offers is used for the icon)
                local icon, base = node:GetEntity("VideoIcon"), node:GetEntity("GreenButton_001").Position2D
                icon.Texture = unit == "GEMS" and "GemIcon" or "CrystalIcon"
                icon.Scale2D = unit == "GEMS" and Vector2(0.125, 0.075) or Vector2(0.145, 0.0625)   -- (two lines like the shop: the icon above, the number below)
                icon.Position2D = Vector2(base.x, base.y + 0.032)
                icon.Visible = true
                txt.Position2D = Vector2(base.x, base.y - 0.022)
            end
        end)
        return r1, r2
    end
end
overrides.PoPCrystalTreasuryButton = function(def)
    local orig = def.OnButtonReleased
    def.OnButtonReleased = function(self, ...)
        local bt, amount = self.ButtonType, self.Premium
        if not ((bt == 0 or bt == 1) and type(amount) == "number") then return orig(self, ...) end
        if not self:CheckIfButtonInsideMask() then return end
        local stats = self.Process.GameStatistics
        local price = pack_price(bt, amount)
        if bt == 0 then   -- orbs for gems
            if (stats.GameTokens or 0) < price then print("[EXCHANGE] not enough gems (" .. tostring(stats.GameTokens) .. " < " .. price .. ")") return end
            stats:OnDeductGameTokens(price)
            stats:OnAddGameCrystals(amount)
        else              -- gems for orbs
            if (stats.GameCrystals or 0) < price then print("[EXCHANGE] not enough orbs (" .. tostring(stats.GameCrystals) .. " < " .. price .. ")") return end
            stats:OnDeductGameCrystals(price)
            stats:OnAddGameTokens(amount)
        end
        print("[EXCHANGE] " .. (bt == 0 and (price .. " gems -> " .. amount .. " orbs") or (price .. " orbs -> " .. amount .. " gems")))
    end
end
-- The compact popup (shown when a purchase lacks gems or orbs: one pack, the smallest that covers the missing amount): the same exchange.
overrides.MiniShopPage = function(def)
    after(def, "SetData", function(self)
        pcall(function()
            local c = self.MiniShopMenu.Content
            local btn = c:GetEntity("GreenButton_001")
            local amount = btn.Premium
            if (btn.ButtonType == 0 or btn.ButtonType == 1) and type(amount) == "number" then
                local price, unit = pack_price(btn.ButtonType, amount)
                btn.Cost = price
                local txt = c:GetEntity("PackagePriceText")
                local label = tostring(price)
                txt.FontSize = #label > 6 and 17 or 22
                txt.Text = label
                c:GetEntity("PackagePriceText_001").Text = ""
                local icon, base = c:GetEntity("VideoIcon"), btn.Position2D
                icon.Texture = unit == "GEMS" and "GemIcon" or "CrystalIcon"
                icon.Scale2D = unit == "GEMS" and Vector2(0.125, 0.075) or Vector2(0.145, 0.0625)
                icon.Position2D = Vector2(base.x, base.y + 0.032)
                icon.Visible = true
                txt.Position2D = Vector2(base.x, base.y - 0.022)
            end
        end)
    end)
end
-- The upgrade bars: SetProgress scales the bar to <progress> * MaxScale, and SetMaxScale remembers the bar's full scale.  MaxScale was the scale
-- vector itself, not a copy of it, so every SetProgress shrank "the full size" too: the bars showed the right fill once, then less and less after
-- every later update (back from a run).  A copy of the full scale is kept, once.
overrides.PoPUpgradeBar = function(def)
    def.SetMaxScale = function(self)
        if rawget(self, "MaxScale") then return end
        local s = self.ScaleFactor2D
        rawset(self, "MaxScale", Vector2(s.x, s.y))
    end
    -- The full scale the bar remembers was taken before its layout was done (0.75 across, where the bar's own background ends at 0.657): a full bar would
    -- run 14% past the end of its background, and level 1 of 7 filled more than a segment.  The fill's full width is the background's: BarBg_<n> next to Bar_<n>.
    local set_progress = def.SetProgress
    if set_progress then
        def.SetProgress = function(self, progress, ...)
            pcall(function()
                local bg = rawget(self, "_bgBar")
                if bg == nil then
                    bg = false
                    local id = rawget(self, "Id")
                    local par = rawget(self, "_Parent")
                    if type(id) == "string" and par then
                        local bgid = id:gsub("^Bar_", "BarBg_")
                        for _, c in ipairs(rawget(par, "_SubEntityList") or {}) do
                            if rawget(c, "Id") == bgid then bg = c; break end
                        end
                    end
                    rawset(self, "_bgBar", bg)
                end
                local ms = rawget(self, "MaxScale")
                if bg and ms and not rawget(bg, "IsDestroyed") then
                    local w = bg.ScaleFactor2D.x
                    if w and w > 0 and math.abs(ms.x - w) > 1e-4 then rawset(self, "MaxScale", Vector2(w, ms.y)) end
                end
            end)
            return set_progress(self, progress, ...)
        end
    end
end
overrides.UpgradeScrollList = function(def)
    local buy_cards = def.BuyMystryScarf
    if buy_cards then
        def.BuyMystryScarf = function(self, ...)
            cards_state, cards_total = "opened", 0
            return buy_cards(self, ...)
        end
    end
    after(def, "OnCreateAfterSubEntities", function(self) guarded("upgrade rows", without_energy_rows, self) end)
    after(def, "SetValues", function(self) guarded("upgrade rows", without_energy_rows, self) end)
    -- ORB DOUBLER and SUPER REWIND were real-money purchases (priced by the app store, with an internet check): they are bought with gems now, through
    -- the game's own gem purchase (the button is made a gem button: its price, the gem icon).
    local gem_prices = { CrystalDoubler = 400, SuperRewindShop = 25 }
    local orig = def.SetEntityData
    def.SetEntityData = function(self, node, ...)
        local r1, r2 = orig(self, node, ...)
        pcall(function()
            local price = gem_prices[self.ScrollListSequence[node.indexId or 0]]
            local btn = price and node:GetEntity("GreenButton_001")
            if btn and btn.Visible then
                btn.ButtonType, btn.Cost = 1, price
                local icon = node:GetEntity("CrystalButton_001")
                if icon then icon.Visible = true; icon.Texture = self.ParentInstance:GetEntity("GemButton_001").Texture end
                node:GetEntity("UpgradeCostText").Text = tostring(price)
                node:GetEntity("UpgradeCostText_001").Text = ""
                node:GetEntity("PackagePriceText_001").Text = ""
            end
        end)
        return r1, r2
    end
end

-- Daily Bonus: no friends list (which is what the connect page and the invite button are for), only the player's own row.
overrides.DailyBonusPage = function(def)
    local orig_hide, orig_status = def.HideFriendsList, def.OnCheckInternetStatus
    def.HideFriendsList = function(self, ...)   -- called when the list is "not available": the connect page
        if not remove_facebook() then return orig_hide(self, ...) end
        self.Process.DailyBonusManager.DailyActiveFriendsList = {}
        local r = orig_hide(self, ...)
        for _, e in ipairs({ self._inviteBtn, self._inviteTxt }) do
            if e then hide_entity(e) end
        end
        hide_entities(self.DailyBonusMenu.Content, { "BrownBase", "FacebookLeaderboardText", "InsetPanel" })   -- "collect bonus from friends" and the empty bar of the list
        return r
    end
    def.OnCheckInternetStatus = function(self, ...)   -- offline would reset the list to "not connected"
        if remove_facebook() then return end
        return orig_status(self, ...)
    end
end

-- The run end screens (quest complete / failed, high score, endless game over) have a SHARE button (PopGameOverShareButton, with its
-- own label); the pages switch it on whenever their scores finish, so it is hidden again after each of those steps.
local function hide_share_buttons(page)
    for _, menu in pairs(page) do
        local content = type(menu) == "table" and rawget(menu, "Content")
        local btn = content and content:GetEntity("BlueButton_002")
        if btn and btn.ClassName == "PopGameOverShareButton" then
            hide_entity(btn)
            hide_entities(content, { "ButtonText_01", "i_InstanceNode_002" })
        end
    end
end
local share_hook_methods = { "ShowAction", "OnShow", "ActivateAction", "OnHighScoreGratificationEnd", "OnMultilierScoreGratificationEnd", "OnAnimationEnd",
                             "OnPanelUpAnimationFinished", "OnTotalScoreAnimOver", "OnCrystalScoreAnimOver" }
local function without_share_button(def)
    for _, name in ipairs(share_hook_methods) do
        if def[name] then
            after(def, name, function(self) if remove_facebook() then guarded("share button", hide_share_buttons, self) end end)
        end
    end
end
for _, page in ipairs({ "QuestCompleteGratificationPage", "QuestFailedGratificationPage", "HighScoreGratificationPage", "GameOverPage" }) do
    overrides[page] = without_share_button
end

-- the reward of connecting, paid once
local function collect_facebook_reward(process)
    if not remove_facebook() then return end
    local save = process.SaveGame
    if save:LoadTable("Mods", "FacebookReward") then return end
    save:SaveTable("Mods", "FacebookReward", { Collected = true })
    GameStatistics:OnAddGameTokens(process.StoreParameters.BaseStoreTable.ConnectToFacebook[1])
end

