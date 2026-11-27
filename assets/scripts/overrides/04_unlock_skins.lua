-- Class overrides, part 4 of 11 (the files of this folder are joined and run as one chunk, "engine/overrides"; the index is 00_index.lua):
-- The soft mod UnlockAllSkins (every skin and weapon from the start, no invite requirement, no energy weapons) and the neutral bend of the shop weapons.
-- SOFT MOD (UnlockAllSkins, docs/MODS.md): every character skin and every weapon is available from the start.  A skin is held back by
-- three things: the shop's "bought" flags (kept in the save), the journey table's lock flag (a level to reach) and the
-- invite requirement (friends to invite); a weapon by its own "bought" flag (bought with sand / crystals).  They are set in memory only, so the save keeps the player's real progress and turning the mod off
-- gives it back.
local function unlock_all_skins()
    if not rawget(_G, "__ModUnlockAllSkins") then return end
    local mm = rawget(_G, "MainMenuProcess")
    if not mm then return end
    pcall(function()
        local journey = mm.PlayerjourneyManager and mm.PlayerjourneyManager.PlayerJourneyTable
        if journey and journey.CharacterUnlocked then
            for _, entry in ipairs(journey.CharacterUnlocked) do entry[2] = false end
        end
        local data = mm.PrinceData
        if data and data.IsPrinceBought and data.Data then
            for i = 1, #data.Data do
                data.IsPrinceBought[i] = true
                data.Data[i].Inviteable = 0   -- the "invite 3 friends" character is claimed by inviting
                for w = 1, 3 do   -- the shop shows three weapons per character; the 4th slot is a locked placeholder
                    local weapon = data.Data[i].Weapons and data.Data[i].Weapons[w]
                    if weapon then weapon.Bought = true end
                end
            end
        end
    end)
end
local function bought_character(def)
    local orig = def.LoadBoughtCharacter
    def.LoadBoughtCharacter = function(self, ...)
        if rawget(_G, "__ModUnlockAllSkins") then return true end
        if orig then return orig(self, ...) end
    end
    local orig_weapon = def.LoadBoughtWeaponForCharacter
    if orig_weapon then
        def.LoadBoughtWeaponForCharacter = function(self, prince, weapon, ...)
            if rawget(_G, "__ModUnlockAllSkins") and (weapon or 0) <= 3 then return true end
            return orig_weapon(self, prince, weapon, ...)
        end
    end
