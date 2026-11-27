# Soft mods

Soft mods are optional changes to the game. Switch them on or off in the launcher (**Mods**) or in `config.ini` (section `[Mods]`, `1` = on, `0` = off).
Each one that is on writes a `[MOD] ...` line to the log at start-up.

A soft mod changes only what the running game does and shows. It does not rewrite your save, so switching it off gives you your real progress back
(the one exception is noted under *Removed shop and social features*). The game's own files are not modified.

| Setting | Default | In short |
| :--- | :--- | :--- |
| [`UnlockAllSkins`](#unlockallskins) | on | every character skin and weapon is available |
| [`QuestSweetSpotRings`](#questsweetspotrings) | on | quest runs show where the parkour moves are |
| [`DahakaLightningDepth`](#dahakalightningdepth) | on | home screen: the lightning comes out of Dahaka's hand |
| [`CarpetFollowsFeet`](#carpetfollowsfeet) | on | carpet ride: the carpet stays under the rider's feet |
| [`AdaptiveParticles`](#adaptiveparticles) | on | fewer leaves and sparks when the device is too slow |
| [`CustomSkins`](#customskins) | off | your own character models and textures |

---

## UnlockAllSkins

Every character skin and every weapon in the shop is yours from the start, with no level or friend-invite lock.

The achievement for owning weapons is normally given when a weapon is bought, so with this mod it shows as completed with its reward already collected.

Code: `unlock_all_skins` in `assets/scripts/overrides/04_unlock_skins.lua` and `05_popups_weekly.lua`.

## QuestSweetSpotRings

Some barriers thrown by the vortex can be passed with a stylish parkour move (its own animation, camera and slow motion) if you jump or slide at the right
spot. The endless run marks that spot with a ring on the ground; the original game shows no ring in quests, although every lane the barrier lists works there.

With the mod, quests show the rings too. When the move is made, the ring of that lane turns green and the others go out. Only what is drawn changes: the
swipes and lanes that trigger the move are the game's own.

Code: `overrides.ParkourSweetSpot` in `assets/scripts/overrides/10_main_quest_map.lua`.

## DahakaLightningDepth

On the home screen, the lightning between Dahaka's hands is a single flat picture that sits in front of him and does not move with him. The mod puts the end
at his right hand (left on screen) behind his fingers and moves it along with the hand every frame.

The command line option `--no-enhancements` switches this mod off for one run.

Code: `depth_push` in `src/render/particles.cpp`; the position of the hand comes from `__DahakaPalm` in `assets/scripts/overrides/11_run_effects.lua`.

## CarpetFollowsFeet

On the cave carpet ride, the rider's animation and the carpet's do not quite match: the feet float above the cloth or sink into it. The mod raises or lowers
the carpet so that the lower foot rests on it (by at most 30 cm). The rider, the collisions and the camera are not affected.

Code: `__CarpetFollowFeet` in `assets/scripts/overrides/11_run_effects.lua`.

## AdaptiveParticles

Some places have thousands of ambient particles (blowing leaves, embers), which is too much for slower phones. While a run needs more than about 15 ms of
processor time per frame, the game spawns fewer of them (down to a third) and brings them back when there is room. Effects that tell you something (pick-ups,
hits) are never reduced. A fast device notices no difference.

Code: `__ParticleScale`, set in `src/main.cpp` and read in `assets/scripts/overrides/11_run_effects.lua`.

## CustomSkins

Uses your own character models and textures instead of the game's.

**The mod does nothing until there are files** in `game/data/mods/custom_skins/Media/`. While it is on, a file there is used instead of the game file with the
same path under `Media/`; delete the folder or switch the mod off to get the originals back.

The [skin tool](SKIN_TOOL.md) writes this folder for you: it exports a character's model and texture, and imports your edited versions. You can also place
replacement files there by hand.

---

## Removed shop and social features (always on)

The port has no online services and sells nothing, so these changes are part of it and cannot be switched off:

* **Energy** is gone: runs never use it up, and its display, refill button and "upgrade your energy" popup are removed.
* **Buying gems or orbs** with money is replaced by an exchange: orbs for gems and gems for orbs, at 175 orbs per gem.
* **Weapons that gave energy** give something else: the Cleric's staff becomes the *Staff of Time* (rewind refill), the Magus' cleaver the
  *Cleaver of Eternal Glory* (+2000 score) and the Forest Spirit's spear the *Spear of Fortune* (+15 gems).
* **Friends:** the Rogue, normally unlocked by inviting friends, is bought for 500 gems.
* **Social features** are removed from the menus: share, invite and connect buttons, leaderboards, messages, and the related settings. The one-time reward for
  connecting an account (+50 gems) is paid once; this is the only thing the port adds to your save.
* The Endless Run, pause and result popups keep only the score, the multiplier and the buttons to play.

Code: mainly `assets/scripts/overrides/` (`07_remove_social.lua`, `08_menus_endless.lua`, `09_shop_upgrades.lua`).

---

## Adding a mod

1. Add `bool mod_<name>` to `GameConfig` (`src/config.h`), its default in `reset_to_defaults`, and its key in `load` and `save` (`src/config.cpp`, `[Mods]`).
2. Pass it to Lua as a global in `LuaHost_BootGame` (`src/runtime/lua_host/lua_host.cpp`) and test that global in a class override
   (`assets/scripts/overrides/`).
3. Add its `[MOD]` start-up line in `src/main.cpp`, a checkbox in both launchers (`src/launcher/launcher_main.cpp`, `android_launcher.cpp`), and describe it here.
