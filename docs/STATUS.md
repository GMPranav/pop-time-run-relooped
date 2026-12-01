# What works and what does not

## Platforms

* **Windows** (64-bit): the main target.
* **Android** (64-bit ARM): played through on one phone; see [android/README.md](../android/README.md).

## Working

* Menus, character and weapon shop, upgrades, daily bonus, fortune cards, game-over and quest result pages.
* Quest runs, including rewind, power-ups, ramps, jump pads, pits and the carpet ride.
* The 3D scenes, drawn with the game's own shaders (fog, lighting, world bending, weather presets), and the Prince's shadow.
* Skeletal animation (characters, Dahaka, animated props), particles, text, the intro video.
* Music, ambience and sound effects.
* Keyboard, mouse, touch and game controller input.

## Different from the original

| Area | State |
| :--- | :--- |
| **Physics** | The Motion physics engine is replaced by a small overlap world of axis-aligned boxes (`assets/scripts/physics/01_physics.lua`), with native ray and box tests against triangle meshes for ramps. Contact points and normals are approximations, and sphere shapes are treated as boxes. Rigid-body dynamics (velocity, forces, gravity) do not exist; the shipped game does not rely on them. |
| **Post effects** | Done natively (`src/render/postfx.cpp`) instead of by the game's Lua classes: colour grading, bloom, radial blur and god rays. Radial blur and god rays have not been compared with the original. |
| **Online features** | Ads, tracking, social and leaderboard services are inactive stand-ins, and their buttons are removed from the menus ([MODS.md](MODS.md)). |
| **In-app purchases** | None. The two currencies can be exchanged for each other instead. |

## Not done

* Running with the game controller's left stick (the D-pad and buttons work; on Windows the right stick can move the mouse cursor).

## Engine methods without a real implementation

The scripts call many native methods of the original engine. Those that matter are implemented; others answer with a neutral value and so fail silently.
To see which of them a part of the game uses, see *Finding missing engine methods* in [tools/README.md](../tools/README.md).
