<p align="center">
  <img src="tools/data_patches/extracted_PoPRunner/Media/Graph/Common/BackGroundLogo.png" alt="Prince of Persia: Time Run Relooped" width="640">
</p>

# Prince of Persia: Time Run Relooped

**Prince of Persia: Time Run Relooped** is a native Windows and Android port of *Prince of Persia: Time Run*, Ubisoft's endless runner for iOS, built with C++20,
Lua 5.1, OpenGL and SDL2. The game itself is not included: you play it with your own copy.

**Get started:** [build it from source](SETUP.md), then give the launcher your `.ipa`. More: [what works](docs/STATUS.md), [soft mods](docs/MODS.md),
[Android](android/README.md), [logs and debugging](docs/LOGGING.md).

---

## Overview

Unlike running the game inside emulators or mobile compatibility layers, this project reimplements the Ubisoft **Spark2 Engine** runtime natively as a modern 64-bit Windows executable:

- **Clean C++20 Architecture**: Pure modern C++20 runtime reproducing Spark2's entity-component system, virtual filesystem, task scheduler, math libraries, and render pipeline.
- **Embedded Lua 5.1 Host**: Direct C-API integration with Lua 5.1.5 executing original game scripts, UI controllers, and runner mechanics.
- **Native 3D/2D OpenGL Renderer**: High-performance OpenGL 2.1+ rendering pipeline supporting Flash UI vector meshes, textured 3D character models (Prince, Dash, Shadow), dynamic environment section streaming, lighting, and camera frustum culling.
- **Virtual File System (VFS)**: Transparent path resolver mapping Spark2 virtual paths (`PoPRunner/`, `_Common/`, `_GeeaEngine/`, `__ClassSystem/`) directly into extracted game data packages.
- **Android**: the same code runs on Android (SDL2 + gl4es on OpenGL ES, signed APK built by `android/build.ps1`): touch swipes, its own first-run and settings screen, the intro video through the NDK's media codec. See [android/README.md](android/README.md).
- **Fill the window, soft mods**: the 3D scene and the always-visible HUD fill windows and phones of any shape (the menus keep their 9:16). Optional
  "soft mods" (all skins unlocked, small fixes) are switched in the launcher; the original's shop purchases and social features are removed. See
  [docs/MODS.md](docs/MODS.md).