end
-- The Rogue is unlocked by inviting 3 friends (Inviteable = 1: the shop shows "INVITE 0/3" in place of his price): there is nobody to invite in this port, so
-- the requirement is taken away, whatever the settings, and the price he has (500 gems) is what unlocks him.
-- Three weapons gave energy (the Cleric's Staff of Vitality, the Magus' Cleaver of Vitality, the Forest Spirit's Spear of Eternal Vitality), which is not part of
-- this port: they give something else now (a name, the kind of reward and its amount; the store table holds the same values the character data is made from).
local weapon_swaps = {
    { prince = 3, weapon = 2, kind = "REWINDREFILL", amount = 1, name = "STAFF OF TIME" },
    { prince = 5, weapon = 3, kind = "SCOREBONUS", amount = 2000, name = "CLEAVER OF ETERNAL GLORY" },
    { prince = 8, weapon = 2, kind = "PC", amount = 15, name = "SPEAR OF FORTUNE" },
}
local function replace_energy_weapons()
    local data = MainMenuProcess.PrinceData and MainMenuProcess.PrinceData.Data
    local store = MainMenuProcess.StoreParameters and MainMenuProcess.StoreParameters.BaseStoreTable
    for _, sw in ipairs(weapon_swaps) do
        local w = data and data[sw.prince] and data[sw.prince].Weapons and data[sw.prince].Weapons[sw.weapon]
        if w then
            w.RewardType, w.RewardAmount = sw.kind, sw.amount
            if type(w.Name) == "table" then w.Name._str, w.Name._len = sw.name, #sw.name else w.Name = sw.name end
        end
        local kb, kind = store and store["Prince" .. sw.prince .. "WeaponKB"], store and store["Prince" .. sw.prince .. "WeaponKB Currency"]
        if kb then kb[sw.weapon] = sw.amount end
        if kind then kind[sw.weapon] = sw.kind end
    end
end
local function no_invite_requirement()
    pcall(function()
        local data = MainMenuProcess.PrinceData and MainMenuProcess.PrinceData.Data
        if data then for i = 1, #data do data[i].Inviteable = 0 end end
    end)
    pcall(replace_energy_weapons)
end
overrides.StorePrince = function(def)
    bought_character(def)
    after(def, "OnCreateAfterSubEntities", no_invite_requirement)
    after(def, "OnCreateAfterSubEntities", unlock_all_skins)
end
overrides.UI_CharacterManager = bought_character
overrides.PlayerjourneyManager = function(def)
    after(def, "CheckPlayerJourney", unlock_all_skins)
    after(def, "CheckPlayerJourney", no_invite_requirement)
end

-- The shop weapons are drawn with the runner's skinned shader, which bends the world with the global u_BendParameters /
-- u_TwistPosition.  The game world sets them while it exists; a character picked in the shop makes the game rebuild its
-- world, and from then on the newly selected character's weapon was pulled away from its hand.  The shop has no
-- bend: give the weapons their own (neutral) values, which take precedence over the global ones.
overrides.ShopPrinceWeapon = function(def)
    def.GetWorldPosition = function(...) return __Edge_WorldPosition(...) end   -- the sword trails (01_edge_anim.lua)
    local function no_bend(self)
        self:SetShaderParameter("u_BendParameters", Vector4(1, 1, 0, 0))
        self:SetShaderParameter("u_TwistPosition", Vector4(0, 0, 1, 0))
    end
    after(def, "OnCreateAfterSubEntities", no_bend)
    after(def, "ChangeWeapon", no_bend)
    -- Elika's weapon is an effect (the orb), placed at <hand matrix> * <weapon bone>.  The game builds that from the
    -- weapon's TransformMatrix, which here reads back as its Position with the weapon's own Scale (0.17) and no
    -- rotation, not the hand matrix it was given (scale 0.01): the bone offset came out 17 times too large and the orb
    -- swung around far from the hand.  Place it from the matrix that was passed in.
    -- Developer aid (--log-anims): what the Prince asks of the weapon's animation (the weapon plays WeaponTrailing / WeaponJumpSlash / ... in step with his own)
    local orig_play = def.PlayAnimation
    if orig_play then
        def.PlayAnimation = function(self, name, ...)
            if rawget(_G, "__LogAnims") then
                local node = rawget(self, "CurrentNode")
                print(string.format("[WEAPON] PlayAnimation %s args=%s tick=%s node=%s", tostring(name), table.concat({ tostring((...)), tostring((select(2, ...))) }, ","), tostring(rawget(_G, "__AnimTick")), tostring(node and (rawget(node, "Animation") or rawget(node, "_Animation")))))
            end
            return orig_play(self, name, ...)
        end
    end
    -- Developer aid (--log-anims): a weapon held in the hand is checked against a fresh query of the hand bone (the game places it from the bone matrices it
    -- cached for the frame); a difference is logged with the Prince's state, to find what leaves the weapon off its hand
    after(def, "SetTransformMatrix", function(self, m)
        if not rawget(_G, "__LogAnims") then return end
        pcall(function()
            local p, bone, e = self.Parent, self.PrinceWpnAttachBone, type(m) == "table" and rawget(m, "_m")
            if not (p and bone and e and self.Visible and __Edge_WorldPosition) then return end
            local f = __Edge_WorldPosition(p, bone, Vector3_Zero)
            local d = math.sqrt((f.x - e[4]) ^ 2 + (f.y - e[8]) ^ 2 + (f.z - e[12]) ^ 2)
            -- (a line about every 1.5 s: where everything is, to compare a run in which the sword is off with one in which it is not)
            local n2 = (rawget(self, "_stateLogged") or 0) + 1
            rawset(self, "_stateLogged", n2)
            if n2 % 90 == 1 then
                local pt, wt = rawget(p, "_tmRender"), rawget(self, "_tmRender")
                local function v3(v) return v and string.format("(%.3f,%.3f,%.3f)", v.x, v.y, v.z) or "nil" end
                -- the clips that count in a pose: the leaves of an animation tree with their weights (a clip that keeps some weight pulls the pose towards it)
                local function leaves(root)
                    local out = {}
                    local function walk(n, w, d)
                        if type(n) ~= "table" or d > 6 then return end
                        local wt = (rawget(n, "_Weight") or 1.0) * w
                        local a = rawget(n, "_Animation")
                        if a then if wt > 0.001 then out[#out + 1] = string.format("%s:%.2f%s@%.2f", a:gsub("^[a-z]+_animclip_", ""), wt, rawget(n, "_State") == "Play" and "" or "(" .. tostring(rawget(n, "_State")) .. ")", rawget(n, "_AnimationTime") or 0) end
                        else for _, c in ipairs(rawget(n, "_Subnodes") or {}) do walk(c, wt, d + 1) end end
                    end
                    walk(root, 1.0, 0)
                    return table.concat(out, " ")
                end
                print(string.format("[WEAPON] clips: weapon[%s] prince[%s]", leaves(rawget(self, "_RootNode")), leaves(rawget(p, "_RootNode"))))
                local wr = rawget(self, "Weapon") and #self.Weapon
                print(string.format("[WEAPON] state: placed=(%.3f,%.3f,%.3f) fresh hand=%s prince pos=%s scale=%s tm=%s edge=%s/%s weaponTm=%s anim=%s",
                    e[4], e[8], e[12], v3(f), v3(p.Position), v3(p.Scale), pt and string.format("s(%.4f)", pt[5]) or "nil", tostring(rawget(p, "_EdgeId")), tostring(rawget(self, "_EdgeId")),
                    wt and string.format("s(%.4f) q(%.2f,%.2f,%.2f,%.2f)", wt[5], wt[1], wt[2], wt[3], wt[4]) or "nil", tostring(p.CurrentAnimation)))
            end
            if d > 0.03 then
                local n = (rawget(self, "_offLogged") or 0) + 1
                rawset(self, "_offLogged", n)
                if n <= 30 or n % 120 == 0 then
                    local cur = rawget(p, "CurrentState")
                    print(string.format("[WEAPON] off hand by %.3f (tick %s, #%d): placed=(%.3f,%.3f,%.3f) fresh=(%.3f,%.3f,%.3f) state=%s scale=%s ori=%s",
                        d, tostring(rawget(_G, "__AnimTick")), n, e[4], e[8], e[12], f.x, f.y, f.z, tostring(cur and (rawget(cur, "StateName") or cur.ClassName) or p.CurrentState),
                        tostring(p.Scale), tostring(p.Orientation)))
                end
            end
        end)
    end)
    after(def, "SetTransformMatrix", function(self, m)
        local att = self.WeaponAttachment
        if not (m and att and att.SetTransformMatrix) then return end
        local bone = self.WeaponAttachmentBone and self.WeaponAttachmentBone["Prince" .. tostring(self.PrinceIndex)]
        if bone then att:SetTransformMatrix(m * self:_GetTransform(bone)) end
    end)
end

