-- Class overrides, part 6 of 11 (the files of this folder are joined and run as one chunk, "engine/overrides"; the index is 00_index.lua):
-- The cooldown rings of the power-up and rewind buttons (scissor_rings) and the Upgrades page that keeps its content.
-- The circular cooldown rings of the power-up / rewind buttons are half discs that rotate behind a rectangular
-- "GeneralMask" (the masked entity's Mask property); the device clips the ring to that rectangle natively, here
-- the mask rectangle has to be handed to the ring as its scissor or the whole half disc shows up as a white blob.
local function scissor_rings(self)
    -- the HUD manager that created the effect owns the Hud (the process itself has none)
    local owner = self.Parent
    local content = owner and owner.Hud and owner.Hud.Content
    if not content then
        local process = self.Process
        content = process and process.Hud and process.Hud.Content
    end
    if not content then return end
    for _, key in ipairs({ "CircularProgressRing1", "CircularProgressRing2" }) do
        local ring = rawget(self, key)
        if ring then
            -- the ring's mask is GeneralMask_02<n> for CircularProgressBar_0<n>; find n by identity
            local maskName = ring.Mask
            if type(maskName) ~= "string" or maskName == "" then
                maskName = nil
                for n = 1, 4 do
                    local ok, e = pcall(function() return content:GetEntity("CircularProgressBar_0" .. n) end)
                    if ok and e == ring then maskName = "GeneralMask_02" .. n break end
                end
            end
            local ok, mask = pcall(function() return maskName and content:GetEntity(maskName) end)
            if ok and mask and mask.CenterPosition2D and mask.Scale2D then
                ring.Scissor = { Position = mask.CenterPosition2D, Scale = mask.Scale2D * 0.5 }
            end
        end
    end
end
-- the masks' positions settle after the HUD has been laid out, so refresh now and then
local function scissor_rings_periodic(self)
    local n = (rawget(self, "_ScissorTick") or 0) + 1
    rawset(self, "_ScissorTick", n)
    if n <= 5 or n % 30 == 0 then scissor_rings(self) end
end
overrides.UI_Hud_TimerEffect = function(def)
    after(def, "SetInstance", scissor_rings)
    after(def, "StartEffect", scissor_rings)
    after(def, "ActiveUpdate", scissor_rings_periodic)
end
local rewind_bar_override = overrides.UI_Hud_NewRewindBar   -- (the one above: the rewind traces and the quiet bar of the bonus dimensions)
overrides.UI_Hud_NewRewindBar = function(def)
    rewind_bar_override(def)
    after(def, "SetInstance", scissor_rings)
    after(def, "OnUpdate", scissor_rings_periodic)
end

-- The Upgrades page is rebuilt from its Flash layout every time it is opened (~200 ms of one frame) and destroyed
-- when it is closed.  Its ShowAction already knows how to reuse existing content, so the content is kept (hidden)
-- instead of destroyed, and refreshed with the current values when the page is shown again.
overrides.ShopPage = function(def)
    local orig_show = def.ShowAction
    def.ShowAction = function(self, ...)
        local reuse = self.ShopMenu and true or false
        self._ShopHiddenCached = false
        local r1, r2 = orig_show(self, ...)
        if reuse and self.InstanceUpgradeScroll and self.ShopMenu then
            pcall(function() self.InstanceUpgradeScroll:SetValues(self.ShopMenu.Content) end)
        end
        return r1, r2
    end
    local orig_hide = def.HideAction
    def.HideAction = function(self, ...)
        local menu = self.ShopMenu
        local json = menu and menu.Content and menu.Content.JSonContent
        -- a list that has been scrolled keeps its state (rows moved, recycled, hidden, clipped): it is not kept, the page is destroyed as the game does
        -- and built again next time
        local list = rawget(self, "InstanceUpgradeScroll")
        local scrolled = false
        if list then
            local ok, v = pcall(function() return math.abs(list.LocalPosition2D.y) > 0.001 or (list._swapNumber or 0) ~= 0 end)
            scrolled = not ok or v
        end
        if scrolled and orig_hide then return orig_hide(self, ...) end
        if json then
            json:SetActive(false)
            self._ShopHiddenCached = true
            pcall(function() MainMenuProcess.BlurHandler:StopBlur() end)
        end
        if self.IsShopShown then
            pcall(function()
                FlurryManager:OnSecondaryStoreExitTracking("Secondary Shop", self.itemBought, self.sStoreScroll,
                                                           self.sStoreVisits, self.CancelPurchase)
            end)
        end
        self.IsShopShown = false
    end
    local orig_deactivate = def.DeactivateAction
    def.DeactivateAction = function(self, ...)
        -- the script version found no content here: it had been destroyed by HideAction
        if self._ShopHiddenCached then return end
        return orig_deactivate(self, ...)
    end
end

