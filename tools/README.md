# tools/

Helper programs of the port.

| Path | Purpose |
| :--- | :--- |
| `data_patches/` | The port's changes to the game's text scripts: `*.patch` files are differences against the freshly extracted file, other files are written by the port (the module lists for PC) and copied as they are. The folder mirrors `game/data/`. It is **needed by the build**, which compiles it into the launcher. |
| `textpatch.py` | Creates the `.patch` files. |
| `skin_tool/` | Export and import character models and textures ([docs/SKIN_TOOL.md](../docs/SKIN_TOOL.md)). |
| `debug/` | Lua scripts to run inside the game with `--exec-file`. |
| `make_branding.py`, `make_launcher_art.py` | Create the icons and the launcher's pictures. |
| `legacy/` | Old one-off scripts, not used. |

## Changing one of the game's scripts

Edits made directly in `game/data/` are lost at the next extraction. To keep a change to a text script, turn it into a patch:

1. Get the unpatched file: set the environment variable `TIMERUN_NO_PATCHES=1`, run `TimeRun_Launcher.exe --extract <your .ipa>` from a copy of the
   launcher in an empty folder, and take the file from the `data/` it creates.
2. Edit your copy under `game/data/` and test it.
3. Create the patch:

   ```powershell
   python tools/textpatch.py make <unpatched file> game/data/<file> tools/data_patches/<file>.patch
   ```

4. Rebuild (the patches are part of the launcher) and commit the `.patch` file.

Most of the game's scripts are compiled (`compiled*.luac64`) and run unchanged. To change how one of those classes behaves, add a class override in
`assets/scripts/overrides/`; it is applied when the game defines the class (see `00_index.lua`).

## Finding missing engine methods

The game's scripts call methods of the original engine, which the port implements in C++ (`src/runtime/`) and in Lua (`assets/scripts/boot/`, `bridge/`,
`edge_anim/`). A method that is not implemented answers with a neutral value, so nothing reports an error; something just does not appear or move.
These switches (with the [developer diagnostics](../docs/LOGGING.md#developer-diagnostics) on) show such calls:

| Switch | Log output |
| :--- | :--- |
| `TIMERUN_LOG_STUBS=1` | `[STUBCALL] Class:Method`, once for each method answered without a real implementation |
| `TIMERUN_LOG_STUBS=calls` | the same, and at exit the number of calls of every method the port implements |

Play through the part of the game you are interested in, then look for methods whose result the game uses (usually those not starting with `On`).