- **Display & Controls**: windowed or fullscreen, VSync, and play with keyboard, game controller, mouse or touch ([Controls](#controls)).

---

## How this project works: a guided tour

This section explains the project from the ground up. You do not need to know any programming language to follow it; every technical word is
explained the first time it appears, and there is a [glossary](#glossary) at the end of the section.

### The one-minute version

*Prince of Persia: Time Run* was a phone game by Ubisoft. A game like it is made of two very different things:

1. **The game itself**: the rules, the menus, the levels, the 3D characters, the pictures, the music. For Time Run these are a few thousand files
   that Ubisoft made. The rules and menus are written as small programs called **scripts**, in a language called **Lua**.
2. **An engine**: a big program that knows how to *read* those files and *perform* them: draw the pictures on the screen, play the sounds, listen to your
   fingers or keyboard, and run the scripts. Ubisoft's engine is called **Spark2**, and the original only ran on iPhones.

Think of a theatre. The scripts are the play, the models and pictures are the sets and costumes, the sounds are the soundtrack. The engine is the theatre
building with its lights and stage crew. Ubisoft built one theatre, in Apple's town. **This project builds a second theatre**, for Windows and Android,
that can stage the very same play.

Two consequences are worth knowing right away:

* **The game itself is not included.** You bring your own copy of the game (an `.ipa` file, the file format of iPhone apps). A helper program, the
  *launcher*, unpacks it once into a folder. The repository holds the port: its code, the libraries it uses, and a few small things taken from or based
  on the game ([Credits & License](#credits--license)).
* **The game's own scripts are not rewritten.** They run exactly as Ubisoft shipped them. Where something has to behave differently on a PC, the port
  adds a small, separate *fix* on top (explained in [Fixing the game without rewriting it](#fixing-the-game-without-rewriting-it)).

### The big picture

```mermaid
flowchart TD
    ipa["Your own .ipa file<br/>Ubisoft's game, as it comes from the App Store"]
    data["game/data/<br/>scripts, 3D models, pictures, sounds, videos, shaders"]
    ipa -->|"unpacked once by TimeRun_Launcher.exe"| data
    data -->|"every file is found through the virtual file system"| host

    subgraph program["TimeRun_PC.exe: the program this repository builds"]
        host["<b>Lua host</b><br/>runs the game's scripts: rules, menus, levels"]
        services["<b>Engine services</b><br/>renderer, animation, particles, text, post effects,<br/>audio, video, input, saves"]
        host -->|"asks for things to be done"| services
        services -->|"reports what happened"| host
    end

    services --> out["A window on your screen and sound from your speakers<br/>Windows: SDL2 and OpenGL. Android: the same code, with touch"]
```

The program is written in **C++** (a language for programs that must be fast: games, browsers, operating systems). The game's scripts are in **Lua**
(a small language that is easy to embed inside another program). The two languages talk to each other all the time: the scripts decide *what* should
happen ("the Prince jumps"), and the C++ does the heavy lifting ("draw 40,000 triangles in the right place, 60 times a second").

### What happens when you press play

**1. Start-up** (once, `src/main.cpp`):
read your settings (`game/config.ini`), start the log file (`game/logs/timerun.log`), build the virtual file system, open a window, set up the graphics and the
sound, then start the Lua host.

**2. Booting the game** (`src/runtime/lua_host/`): the host creates a Lua interpreter, tells it about every "native" function the scripts may call
(see below), and runs a short *boot script* that loads the game's own entry point. From there the game's scripts build the menus, the home screen
with its 3D scene, and everything else.

**3. The loop** (60 times a second, until you quit). Every pass is one **frame**:

```mermaid
flowchart TD
    start["1. Start-up"] --> boot["2. Boot the game"] --> input

    subgraph frame["3. The loop: one pass is one frame"]
        input["Read keyboard, mouse, touch and controller"]
        tick["<b>Tick</b>: advance the game by 1/60 of a second<br/>the scripts run: the Prince moves, menus react, timers count down"]
        render["<b>Render</b>: draw what the scripts set up"]
        show["Show the picture, play the sounds due, write timings to the log"]
        input --> tick --> render --> show
        tick -.->|"fell behind: run up to two more ticks"| tick
        show --> input
    end

    show -->|"you quit"| quit["4. Save and shut down"]
```

The "tick" always advances the game by exactly the same small step, whatever the speed of your computer. That keeps the game's speed the same on a fast
PC and on a slow phone: if a frame takes too long, the program simply runs a second tick (up to three) to catch up.

**4. Quitting:** the save file (`saves/profile.lua`) is written, and everything is shut down.

### The scripts, the "natives", and why there are two worlds

The game's scripts describe the game as a collection of **entities**: things that exist in the game world or on a menu screen. The Prince is an entity; a coin
is an entity; a button is an entity; a camera is an entity. Every entity belongs to a **class** (its kind: `Prince`, `Coin`, `UI_Hud_NewRewindBar`...),
and classes build on each other (a bird barrier is a kind of obstacle). All of this is described in Lua.

But a script cannot draw a triangle or play a sound by itself. For that, the original engine had **native** parts, written in the phone's own
language, which the scripts call by name. This project has to supply every one of them. The list is long; when the game's script says "play this sound",
a C++ function with the matching name does it. Open `src/runtime/lua_host/` and you will see functions such as `lua_Geom_Bounds` ("tell me how big this
3D model is") or `lua_Host_GetTouchEvents` ("where did the player touch the screen?"): each one is a service the scripts can ask for.

```mermaid
sequenceDiagram
    participant Script as Game script (Lua)
    participant Native as Native function (C++)
    participant Device as Screen, speakers, input
    Script->>Native: Host_GetTouchEvents()
    Native->>Device: read the input of this frame
    Device-->>Native: a swipe to the left
    Native-->>Script: the touch events
    Note over Script: the script decides that the Prince changes lane
```

Some of the engine's own services are small enough that they are themselves written in Lua. Those scripts are ordinary `.lua` files in `assets/scripts/`
(`math/`, `bridge/`, `boot/`, `physics/`, `edge_anim/` and the class `overrides/`): pieces of the engine that were easiest to write in the scripts' own language.
The build compiles them into the program (`cmake/embed_lua_scripts.cmake`), and the program hands them to the Lua interpreter at start-up. The files of one folder run
as one unit, in file name order. A Lua error in the log carries the file and line: `engine/overrides:1234: ... [overrides/04_unlock_skins.lua:57]`. To edit a script
without rebuilding, turn the developer diagnostics on and set `TIMERUN_SCRIPTS` to the full path of `assets/scripts` (`docs/LOGGING.md`).

### Fixing the game without rewriting it

Most of Ubisoft's scripts are shipped as *bytecode* (a compiled form that computers read but people cannot), and the port deliberately never edits those.
When something needs to change, there are three tools, from gentlest to strongest:

| Tool | What it does | Where |
| :--- | :--- | :--- |
| **Class overrides** | While the game defines a class (for example "the character shop page"), the port gets a chance to adjust the definition before the game sees it: wrap a method, add a step after it, swallow a call that cannot work on a PC. This is how most of the port's fixes and the *soft mods* are done. | `assets/scripts/overrides/` (explained in the header of `00_index.lua`) |
| **Data patches** | Small differences (like a patch for a text document) applied to the few text-form scripts and module lists of the game right after you unpack your `.ipa`. | `tools/data_patches/` |
| **Native stand-ins** | When the original engine's native part is missing, a C++ or Lua replacement behaves like it. | `src/runtime/` |

### Where the files come from: the virtual file system

The game's scripts ask for files by name, such as `PoPRunner/Media/...` or `__ClassSystem/EntryPoints`, as if the game still lived inside the iPhone app.
The **virtual file system** (`src/vfs/vfs.cpp`) is the translator: at start-up it reads the folders under `game/data/` once and builds a table "this
virtual name is that real file". It looks in several folders in a fixed order, and the first one that has the file wins:

```mermaid
flowchart LR
    ask["A script asks for<br/>PoPRunner/Media/..."] --> skins
    skins["1. Custom skins mod folder<br/><i>only if the mod is on</i>"] -->|"not there"| over
    over["2. CosmosOverrides<br/><i>the game's override scripts</i>"] -->|"not there"| pop
    pop["3. extracted_PoPRunner<br/><i>the game's main package</i>"] -->|"not there"| loose
    loose["4. Loose project files"] -->|"not there"| engine["5. extracted_Spark2Engine<br/><i>the engine's files</i>"]
```

All of these are folders under `game/data/`; the mod's is `game/data/mods/custom_skins/` (see [Mods](#mods-and-the-skin-tool)). Because the first match
wins, a mod can replace a texture or a 3D model without touching a single original file, and removing the mod folder restores the original.

### Drawing: what the renderer does in one frame

The scripts never draw anything. They only keep the scene up to date: where each model is, which cameras exist, which menu pieces are visible. The
**renderer** (`src/render/renderer/`) then, once per frame:

```mermaid
flowchart LR
    gather["<b>Gather</b><br/>cameras and the models<br/>they can see"] --> sort["<b>Sort</b><br/>into drawing order"] --> world["<b>3D world</b><br/>models, particles,<br/>shadows"] --> post["<b>Post effects</b><br/>colour grading, bloom,<br/>blur, light rays"] --> menus["<b>2D menus</b><br/>drawn on top"]
```

1. **Gathers**: asks every camera entity what it can see, and for each visible model reads its position, its pictures (**textures**), its look (the
   **material**, which names a **shader**) and its pose. Menus are made of flat shapes cut out of the original Flash artwork; they go through the same process.
2. **Sorts** them into the order they have to be drawn in.
3. **Draws** the 3D world with **OpenGL**, the standard way of asking a graphics card to draw. The port uses the game's *own* shaders (the small programs that
   run on the graphics card and decide how light, fog and colour look), translated slightly so that desktop cards accept them.
4. **Post effects** (`postfx.cpp`): the finished 3D picture gets colour grading, a glow around bright areas (bloom) and the other screen-wide effects of the
   original. The menus are then drawn on top, unaffected.

The renderer is also where the **screen fit** lives (`renderer_screenfit.cpp`, explained in [docs/SCREEN_FIT.md](docs/SCREEN_FIT.md)): the game was made
for a tall phone screen, so when the window has another shape the 3D scene fills the window while the menus stay in a centred tall box and the
always-visible buttons are moved to the window's edges.

### Everything else the program does

| Job | What it is, in plain words | Where |
| :--- | :--- | :--- |
| **3D models** | The game's mesh files are read into lists of points and triangles that the graphics card can draw. | `render/geometry_manager.cpp` |
| **Textures** | Pictures wrapped around models. They come in phone formats (`.pvr`), so they are converted once and the result is cached on disk. | `render/texture_manager.cpp` |
| **Animation ("Edge")** | Characters have a *skeleton* (a tree of joints). An animation file says how each joint moves over time. The code decodes those files, blends several animations together and works out how the model's skin follows the joints. | `render/skeletal.cpp`, with the script side in `assets/scripts/edge_anim/01_edge_anim.lua` |
| **Particles** | Sparks, smoke, leaves: thousands of tiny pictures that move by simple rules. | `render/particles.cpp` |
| **Text** | The game's fonts are turned into pictures of letters, and each piece of text becomes a small model. | `render/freetype_stub.cpp` |
| **Physics** | A simple "do these boxes touch?" world that tells the game when the Prince hits a wall, lands on a floor or picks up a coin. | `assets/scripts/physics/01_physics.lua` |
| **Audio** | Music and effects are decoded in the background and mixed together into one stream for the speakers. | `audio/audio.cpp` |
| **Video** | The intro movie is decoded by the operating system and shown as a picture that changes every frame. | `runtime/video_player.cpp` |
| **Input** | Keyboard, mouse and touch become the same "swipe left / jump" signals the phone game gets from your finger. | `main.cpp`, `runtime/input_manager.cpp` |
| **Saves and settings** | Your progress is a small text file written safely (to a temporary file first, so a crash never corrupts it). Settings live in `config.ini`. | `runtime/save_store.cpp`, `config.cpp` |
| **The log** | Everything the program says is also written to `game/logs/timerun.log`, each line tagged with the frame number, so a problem report can say "it broke around frame 3000". | `log.cpp`, [docs/LOGGING.md](docs/LOGGING.md) |

### The launcher

`TimeRun_Launcher.exe` is a separate small program (built from `src/launcher/`) with two jobs: **unpack your `.ipa`** (decrypting and decompressing the files,
then applying the data patches) and **change settings** (resolution, controls, mods) in a window styled like the original 2008 game's launcher. On
Android the same extractor and a similar screen are built into the app itself.

### Mods and the skin tool

*Soft mods* are optional changes to the game: unlocking every character skin, showing where the parkour moves are, thinning the leaves on
slow phones, and more. They are switched on in the launcher (tab "Mods") or in `config.ini`, and never touch your save, so switching one off gives you your
real progress back (list: [docs/MODS.md](docs/MODS.md)).

One of them, **Custom skins**, lets you replace characters' 3D models and textures with your own. The files live under `game/data/mods/custom_skins/`, and
`tools/skin_tool/` creates them: it takes a character out of the game as ordinary files (`.obj` / `.glb` models and a `.png` texture), lets you edit them in
Blender or a paint program, and puts them back ([docs/SKIN_TOOL.md](docs/SKIN_TOOL.md)).

### Customising the game without writing code

You do not need to build anything to change these:

* **Settings in `game/config.ini`** (the launcher writes the same file): the window size, fullscreen, frame rate limit, anti-aliasing, render scale, the music and
  effects volume, the keys and the soft mods (`[Mods]`, one `0` / `1` line each). Close the game before editing it. The file is plain text in sections (`[Graphics]`, `[Keyboard]`, `[Gamepad]`, `[Mods]`, `[Debug]`, `[Audio]`);
  what each soft mod does is listed in [docs/MODS.md](docs/MODS.md).
* **Characters: model and texture.** `python tools/skin_tool/skin_tool.py export --char 4` writes the princess's model (`.obj`, or `.glb` with the skeleton) and
  texture (`.png`) to `skin_work/`; edit them in Blender and a paint program, `import` / `texture` puts them back, and `preview --work --watch` shows your files in a window
  that redraws when you save ([docs/SKIN_TOOL.md](docs/SKIN_TOOL.md)).
* **Replacement files.** With the **Custom skins** mod switched on, the game looks in `game/data/mods/custom_skins/` before it looks in its own files (the same
  folder layout as the game's `Media/`). A file you put there replaces the original one without touching it; delete the folder to get the original back.
  (This overlay is only read while that mod is on; the skin tool writes to it.)
* **Keys and the controller:** the launcher's Controls tab, or `[Keyboard]` and `[Gamepad]` in `config.ini` ([Controls](#controls)).

### Reading the code when you do not know C++

A few conventions explain most of what you will see:

* **`.cpp` files hold the work, `.h` files hold the promises.** A `.h` ("header") says which functions a part of the program offers to the rest, like a
  table of contents. The `.cpp` next to it holds the actual instructions. A name like `renderer_internal.h` is a promise only for the files of one subsystem.
* **Prefixes tell you what a function is for.** `Renderer_...` is something the renderer offers to the rest of the program. `LuaHost_...` is the Lua host.
  `lua_...` is a native function the *scripts* can call. `g_...` is state that lives for the whole run and is shared by the files of one part of the program:
  `g_render` (the window, the screen fit; `src/render/renderer/renderer_internal.h`), `g_lua` (the Lua state of the host; `src/runtime/lua_host/lua_host_internal.h`),
  `g_config` (the settings). `s_...` is a value that lives for the whole run but belongs to one file.
* **A big job is split across several files that work together.** The renderer is `renderer.cpp` plus `renderer_scene.cpp`, `renderer_readers.cpp` and so
  on; the first lines of each file say what it holds, and the first lines of `renderer.cpp` list the parts.
* **Comments start with `//`** in C++ and with `--` in Lua; the program ignores them.
* **Which language is where.** The game's own rules, menus and balance are the *original* scripts in `game/data/` (extracted from your `.ipa`; they are not part of
  this repository). The port's C++ (`src/`) is the engine they run on: the renderer, the audio, the file system, the Lua host. The port's own Lua is in `assets/scripts/`:
  the engine's globals and maths, and `assets/scripts/overrides/`, the fixes and mods that adjust the game's classes for the PC.
* **The program is built, not interpreted.** A *compiler* turns the C++ into `TimeRun_PC.exe` (`build.ps1`, see [SETUP.md](SETUP.md)); the Lua scripts, by
  contrast, are read by the running program.

### Where to look when you want to...

| You want to... | Start here |
| :--- | :--- |
| Understand the start-up or the main loop | `src/main.cpp` (the header lists the order) |
| Change how something is drawn | `src/render/renderer/renderer_scene.cpp` (what is drawn and when), `renderer_draw_glsl.cpp` (how one model is drawn) |
| Change how the menus fit on a screen | `src/render/renderer/renderer_screenfit.cpp`, [docs/SCREEN_FIT.md](docs/SCREEN_FIT.md) |
| Fix a game behaviour on PC | `assets/scripts/overrides/` (add or adjust an override; the index at the top of `00_index.lua` shows where things are) |
| Add or change a soft mod | [docs/MODS.md](docs/MODS.md) ("Adding one"), `src/config.h` |
| Change what a script can ask the program to do | `src/runtime/lua_host/` |
| Change how a sound is played, or the volumes | `src/audio/audio.cpp` (the channels `Music`, `Ambience`, `WorldSFX`, `PrinceSFX`; the launcher's sliders set the music and the effects) |
| Change a file path or what gets found first | `src/vfs/vfs.cpp` |
| Find out why a frame is slow or something broke | `game/logs/timerun.log`, [docs/LOGGING.md](docs/LOGGING.md) |
| Edit a character's model or texture | `tools/skin_tool/`, [docs/SKIN_TOOL.md](docs/SKIN_TOOL.md) |
| Change a game script that the port patches | `tools/README.md` ("Changing a game script") |

### Glossary

| Word | Meaning |
| :--- | :--- |
| **IPA** | The file format of an iPhone app (the App Store's download). A zip-like package. |
| **Engine** | The general program that runs games: reading files, drawing, sound, input. **Spark2** is Ubisoft's. |
| **Script / Lua** | A script is a small program run by a bigger one. Lua is the language of this game's scripts. |
| **Bytecode** | A script translated into a compact form for the computer. Fast to load, unreadable to people. |
| **Native** | Code written in the machine's own language (here C++), as opposed to scripts. |
| **Host** | The part of this program that runs the scripts and offers them native services. |
| **Entity / class** | An entity is one thing in the game (a coin, a button); its class is its kind. |
| **Frame / tick** | A frame is one picture. A tick is one small step of the game's rules (1/60 s). |
| **OpenGL** | The standard way for a program to ask a graphics card to draw. |
| **Shader** | A tiny program that runs on the graphics card and decides colours and lighting. |
| **Mesh / model** | A 3D shape: a list of points joined into triangles. |
| **Texture** | A picture wrapped onto a mesh. |
| **Skeleton / animation** | Joints that move; the model's skin follows them. |
| **VFS** | Virtual file system: the table that turns the game's file names into real files. |
| **Patch** | A small list of differences to apply to a file. |
| **Mod** | An optional change to the game. |
| **Compiler / build** | The program that turns the C++ source into the runnable `.exe`. |
| **Translation unit** | One `.cpp` file as the compiler sees it; the build compiles each separately and then joins them. |

---

## Repository layout

The repository holds the port and the libraries it uses. The game's files are extracted on your computer from your own `.ipa`, and
build results are generated; `.gitignore` leaves both out.

```
(project folder)
├── src/                      the port (C++20)
│   ├── main.cpp              game loop, start-up, command line options
│   ├── config.*, log.*       settings (config.ini) and the run log
│   ├── diagnostics.*         the switch for the developer diagnostics
│   ├── runtime/              video, saves, input, and:
│   │   ├── lua_host/         runs the game scripts and offers them the native functions
│   │   ├── spark2_bridge/    native side of the engine's global functions
│   │   └── lua_scripts.*     loads the Lua of assets/scripts
│   ├── render/               meshes, textures, text, animation, particles, post effects
│   │   └── renderer/         draws a frame; the screen fit
│   ├── audio/                the sound mixer
│   ├── math/                 registers the engine's vector, quaternion and matrix library
│   ├── vfs/                  virtual file system, CSV reader
│   └── launcher/             launcher / settings screen and the .ipa extractor
├── assets/scripts/           the port's own Lua: math, bridge, boot, physics, edge_anim, and overrides (fixes and mods)
├── cmake/                    build steps that put scripts, patches and pictures into the programs
├── android/                  the Android app (android/README.md)
├── tools/                    helper programs (tools/README.md), including data_patches/, which the build needs
├── third_party/              SDL2, Dear ImGui, Lua 5.1, miniz, stb, PVRTC decoder, minimp3
├── docs/                     one page per topic
│
│   Not in the repository (created on your computer):
├── game/                     the built programs, config.ini, saves/, logs/, and data/ (extracted from your .ipa)
└── build_app/                CMake build folder
```

---

## Launcher & Configurator (`TimeRun_Launcher.exe`)

The port includes a dedicated Persian Gold themed configuration utility:

- **1-Click IPA Asset Extractor**:
  - You give it your own `.ipa` (the original App Store file works; it does not have to be decrypted) (file dialog, drag and drop, or the command line); it does not search for one.
  - Self-contained: no Python, Java or other tools, and it only reads that IPA and writes into its own folder (`data/`, `app_icon.png`, `app_splash.png`).
  - Built-in GUI progress bar with real-time feedback unpacking `Spark2Engine.spa`, `PoPRunner.spa`, loose assets and media, then applying the port's patches.
  - Headless CLI extraction: `TimeRun_Launcher.exe --extract "path\to\com.ubisoft.poprunner.ipa"`.
  - Supports drag-and-drop of `.ipa` files directly onto `TimeRun_Launcher.exe`.
- **Graphics & Display**:
  - Borderless fullscreen by default (the desktop's size; windowed: 16:9, 1280x720, the widest shape the GUI is laid out for). Other window sizes (portrait, 4:3, 1080p ...) or a custom size can be chosen in the launcher.
  - Fullscreen Mode and Vertical Sync (VSync).
  - Target Framerate limiter (30, 60 FPS recommended, 120, 144, 240 FPS).
  - Anti-aliasing (MSAA) for the 3D scene: off, 2x, 4x (default) or 8x.
  - Render resolution: draws the 3D scene at 75% to 200% of the window size (above 100% is supersampling); menus are unaffected.
  - Fill the window: for windows that are taller or wider than the game's 9:16, the 3D scene fills the window (the width of the view stays the game's on tall windows). The menus keep their 9:16 shape in the middle, except the always-visible HUD (resource bar, the main menu's buttons, the in-run HUD), which is pinned to the window's top and bottom edges, and the dimming behind popups, which covers the whole window. Default on Android.
- **Controls tab**: the keys for jump, slide, left, right, rewind and pause, and the option to move the mouse cursor with a game controller, saved in `config.ini` (see *Controls* below). `W A S D` and the arrow keys always work as well.

---

## Controls

The keys and game controller buttons are the ones of `config.ini` (set in the launcher's Controls tab; the defaults are below). The game loop is in `src/main.cpp`, the bindings are read in `src/runtime/input_manager.cpp`. The mouse acts as a finger on the screen.

| Action | Keyboard (default) | Game controller (default) | Mouse / touch |
| :--- | :--- | :--- | :--- |
| **Switch lane left** | `A` / `Left Arrow` | D-Pad left | swipe left |
| **Switch lane right** | `D` / `Right Arrow` | D-Pad right | swipe right |
| **Jump / vault** | `W` / `Up Arrow` / `Space` | D-Pad up / `A` | swipe up |
| **Slide / roll** | `S` / `Down Arrow` / `Left Shift` | D-Pad down / `B` | swipe down |
| **Rewind time** | `R` | `X` | click / tap the rewind button on the screen |
| **Back** | `Escape` (`Shift+Escape` quits) | `Back` | the on-screen buttons |
| **Pause (during a run)** | `P` | `Start` | the pause button |
| **Fly (the carpet ride)** | hold the jump key (`Space`) | hold `A` | hold the screen |

During a run the keys drive the Prince natively (they call the same `OnSwipeUp/Down/Left/Right` handlers of the game's `ControllerListener` that touch swipes use, so there is no input lag). In menus keys become short touch swipes, e.g. `A`/`D` scroll the shop one character. On the quest map and in the upgrades, achievements and settings lists, up moves up and down moves down.

The launcher's "Controls" tab changes the keys of the `[Keyboard]` section of `config.ini` (`KeyJump`, `KeySlide`, `KeyLeft`, `KeyRight`, `KeyRewind`, `KeyPause`); the game controller buttons are the `[Gamepad]` entries (`PadJump`, `PadSlide` ...), edited by hand. `W A S D` and the arrow keys stay active next to a rebound key. The first game controller found is used (also one plugged in later). The rewind key presses the rewind button of the HUD (what it does is the game's own: nothing when the rewind is not available, the revive page while it is cooling down).

**Controller as a mouse (Windows, off by default):** with **Right stick moves the mouse cursor** ticked in the Controls tab, the right stick moves the cursor and the right trigger is the left mouse button, so the on-screen buttons can be used without a mouse; hold the trigger and move the stick to drag a list. The tab also chooses the left trigger instead and sets the cursor speed (`RightStickMouse`, `MouseClickTrigger = Right` or `Left`, and `MouseSpeed` in percent under `[Gamepad]`). The left stick is not read.

---

## Current status

The game is playable on Windows and Android: menus, shop, quest runs, the 3D scenes, animation and sound. The physics is a simplified replacement of the
original engine, there are no online features or purchases, and the game controller's left stick is not used. Details: [docs/STATUS.md](docs/STATUS.md).

## Developer / Debug Options

Command line options of `TimeRun_PC.exe`, all optional. Further debugging switches: [docs/LOGGING.md](docs/LOGGING.md).

| Flag | Effect |
| :--- | :--- |
| `--frames N` | Exit cleanly after `N` frames (a screenshot is written to `screenshot_test.bmp`). |
| `--shot-at N` `--shot-name f.bmp` | Also save a screenshot at frame `N`. |
| `--back-at N`, `--tap-at N` `--tap-x X --tap-y Y` | Simulate the Back key / a screen tap. |
| `--taps f:x:y,f:x:y,...` | Several simulated taps (frame, x and y in 0..1 from the top-left), e.g. to walk through the rewind prompt and the game-over screens. |
| `--open-shop-at N`, `--boot-game-at N` | Open the shop / start a run at frame `N`. |
| `--exec-at N` `--exec-file f.lua` `--exec-count M` | Run a Lua file inside the game state at frame `N`. |
| `--force-intro` | Play the first-run intro video (`intro_cine_low.mp4`, Media Foundation, with audio) and the tutorial run that follows it, as on a fresh install. |
| `--shots a,b,c` | Save `shot_<frame>.bmp` screenshots at those frames. |
| `--perf` | Benchmark mode: fixed 1/30 s steps, no frame cap/vsync, prints `[PERF-SUMMARY]` (avg Lua tick / render / CPU ms per frame) and `[RPROF]` render phase timings. |
| `--keys f:k,f:k` | Scripted input: key `a`/`d` (lane left/right), `w` (jump), `s` (slide) at frame `f`. |
| `--hide-mesh a,b,...` | Skip meshes whose name / entity id / texture / class contains an entry. `@ortho` hides every GUI camera. |
| `--no-postfx` | Skip the colour-grading / bloom post pass over the 3D scene. |
| `--no-particles` | Do not draw Spartikles particle emitters. |
| `--no-shaders` | Fall back to the fixed-function pipeline for 3D meshes. |
| `--no-save` | Do not read or write the profile: in-memory save with development defaults (intro and tutorial skipped). Use this for repeatable headless test runs. |
| `--save-file path` | Use another profile file (default `saves/profile.lua`, created next to the game). |
| `--no-audio` | Do not open an audio device. Sounds still run on a virtual clock, so scripts polling emitter `State` behave the same (headless runs). |
| `--diagnostics` | Turn the developer diagnostics on in a release build. Without them, `--verbose`, `--log-anims`, `--audio-log`, `--perf`, `--scan-*` and the `TIMERUN_*` variables are ignored (the launcher has a checkbox too). |
| `--verbose` | Per-asset log chatter (every texture, mesh, skeleton, font loaded); see `docs/LOGGING.md`. |
| `--log-anims` | Developer reports of the animations played and of the Prince's attack states and weapons (`[STATE]`, `[PH]` ... lines in the log). |
| `--window WxH` | Run in a window of that size (any shape, e.g. `--window 1080x2400` for a tall phone). |
| `--fit`, `--no-fit` | Force the screen fit on or off, whatever `config.ini` says (`docs/SCREEN_FIT.md`). |
| `--record out.mp4` | Render the menu scene wide, off screen, at a fixed 60 steps per second and pipe it to ffmpeg; with `--record-size WxH`, `--record-seconds N`, `--record-from F` (first frame written), `--record-zoom Z`, `--record-center X,Y` and `--ffmpeg path`. |
| `--scan-anims`, `--scan-geometry` | Check every animation / mesh in `data/` and list the ones that do not fit or have wrapped UVs (`docs/LOGGING.md`). |
| `--dev-keys` | Enter / F5 force-start the run. |
| `--no-enhancements` | Switch the Dahaka lightning fix (`DahakaLightningDepth`, `docs/MODS.md`) off for this run. |
| `--audio-log` | Print every sound event to stdout: `[AUDIO t=12.83] play #6 tension_0gameplay ch=Music vol=0.90 ... loop=1` (also `stop`, `pause`, `resume`, `end`). Unresolved sound names are always reported on stderr. |

Audio lives in `src/audio/` (SDL2 device + software mixer; Ogg via `third_party/stb/stb_vorbis.c`, MP3 via Media Foundation, decoded on a worker thread and cached). The `NativeGeeaSoundManager` / `NativePakGeeaSound*` stubs in the host's boot script (`assets/scripts/boot/02_native_stubs.lua`) forward to it through `__Audio_*`, so music, ambience and SFX are triggered by the original `PoPSoundManager` scripts. Sound names resolve by file name (no path/extension) over `Media/**/AUDIO`; 3D emitters use simple distance attenuation and pan.

Progress is saved to `saves/profile.lua` (a previous copy is kept as `profile.lua.bak`; an unreadable profile is moved to `profile.lua.corrupt`). A fresh profile plays the intro video and tutorial like the iOS game; delete the file to start over.

Optional changes ("soft mods", including the fix for Dahaka's fingers in front of the home screen lightning) are listed in `docs/MODS.md`; each is logged as `[MOD] ...` at start-up and can be switched off in the launcher or in `config.ini`.

Engine scripts that had to be patched are kept in `tools/data_patches/` and re-applied by the launcher after every extraction (they are compiled into `TimeRun_Launcher.exe`). The game's compiled scripts are not decompiled: the engine runs them from their original bytecode, and the PC-specific changes to those classes live in `assets/scripts/overrides/`.

---

## Building from Source

```mermaid
flowchart LR
    source["This repository"] -->|"build.ps1"| exes["TimeRun_Launcher.exe<br/>TimeRun_PC.exe"]
    tools["GCC, CMake, Ninja"] --> exes
    ipa["Your .ipa"] -->|"launcher: Extract Game Assets"| data["game/data/"]
    exes --> play["Play"]
    data --> play
```

See [SETUP.md](SETUP.md) for toolchain prerequisites and step-by-step build instructions. Build scripts use optimized Release mode by default; pass `-debug` to `build.ps1` or `build.bat` for development diagnostics.

---

## Credits & License

This project's source code and custom tooling are licensed under the GNU General Public License v3.0 (GPL-3.0). See [LICENSE](LICENSE) for the full license text.

### Legal Notice & Non-Affiliation Disclaimer

*Prince of Persia* and *Prince of Persia: Time Run* are trademarks of their owners (Ubisoft Entertainment and Jordan Mechner).

This project is an unofficial, non-commercial open-source fan preservation and compatibility project created for educational, research, and archival
purposes. It is not affiliated with, endorsed by, sponsored by, or supported by Ubisoft Entertainment or Jordan Mechner.

The game itself (models, textures, audio, video, level data, scripts and program) is not distributed here: users must supply their own legally acquired copy.
The repository does contain a few things that come from the game or are based on it: the logo, the icons and launcher pictures made from its artwork, and
small patches to some of its text scripts (`tools/data_patches/`). They remain the property of their owners and are not covered by the license above.

### Acknowledgments & Dependencies

* [SDL2](https://libsdl.org): window, audio and input (zlib).
* [Lua 5.1](https://www.lua.org): the scripting language of the game (MIT).
* [Dear ImGui](https://github.com/ocornut/imgui): the launcher's interface, by Omar Cornut and contributors (MIT).
* [miniz](https://github.com/richgel999/miniz): zip and deflate (MIT).
* [stb](https://github.com/nothings/stb): image, font and Ogg Vorbis decoding, by Sean Barrett and contributors (public domain / MIT).
* [minimp3](https://github.com/lieff/minimp3): MP3 decoding (CC0).
* [PowerVR SDK](https://github.com/powervr-graphics/Native_SDK): the PVRTC texture decompressor, by Imagination Technologies (MIT).
* [gl4es](https://github.com/ptitSeb/gl4es): OpenGL on OpenGL ES, used by the Android build (MIT).
