-- Class overrides, part 1 of 11 (the files of this folder are joined and run as one chunk, "engine/overrides"; the index is 00_index.lua):
-- The helpers (`after`) and the small fixes: text elements, the shop's scroll lists, the cinematic camera, the weapon shop's back button.

local overrides = {}

-- Calls the original method, then `after(self, ...)`.
local function after(def, name, fn)
    local orig = def[name]
    def[name] = function(self, ...)
        local r1, r2, r3 = nil, nil, nil
        if orig then r1, r2, r3 = orig(self, ...) end
        fn(self, ...)
        return r1, r2, r3
    end
end

-- Text elements built on PopCommonFontText are plain PakGUIText2D elements here: its (empty) creation
-- callbacks must still run the base text setup.
overrides.PopCommonFontText = function(def)
    for _, name in ipairs({ "OnCreate", "OnCreateAfterSetters", "OnCreateAfterSubEntities" }) do
        after(def, name, function(self)
            local base = rawget(_G, "PakGUIText2D")
            if base and base[name] then base[name](self) end
        end)
    end
end

-- Scroll lists touch particle children that do not exist in every shop layout.
local scissor_children = { "_nameText", "_descriptionText", "_smokeParticleFront", "_smokeParticleBack",
                           "_lightBeamParticle", "_smokeParticleFrontFlipped", "_dustParticle" }
local function guard_scissor(def)
    local orig = def._applyScissorAreaOnChildren
    if not orig then return end
    def._applyScissorAreaOnChildren = function(self, ...)
        local dummies = {}
        for _, key in ipairs(scissor_children) do
            if not self[key] then
                dummies[key] = rawget(self, key)
                rawset(self, key, {})
            end
        end
        local ok, err = pcall(orig, self, ...)
        for key, old in pairs(dummies) do rawset(self, key, old) end
        if not ok then error(err, 0) end
    end
end
overrides.PopCharacterScrollList = guard_scissor
overrides.PopDimensionScrollList = guard_scissor

-- A cinematic's camera is destroyed when it ends; forget it so it is not destroyed twice.
overrides.PoPCinematicLoader = function(def)
    after(def, "OnCinematicEnd", function(self) self.CineCam = false end)
end
overrides.GameProcess = function(def)
    local orig = def.Reset
    if not orig then return end
    def.Reset = function(self, ...)
        local transition = self.TransitionCinematic
        local r1, r2, r3 = orig(self, ...)
        if transition then transition.CineCam = false end
        return r1, r2, r3
    end
end

-- The weapon shop back button also returns to the main page (there is no device back gesture) and accepts
-- a wider press area.
overrides.UI_WeaponCancelButton = function(def)
    def.StrictRelease = false
    def._InteractiveRectMinX = -0.35
    def._InteractiveRectMaxX = 0.35
    def._InteractiveRectMinY = -0.35
    def._InteractiveRectMaxY = 0.35
    def.OnButtonReleased = function(self)
        local page = self.Process:GetPageByName("CharactersShopUpPage")
        if page and page.PlayPanelDownAnimation then
            pcall(function() page:PlayPanelDownAnimation() end)
        end
        if MainMenuProcess and MainMenuProcess.SwitchPage then
            pcall(function() MainMenuProcess:SwitchPage({ PageName = "MainPage" }) end)
        end
    end
end

