# The log and the debugging switches

## Where the log is

Every run writes `game/logs/timerun.log` (on Android: `files/logs/timerun.log` in the app's folder; the app's settings screen can share it). The logs of the
nine runs before are kept as `timerun_YYYYMMDD_HHMMSS.log`.

The log holds everything the program and the game scripts print. Each line starts with the frame number, `f1234 `, and error output is marked `f1234 !`, so
searching for ` !` lists the errors. **Attach this file to a bug report.**

## What is always in it

| Lines | Meaning |
| :--- | :--- |
| `[LOG]`, `[RENDER]` | arguments, working folder, graphics card and driver, settings |
| `[MOD]` | the soft mods that are on |
| `[LUA_ERR]`, `[LUA] ... Error`, `[TEX] missing texture` | script errors, scripts or assets that could not be loaded (each reported once or a few times) |
| `[PERF]` | every 300 frames: frame rate, frame times (average, median, 95th and 99th percentile, worst), time in the scripts (`lua`), in the renderer (`render`: `gather`, `3D`, `gui`, `particles`, `postfx`) and waiting for the display (`swap`), mesh counts, Lua memory, the page on screen; `SLOW` marks a poor window |
| `[HITCH]` | a frame over 60 ms, with how its time was spent and what was loaded in it (the first 120; frames over 150 ms up to 300) |
| `[SLOW]` | a single asset that took long to load |
| `[REWIND]`, `[PERFTRACE]` | after the Prince is hit or the rewind is used, the next 240 frames are timed one by one |
| `[LUAPROF]` | which script functions the time goes to. Written when `LuaProfile = 1` (section `[Android]` of `config.ini`, or the phone's settings screen) every 2400 frames, and by itself after a stretch under 40 fps |
| `[HIT]`, `[STATE]`, `[FALL]` and similar | notable events in a run (collisions, state changes, falls) |
| `[SUMMARY]` | at exit: frames, hitches, worst frame, error lines, memory, what was loaded, and how often repeated messages were hidden |

The messages about `CreateRenderTargetTexture` and `CreateDepthStencilBuffer` not being implemented are expected: post effects are done natively.

## Developer diagnostics

The extra debugging output and switches below are **off in a normal (release) build**.

| How to turn them on | |
| :--- | :--- |
| Debug build (`.\build.ps1 -debug`) | always on |
| Launcher | the **Developer diagnostics** checkbox (`Diagnostics = 1` under `[Debug]` in `config.ini`) |
| Command line | `--diagnostics` (on Android: a line in `files/args.txt`) |
| Environment | `TIMERUN_DIAGNOSTICS=1` |

The log then says `[DIAG] developer diagnostics are on`. Without them, the options and environment variables of this section are ignored.
Switches are environment variables or command line options; on Android write them into `files/args.txt` (`TIMERUN_X=1` words set variables).

### General

| Switch | Effect |
| :--- | :--- |
| `--verbose`, `TIMERUN_VERBOSE=1` | a line for every texture, mesh, skeleton, font, module and data file loaded |
| `--log-anims` | the animations played, and the Prince's attack states and weapons |
| `--audio-log` | every sound event |
| `--perf` | benchmark mode: fixed time steps, no frame cap, a timing summary at exit |
| `TIMERUN_FRAMESTATS=1` | every 120 frames: script time, render time and real time per frame. A real time far above the other two means waiting for the graphics card or the display |
| `TIMERUN_HITCH_MS=<ms>` | another threshold for `[HITCH]` lines (default 60), with more of them |

### Scripts

| Switch | Effect |
| :--- | :--- |
| `TIMERUN_SCRIPTS=<path of assets/scripts>` | read the port's Lua from that folder instead of the copy built into the program: edit a script and restart, no rebuild |
| `TIMERUN_DUMP_SCRIPTS=<folder>` | write each script module as the program runs it |
| `TIMERUN_LOG_STUBS=1` or `calls` | engine methods without a real implementation ([tools/README.md](../tools/README.md)) |
| `TIMERUN_PHASES=1` | timing of the steps of selected script operations |

An error in one of the port's scripts is logged with its file and line: `engine/overrides:1234: ... [overrides/04_unlock_skins.lua:57]`.

For profiling by hand, a script run with `--exec-file` can call `__LuaProfStart()` and later `__LuaProfStop(40)` (the log gets the 40 most expensive
functions), `__NowMs()` is a millisecond clock, and setting the global `__ShotRequest = "name.bmp"` saves a screenshot of that frame.

### Rendering

| Switch | Effect |
| :--- | :--- |
| `TIMERUN_LIST_MESHES=1` | every mesh drawn in 3D, once: class, texture, shader, UV range |
| `TIMERUN_DUMP_UV=<mesh>` (with the one above) | UV ranges of that mesh |
| `TIMERUN_LIST_NOMAT=1` | meshes drawn without a material |
| `TIMERUN_LIST_BEND=1` | which shaders of world meshes support the level's bend and twist |
| `TIMERUN_LIST_UNBENT=1` | meshes and particles in 3D scenes that no game shader bends |
| `TIMERUN_LIST_CAMS=1` | each 3D camera, once |
| `TIMERUN_LIST_LAYERS=1` | the parts of every 2D layer |
| `TIMERUN_LIST_HUD=1` | the HUD meshes with their positions |
| `TIMERUN_LIST_HUDFX=1` | HUD particle effects: where the game puts them and where the screen fit draws them |
| `TIMERUN_LIST_PARTICLES=1` | particle presets of cameras that enlarge a swirl |
| `DBG_PARTICLES=1`, `DBG_PARTICLES_NODEPTH=1` | particle samples (with `--verbose`); particles without depth testing |
| `TIMERUN_LOG_UNIFORMS=1` | shader parameters |
| `TIMERUN_WEAPON_MARKERS=1` | crosses at the points a weapon is placed from: green = hand, red = weapon origin, blue = blade root, white = Prince |
| `TIMERUN_LOG_SKIN=1` | how far the drawn hand is from its joint |
| `TIMERUN_LOG_WINDOW=1` | window events |

### Checking and switching off optimisations

| Switch | Effect |
| :--- | :--- |
| `TIMERUN_NOCULL=1` | draw both sides of every mesh |
| `TIMERUN_NO_BEHIND_CULL=1` | also draw what is behind the camera |
| `TIMERUN_NO_PHYS_CULL=1` | test every collider on every tick |
| `TIMERUN_NO_NEGCACHE=1` | look up missing mesh properties every time |
| `TIMERUN_GATHER_VERIFY=1` (with `--perf`) | compare the fast reading of mesh properties with the direct one |
| `TIMERUN_CURVE_VERIFY=1` | compare the native particle curves with the script ones |
| `TIMERUN_GC_PAUSE=<percent>` | the pause of Lua's garbage collector |
| `TIMERUN_ADAPT_OFFSET=<ms>` | pretend frames cost this much more (tests `AdaptiveParticles`) |
| `TIMERUN_TAP_HOLD=<frames>` | hold scripted taps this long (default 2), like a real click |

### Checking game data

| Option | Effect |
| :--- | :--- |
| `--scan-anims` | decode every animation on its skeleton and list the ones that do not fit |
| `--scan-geometry` | load every mesh and list those with wrapped texture coordinates |

Other command line options (scripted input, screenshots, window size ...) are listed in the [README](../README.md#developer--debug-options).
