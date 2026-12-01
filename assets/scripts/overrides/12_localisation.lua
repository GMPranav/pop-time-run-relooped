-- Class overrides (the files of this folder are joined and run as one chunk, "engine/overrides"; the index is 00_index.lua):
-- The languages: the game's own translations and language popup, which its settings switch off (USE_LOCALISATION = false).
--
-- All ten languages of the game's files are offered.  The order is the number the save keeps (Settings / SelectedLang), so a language that is added goes
-- to the end.
local languages_ready = false
local function apply_languages()
    if languages_ready or not rawget(_G, "LAGN_ENGLISH") then return end   -- (the tables are the game's settings: not loaded yet)
    languages_ready = true
    local portuguese = { UnicodeLangId = "pt", OasisId = "pt", DevId = "pt", FontNameList = LAGN_ENGLISH.FontNameList, PPolicyID = "DEFAULT" }
    local offered = { LAGN_ENGLISH, LAGN_ESPANOL, LAGN_FRENCH, LAGN_GERMAN, LAGN_ITALIAN, portuguese, LAGN_RUSSIAN, LAGN_JAPANESE, LAGN_KOREAN, LAGN_CHINESE }
    -- (Name: the popup's button; Label: the settings' button, in capitals with the accents, which string.upper would leave small)
    local names = { { "English", "ENGLISH" }, { "Español", "ESPAÑOL" }, { "Français", "FRANÇAIS" }, { "Deutsch", "DEUTSCH" },
                    { "Italiano", "ITALIANO" }, { "Português", "PORTUGUÊS" }, { "Русский", "РУССКИЙ" }, { "日本語", "日本語" }, { "한국어", "한국어" },
                    { "中文", "中文" } }
    for i, language in ipairs(offered) do language.Name, language.Label = names[i][1], names[i][2] end
    rawset(_G, "LAGN_SUPPORTED", offered)
    rawset(_G, "DEF_LANGUAGE_INDEX", 1)
    rawset(_G, "USE_LOCALISATION", true)
end

-- The game reads the saved language in two places while it starts; both find the tables above in place, and a number outside the list means English.
local function load_language_with_list(def)
    local orig = def.LoadSelectedLanguage
    if not orig then return end
    def.LoadSelectedLanguage = function(self, ...)
        apply_languages()
        local index = orig(self, ...)
        if languages_ready and not LAGN_SUPPORTED[index] then index = 1 end
        return index
    end
end
for _, class in ipairs({ "MainMenuProcess", "TextManager" }) do
    local previous = overrides[class]
    overrides[class] = function(def)
        if previous then previous(def) end
        load_language_with_list(def)
    end
end

-- Most translations lack lines that the English file has: the English file is read first, the language's own lines replace it.
local english_lines = {}   -- (line key -> English text)
local names_of_languages = "Русский РУССКИЙ 日本語 한국어 中文"   -- (written in their own letters in every language: the popup, the settings' button)
-- The font atlases are made large enough for the characters of the lines that are loaded (each is drawn into them when first used).
local function tell_font_characters(lines)
    local texts = { names_of_languages }
    for _, line in pairs(lines) do texts[#texts + 1] = tostring(line.Text) end
    Host_SetFontCharacters(table.concat(texts))
end
local previous_localization = overrides.LocalizationManager
overrides.LocalizationManager = function(def)
    previous_localization(def)
    local parse = def._ParseCSVData
    if not parse then return end
    def._ParseCSVData = function(self, file, ...)
        local language, section = tostring(file):match("^(%a%a)_(.+)$")
        local function remember(data)
            for key, line in pairs(data or {}) do english_lines[key] = line.Text end
        end
        if language and language ~= "en" then remember(parse(self, "en_" .. section, ...)) end
        local data = parse(self, file, ...)
        if language == "en" then remember(data) end
        if language then tell_font_characters(self._Lines) end
        return data
    end
end

-- An upgrade's level is saved as "Upgrade" followed by its name, and the name is a translated line: in another language the level was looked for under
-- another name, and the upgrades bought before seemed lost.  Saving and loading use the English name, as the saves made so far do.
-- (The classes UpgradeCarpetRide and UpgradePrincePower have fixed English names in the script.)
local upgrade_name_lines = {
    UpgradeMagnet = "TXT1_00011", UpgradeRush = "TXT3_00005", UpgradeSideview = "TXT1_00009", UpgradeSOT = "TXT1_00005",
    UpgradeSOTCoolDown = "TXT1_00020", UpgradeShield = "TXT1_00013", UpgradeTwoX = "TXT1_00015", UpgradeHeadStart = "TXT1_00007",
}
overrides.UpgradeBase = function(def)
    for _, method in ipairs({ "SaveUpgradeLevel", "LoadUpgradeLevel" }) do
        local orig = def[method]
        if orig then
            def[method] = function(self, ...)
                local line = upgrade_name_lines[self.ClassName]
                local english = line and english_lines["ME_" .. line]
                if not english then return orig(self, ...) end
                local shown = self.UpgradeName
                self.UpgradeName = english
                local ok, result = pcall(orig, self, ...)
                self.UpgradeName = shown
                if not ok then error(result, 0) end
                return result
            end
        end
    end
end

-- Texts that the game reads once, when it creates its data, and keeps: after a change of language they are made again by the game's own functions.
-- Only the texts are taken over; whatever else such a function sets keeps the value it had.

-- The name of an environment, in the current language, by its id.
local function environment_name(id)
    for _, dimension in ipairs({ "ThreeD", "TwoD" }) do
        local ids, names = GameConstants.EnvList[dimension], GameConstants.EnvListLocalize[dimension]
        for i, e in ipairs(ids or {}) do
            if e == id and names and names[i] then return names[i][1] end
        end
    end
end

-- The missions and quests that have made a title: object -> the name of the function that made it.
local titled = setmetatable({}, { __mode = "k" })
-- A title function is run with the environment's name in the current language (a saved mission has the name in the language it was made in); the
-- name is put back afterwards.
local function wrap_title_function(def, name)
    local fn = def[name]
    def[name] = function(self, ...)
        titled[self] = name
        local before = self.EnvironmentName
        local current = before and self.EnvironmentID and environment_name(self.EnvironmentID)
        if current then self.EnvironmentName = current end
        local ok, err = pcall(fn, self, ...)
        if current then self.EnvironmentName = before end
        if not ok then error(err, 0) end
    end
end
for _, class in ipairs({ "MissionPerform", "MissionUpgrade", "MissionUse", "MissionAttack", "MissionCollect" }) do
    local previous = overrides[class]
    overrides[class] = function(def)
        if previous then previous(def) end
        local makers = {}
        for name, fn in pairs(def) do
            -- (not the CreateUpgrade...Mission ones: their titles are fixed English in the script, and they also run the game's upgrade check, which
            -- raised an upgrade's level when they were run again)
            local maker = type(fn) == "function" and not name:match("^CreateUpgrade") and (name:match("^Create.+Mission$") or name == "CreateCrystalsTask")
            if maker then makers[#makers + 1] = name end
        end
        for _, name in ipairs(makers) do wrap_title_function(def, name) end
    end
end
for _, class in ipairs({ "QuestCoverDistance", "QuestCollectItems", "QuestCollectOrbs", "QuestDefeatWarrier", "QuestDefeatKing", "QuestJumpOverBarriers",
                         "QuestPerfectKillstreaks", "QuestSlideUnderBarriers" }) do
    local previous = overrides[class]
    overrides[class] = function(def)
        if previous then previous(def) end
        if def.SetMissionTitle then wrap_title_function(def, "SetMissionTitle") end
    end
end

local function relocalise_upgrades()
    local upgrades, count = StoreManager.StoreUpgrades, 0
    for _, field in ipairs({ "UpgradeShield", "UpgradeTwoX", "UpgradeMagnet", "UpgradeHeadStart", "UpgradeSOT", "UpgradeSOTCooldown", "UpgradeSideview",
                             "UpgradeRush" }) do
        local u = upgrades[field]
        if u then
            local locked, duration = u.LockedToLevel, rawget(u, "_DurationFactor")
            u:OnCreate()       -- the name
            u:Initialize()     -- the description
            u.LockedToLevel = locked
            if duration ~= nil then u._DurationFactor = duration end
            count = count + 1
        end
    end
    return count
end

local function relocalise_achievements()
    local old = AchievementRuleSet.RuleSets
    AchievementRuleSet:OnCreateAfterSubEntities()
    local made = AchievementRuleSet.RuleSets
    AchievementRuleSet.RuleSets = old   -- (the old list stays, with its rewards: only the texts are copied into it)
    local texts, count = {}, 0
    for _, rule in ipairs(made) do texts[rule.AchievementID] = rule end
    local function copy(target)
        local from = target and texts[target.AchievementID]
        if from then target.AchievementName, target.AchievementTitle = from.AchievementName, from.AchievementTitle end
        return from
    end
    for _, rule in ipairs(old) do if copy(rule) then count = count + 1 end end
    for _, row in ipairs(AchievementManager.Scroll_list or {}) do copy(row) end
    for _, achievement in pairs(AchievementManager.CurrentAchievements or {}) do copy(achievement) end
    return count
end

-- The characters' and weapons' names, tags and descriptions, anywhere in the list of the character shop.
local function copy_character_texts(from, to)
    for key, value in pairs(from) do
        if type(value) == "table" and type(to[key]) == "table" and getmetatable(value) == nil then
            copy_character_texts(value, to[key])
        elseif key == "Name" or key == "Tag" or key == "Description" then
            to[key] = value
        end
    end
end
local function relocalise_characters()
    local store = MainMenuProcess.PrinceData
    local old = store.Data
    store:Initialize()
    local made = store.Data
    store.Data = old   -- (what was bought and selected stays as it is)
    copy_character_texts(made, old)
    return #old
end

local function relocalise_titles()
    local count = 0
    for object, maker in pairs(titled) do
        if not rawget(object, "IsDestroyed") then
            local amount, single = object.MissionPAN, object.IsInASingleRun
            object[maker](object)
            if maker ~= "SetMissionTitle" then object.MissionPAN, object.IsInASingleRun = amount, single end
            count = count + 1
        end
    end
    return count
end

local function relocalise_data()
    for _, step in ipairs({
        { "environments", function() GameConstants:OnCreate(); return #GameConstants.EnvListLocalize.ThreeD end },
        { "upgrades", relocalise_upgrades }, { "achievements", relocalise_achievements }, { "characters", relocalise_characters },
        { "mission and quest titles", relocalise_titles },
    }) do
        local ok, result = pcall(step[2])
        print("[LANGUAGE] " .. step[1] .. ": " .. (ok and tostring(result) or ("failed: " .. tostring(result))))
    end
end

-- The settings' Language button is labelled "ENGLISH" by the script, whatever the language.
overrides.PopCommonToggleButton = function(def)
    local function relabel(self)
        if self.ToggleName ~= "Language" or not self.ToggleText then return end
        local manager = MainMenuProcess and MainMenuProcess.TextManager
        local current = manager and manager.CurrentLanguage
        if current and current.Label then self.ToggleText.Text = current.Label end
    end
    after(def, "SetInitialData", relabel)
    after(def, "OnToggle", relabel)
end

-- The port keeps the content of several pages while they are left (the overrides that set these fields): after a change of language it still has the old
-- texts.  The kept content is destroyed, as the game itself does when such a page is left, and built again on the next visit.
-- { page, the field of its content, the flag "hidden and kept" (without one: kept unless the page is shown), other parts made with the content,
--   fields that point into the content (cleared: the character shop reads its buttons before building the page again) }
local leaderboards = { "WorldWideLeaderboard", "FriendsLeaderboard" }
local kept_pages = {
    { "MainPage", "MainMenu", "_MainHiddenCached" }, { "SideScreen", "SideScreenMenu", "_SideHiddenCached" },
    { "ShopPage", "ShopMenu", "_ShopHiddenCached" }, { "MenuAchievementPage", "MenuAchievementPage", "_AchHiddenCached" },
    { "CharactersShopUpPage", "CharactersShopUpMenu", nil, nil, { "_characterButton", "_weaponsButton", "_purchaseButton" } },
    { "EndlessPlayPopup", "EndlessMenu", nil, leaderboards },
    { "EndlessPausePopup", "EndlessMenu", nil, leaderboards }, { "EndlessGameOverPopup", "EndlessMenu", nil, leaderboards },
}
local function discard_kept_pages()
    local menus = MainProcess:GetEntity("TagMenuManager")
    local current = menus and menus.CurrentPage
    for _, kept in ipairs(kept_pages) do
        local name, field, flag, parts, refs = kept[1], kept[2], kept[3], kept[4], kept[5]
        local page = MainMenuProcess:GetPageByName(name)
        local ok, result = pcall(function()
            if not page or page == current or (flag and not page[flag]) then return false end
            local content = page[field]
            if type(content) ~= "table" or rawget(content, "IsDestroyed") then return false end
            for _, part in ipairs(parts or {}) do
                local e = page[part]
                if type(e) == "table" and not rawget(e, "IsDestroyed") then e:Destroy(); page[part] = false end
            end
            content:Destroy()
            page[field] = false
            for _, ref in ipairs(refs or {}) do page[ref] = false end
            if flag then page[flag] = false end
            return true
        end)
        print("[LANGUAGE] " .. name .. (not ok and (" failed: " .. tostring(result)) or result and ": rebuilt on the next visit" or ": nothing kept"))
    end
end

-- The achievements' names and descriptions have one line each above and below the progress bar.  The labels wrap, so a longer translation put its second
-- line on the bar (the name) or on the next row (the description): they are kept on one line, in a font made small enough for it.
local function fit_one_line(e, area, wraps)   -- (area: the width to fit, for a label without a text area of its own; wraps: it keeps its lines)
    local size = rawget(e, "_fullSize")
    if not size then
        size = e.FontSize
        rawset(e, "_fullSize", size)
    end
    if not wraps then e.LineWrap = false end
    e.FontSize = size
    local box = area or e.TextAreaSize.x
    local limit = box * 1.03 + 1   -- (the slack the text renderer gives a line before it wraps: a label that fitted keeps its size)
    local width = e:GetTextSize().x
    if width <= limit then return end
    local smaller = math.max(10, math.floor(size * box / width))
    e.FontSize = smaller
    while smaller > 10 and e:GetTextSize().x > limit do
        smaller = smaller - 1
        e.FontSize = smaller
    end
end
-- A progress bar's full width is that of its background.  The game takes it from the bar when the list's texts are first filled in, which does not
-- happen on a page that is built again (as after a change of language): the bars then kept the class's default width, a fifth short.
local function full_width_bar(row)
    local bar, background = row:GetEntity("Bar_004"), row:GetEntity("BarBg_004")
    if not (bar and background) then return end
    local full, max = background.ScaleFactor2D.x, bar.MaxScale
    if math.abs(max.x - full) <= 0.01 then return end
    local progress = bar.ScaleFactor2D.x / max.x
    bar.MaxScale = Vector2(full, max.y)
    bar:SetProgress(progress)
end
local function fit_achievement_row(row)
    local filled, why = pcall(full_width_bar, row)
    if not filled then print("[LANGUAGE] the achievement bar's width failed: " .. tostring(why)) end
    for _, name in ipairs({ "AchievementName", "AchievementMission" }) do
        local e = row:GetEntity(name)
        if e then
            local ok, err = pcall(fit_one_line, e)
            if not ok then print("[LANGUAGE] fitting " .. name .. " failed: " .. tostring(err)) end
        end
    end
end
local previous_achievement_list = overrides.AchievementShopScrollList
overrides.AchievementShopScrollList = function(def)
    if previous_achievement_list then previous_achievement_list(def) end
    after(def, "SetEntityData", function(_, row) fit_achievement_row(row) end)
    after(def, "SetEntityTextOnly", function(self)
        for row in self:SubEntities() do fit_achievement_row(row) end
    end)
end

-- The line above the list ("Complete achievements to earn bonus gems!") is a centred label without a text area: a long translation ran out of the
-- panel on both sides.  It is fitted to the brown strip it stands on, about 560 units of text wide.
local previous_achievement_page = overrides.MenuAchievementPage
overrides.MenuAchievementPage = function(def)
    if previous_achievement_page then previous_achievement_page(def) end
    after(def, "ShowAction", function(self)
        local ok, err = pcall(function()
            local e = self.MenuAchievementPage.Content:GetEntity("AchievementCompleteSmallText")
            if e then fit_one_line(e, 560) end
        end)
        if not ok then print("[LANGUAGE] fitting the achievements header failed: " .. tostring(err)) end
    end)
end

-- An upgrade with a level bar has one line for its description, under the bar: a second line ran into the next row.
local previous_upgrade_list = overrides.UpgradeScrollList
overrides.UpgradeScrollList = function(def)
    if previous_upgrade_list then previous_upgrade_list(def) end
    after(def, "SetEntityData", function(_, row)
        local e = row:GetEntity("UpgradeMessage")
        if e and e.Visible then
            local ok, err = pcall(fit_one_line, e, 320)   -- (the room up to the row's button)
            if not ok then print("[LANGUAGE] fitting an upgrade's description failed: " .. tostring(err)) end
        end
    end)
end

-- The main page's Endless Run label stands under a button at the window's right edge: a long word ran off the window.
local previous_main_page = overrides.MainPage
overrides.MainPage = function(def)
    if previous_main_page then previous_main_page(def) end
    after(def, "ShowAction", function(self)
        local ok, err = pcall(function()
            local e = self.MainMenu.Content:GetEntity("EndlessRunText")
            if e then fit_one_line(e, 105, true) end
        end)
        if not ok then print("[LANGUAGE] fitting the Endless Run label failed: " .. tostring(err)) end
    end)
end

-- The labels on the popup's buttons and on the settings' buttons shrink to fit ("PORTUGUÊS", "DESACTIVADO" ran over the edges).
local BUTTON_TEXT_WIDTH = 104   -- (units of text on the blue of a button 156 wide)
local BUTTON_TEXT_LIFT = -0.4    -- (the anchor, in half heights of the label: the words stood low on the buttons)
-- (the layouts also hang these labels from a point left of their middle, so the longer the word, the further right it stood: they hang from their middle now)
local function fit_button_text(e)
    local ok, err = pcall(function()
        local pivot = e.PivotPosition2D
        if pivot and (pivot.x ~= 0 or pivot.y ~= BUTTON_TEXT_LIFT) then e.PivotPosition2D = Vector2(0, BUTTON_TEXT_LIFT) end
        fit_one_line(e, BUTTON_TEXT_WIDTH)
    end)
    if not ok then print("[LANGUAGE] fitting a button's label failed: " .. tostring(err)) end
end
local previous_toggle = overrides.PopCommonToggleButton
overrides.PopCommonToggleButton = function(def)
    previous_toggle(def)
    local function fit(self) if self.ToggleText then fit_button_text(self.ToggleText) end end
    after(def, "SetInitialData", fit)
    after(def, "OnToggle", fit)
end

-- The popup: a tap on a language applies it and closes the popup.  (In the game a tap only chose it, without showing which one was chosen, and a
-- SELECT button applied the choice.)  The current language's button is green.  The ten buttons are three rows of three and one more, which stood
-- beside SELECT and now stands in the middle.  Places for languages that are not offered are hidden.  The popup's title is written in English by the
-- script; the files have it in every language.
local function put_away(e)   -- (hidden, and moved away: a hidden button still takes taps)
    e.Visible = false
    pcall(function() e.IsEnabled = false end)
    if not rawget(e, "_langMoved") then
        rawset(e, "_langMoved", true)
        pcall(function() local p = e.Position2D; e.Position2D = Vector2(p.x + 1000, p.y) end)
    end
end
local function number_of(i) return (i < 10 and "0" or "") .. i end
local function mark_current(button, current)
    local idle = rawget(button, "_plainTexture")
    if not idle then
        idle = { button.IdleTexture or button.Texture, button.PressedTexture }
        rawset(button, "_plainTexture", idle)
    end
    button.IdleTexture = current and "GreenButton" or idle[1]
    button.PressedTexture = current and "GreenButtonFeedback" or idle[2]
    button.Texture = button.IdleTexture
end
overrides.PopLanguageSettingsButton = function(def)
    after(def, "OnButtonReleased", function()   -- (the game's own method has noted this button's language)
        local page = MainMenuProcess:GetPageByName("LanguageSettings")
        local content = page and page.LanguageSettingsMenu and page.LanguageSettingsMenu.Content
        if not content or rawget(page, "_applied") then return end
        rawset(page, "_applied", true)   -- (a second tap while the popup slides away does nothing)
        MessageStation:SendMessage("SoundManager", "OnPlayWorldSFX", "snd_ui_blue_button_click")
        content:GetEntity("BlueButton_0010"):OnButtonPressed()   -- the SELECT button's own action: save, apply, close
    end)
end
local shown_language = false   -- (the language the pages were last built in, once the popup has been opened)
overrides.LanguageSettings = function(def)
    local function arrange(self)
        local content = self.LanguageSettingsMenu and self.LanguageSettingsMenu.Content
        if not (content and languages_ready) then return end
        for i = 1, 10 do
            local button, text = content:GetEntity("BlueButton_0" .. number_of(i)), content:GetEntity("LangText_" .. number_of(i))
            local language = LAGN_SUPPORTED[i]
            if not language then
                if button then put_away(button) end
                if text then put_away(text) end
            else
                if button then mark_current(button, language.OasisId == MainMenuProcess.LocalizationManager.Language) end
                if text then
                    fit_button_text(text)
                    if button then text.Position2D = Vector2(button.Position2D.x, text.Position2D.y) end   -- (centred on it: the layout has some off)
                end
            end
        end
        for _, name in ipairs({ "BlueButton_0010", "HomeText_01", "CompletedIcon_002", "i_InstanceNode_002" }) do   -- SELECT and its parts
            local e = content:GetEntity(name)
            if e then put_away(e) end
        end
        for _, pair in ipairs({ { "BlueButton_010", "BlueButton_008" }, { "LangText_10", "LangText_08" } }) do   -- the tenth: under the middle one
            local e, middle = content:GetEntity(pair[1]), content:GetEntity(pair[2])
            if e and middle and LAGN_SUPPORTED[10] then e.Position2D = Vector2(middle.Position2D.x, e.Position2D.y) end
        end
        local title = content:GetEntity("TempText")
        if title then title.Text = MainMenuProcess.LocalizationManager:GetText("ME", "TXT10_00002") end
    end
    for _, name in ipairs({ "LoadFlashGUI", "Show", "OnLanguageChanged" }) do after(def, name, arrange) end
    after(def, "Show", function(self)
        rawset(self, "_applied", false)
        shown_language = shown_language or MainMenuProcess.LocalizationManager.Language
    end)
    after(def, "OnLanguageChanged", function()
        local language = MainMenuProcess.LocalizationManager.Language
        if shown_language and language ~= shown_language then
            relocalise_data()
            discard_kept_pages()
        end
        shown_language = language
    end)
end
