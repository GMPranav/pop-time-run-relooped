-- The settings' Sound and Music buttons.  The game's button says what a press does (OFF while the sound is on): the two rows are drawn as ON | OFF, two
-- halves side by side, the one that is the state now pressed in (dark) and the other raised: that one is the game's own button, so the press goes to
-- it, and the pressed half takes no taps.  The row has one button and one label, so the pressed half is the row's unused "RestoreIcon" picture and its
-- label the label of the blank row two below (the list has six rows and three are blank).  The slide-in sets the parts' places again each frame, and the
-- clip of an unused part is its own row's, which is out of sight, so all of it is put right after every frame's update (__SettingsToggleTick, called by
-- __SideRowsTick).
local TOGGLE_HALF = 0.27      -- the width of a half, in the panel's units (2 for its 640)
local TOGGLE_STEP = TOGGLE_HALF * 0.90   -- how far apart their middles are: the picture has a margin of 4.5 % at each side, so the frames meet when they overlap by that
local TOGGLE_MIDDLE = 0.64    -- where they meet, across the row
local TOGGLE_TEXT = 56        -- the width of the words on a half, in units of text (104 on the whole button)

-- Position2D reads back a little different from what was set for a label whose pivot was moved: the part is put where it reads (x, y)
local function put(e, x, y)
    e.Position2D = Vector2(x, y)
    local p = e.Position2D
    if math.abs(p.x - x) > 1e-4 or math.abs(p.y - y) > 1e-4 then e.Position2D = Vector2(2 * x - p.x, 2 * y - p.y) end
    pcall(e._UpdateWorldPosition, e)
end

-- the heights of a row's parts over its background, noted the first time the row is seen (before any part is moved)
local function noted(row, parts)
    local note = rawget(row, "_toggleNote")
    if note then return note end
    local background = row:GetEntity("ScrollBase")
    local base = background.Position2D
    note = { height = parts.button.Scale2D.y, width = parts.button.Scale2D.x }
    for name, e in pairs(parts) do note[name] = e.Position2D.y - base.y end
    rawset(row, "_toggleNote", note)
    return note
end

local function toggle_row(rows, index)
    local row, spare = rows[index], rows[index + 2]
    if not (row and spare) then return end
    local button, label, decor = row:GetEntity("BlueButton"), row:GetEntity("HomeText"), row:GetEntity("RestoreIcon")
    local feedback, background, other = row:GetEntity("i_InstanceNode_07"), row:GetEntity("ScrollBase"), spare:GetEntity("HomeText")
    if not (button and label and decor and feedback and background and other) then return end
    if button.ToggleName ~= "SFX" and button.ToggleName ~= "Music" then return end
    local note = noted(row, { button = button, label = label, feedback = feedback })
    local top = background.Position2D.y
    -- the state: the game keeps "toggled" for what the button would switch ON again
    local on = not button.Toggled
    local texts = MainMenuProcess.LocalizationManager
    local on_word, off_word = texts:GetText("ME", "TXT10_00037"), texts:GetText("ME", "TXT10_00038")
    local left, right = TOGGLE_MIDDLE - TOGGLE_STEP * 0.5, TOGGLE_MIDDLE + TOGGLE_STEP * 0.5
    local raised_x, pressed_x = on and right or left, on and left or right
    local y = top + note.button
    for _, e in ipairs({ button, decor }) do
        local size = e.Scale2D
        if math.abs(size.x - TOGGLE_HALF) > 1e-4 or math.abs(size.y - note.height) > 1e-4 then e.Scale2D = Vector2(TOGGLE_HALF, note.height) end
    end
    put(button, raised_x, y)
    put(feedback, raised_x, top + note.feedback)
    put(decor, pressed_x, y)
    decor.Texture = "BlueButtonFeedback"
    decor.Visible = true
    pcall(function() decor.IsEnabled = true; other.IsEnabled = true end)
    -- the words: the same font on both halves, small enough for the longer word
    other.Visible = true
    local raised_word, pressed_word = on and off_word or on_word, on and on_word or off_word
    if label.Text ~= raised_word then label.Text = raised_word end
    if other.Text ~= pressed_word then other.Text = pressed_word end
    local pivot = label.PivotPosition2D
    if other.PivotPosition2D ~= pivot then other.PivotPosition2D = pivot end
    local key = on_word .. "|" .. off_word
    local size = rawget(label, "_toggleSize")
    if not size or rawget(label, "_toggleKey") ~= key then
        local smallest
        for _, e in ipairs({ label, other }) do
            e.Text = on_word; fit_one_line(e, TOGGLE_TEXT); smallest = math.min(smallest or e.FontSize, e.FontSize)
            e.Text = off_word; fit_one_line(e, TOGGLE_TEXT); smallest = math.min(smallest, e.FontSize)
        end
        size = smallest
        rawset(label, "_toggleSize", size)
        rawset(label, "_toggleKey", key)
        label.Text, other.Text = raised_word, pressed_word
    end
    for _, e in ipairs({ label, other }) do
        if e.FontSize ~= size then e.FontSize = size end
        e.LineWrap = false
    end
    put(label, raised_x, top + note.label)
    put(other, pressed_x, top + note.label)
    decor.Scissor = button.Scissor
    other.Scissor = button.Scissor
end

-- The glow of a press is the game's own effect, made for a whole button: on a half it is narrowed to the half's width, once, when it appears at one of them
local function narrow_glows(rows)
    local vfx = MainMenuProcess:GetEntity("TagVFXManager")
    if not vfx then return end
    for _, field in ipairs({ "_feedbackButtonPurchasedSpartikle", "_feedbackButtonPressedSpartikle" }) do
        local glow = rawget(vfx, field)
        if glow and not rawget(glow, "IsDestroyed") and not rawget(glow, "_toggleGlow") then
            local at = glow.Position
            for index = 2, 3 do
                local row = rows[index]
                local note = row and rawget(row, "_toggleNote")
                local feedback = row and row:GetEntity("i_InstanceNode_07")
                if note and feedback then
                    local place = feedback.Position
                    if math.abs(at.x - place.x) < 0.02 and math.abs(at.z - place.z) < 0.02 then
                        rawset(glow, "_toggleGlow", true)
                        local size = glow.Scale
                        glow.Scale = Vector3(size.x * TOGGLE_HALF / note.width, size.y, size.z)
                    end
                end
            end
        end
    end
end

function __SettingsToggleTick()
    local menu = MainProcess and MainProcess:GetEntity("TagMenuManager")
    local page = menu and menu.CurrentPage
    local list = page and page.PageName == "MenuOptionsPage" and rawget(page, "ScrollList")
    if not list then return end
    local rows = {}
    for node in list:SubEntities() do rows[node.indexId] = node end
    for index = 2, 3 do
        local ok, err = pcall(toggle_row, rows, index)
        if not ok and not rawget(_G, "__toggle_said") then rawset(_G, "__toggle_said", true); print("[SETTINGS] the toggle halves failed: " .. tostring(err)) end
    end
    pcall(narrow_glows, rows)
end
