# Building Prince of Persia: Time Run Relooped

From a fresh clone to a running game: install a compiler, build, point the launcher at your copy of the game.

The repository holds the port's source code and the libraries it needs (SDL2, Lua 5.1, Dear ImGui, miniz, stb ...). It does **not** hold the game:
you need your own copy of *Prince of Persia: Time Run* **v2.0.5** as an iOS app package (`.ipa`).

---

## What you need

| | |
| :--- | :--- |
| **System** | 64-bit Windows (developed on Windows 11) with a graphics driver that supports OpenGL 2.1 or newer. On the "N" editions of Windows, install the *Media Feature Pack* (the intro video and the MP3 music are decoded by Windows). |
| **Git** | to clone the repository |
| **Compiler and build tools** | a MinGW-w64 GCC (`g++`, `windres`), CMake 3.15 or newer, and Ninja. Tested with GCC 16.2.0 and CMake 4.4. MSVC and Clang are not set up. |
| **Disk space** | about 1 GB free: the build is small, the unpacked game data takes about 500 MB |
| **The game** | your own `.ipa` of v2.0.5 (needed to play, not to build) |

Python is not needed to build or play.

---

## 1. Get the source

```powershell
git clone https://github.com/GMPranav/pop-time-run-relooped time-run-relooped
```

```powershell
cd time-run-relooped
```

## 2. Set up the compiler

The easiest toolchain needs no installer: [w64devkit](https://github.com/skeeto/w64devkit/releases) (GCC), a portable
[CMake](https://cmake.org/download/) and [Ninja](https://github.com/ninja-build/ninja/releases). Unpack them anywhere, then let the build scripts find
them in **one** of these ways (they look in this order):

1. **Inside the project:** `tools\w64devkit\` and `tools\cmake\`, so that `tools\w64devkit\bin\g++.exe` and `tools\cmake\bin\cmake.exe` exist.
   Put `ninja.exe` in one of those `bin` folders, or on `PATH`. (Both folders are ignored by git.)
2. **A folder of your own**, shared between projects: it has `w64devkit\` and `cmake\` inside it, and the environment variable `CPP_DEPS_DIR` points to it:

   ```powershell
   setx CPP_DEPS_DIR "C:\dev\cpp-tools"
   ```

   (`setx` applies to terminals opened afterwards.)
3. **On `PATH`:** a MinGW-w64 GCC, CMake and Ninja you have installed already.

## 3. Build

In PowerShell, from the project folder:

```powershell
.\build.ps1
```

If PowerShell refuses to run scripts, use:

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

The result is in the `game\` folder: `TimeRun_PC.exe`, `TimeRun_Launcher.exe` and `SDL2.dll`.

| Command | What it does |
| :--- | :--- |
| `.\build.ps1` | optimised (release) build, the default |
| `.\build.ps1 -debug` | debug build: a console window, developer diagnostics always on ([docs/LOGGING.md](docs/LOGGING.md)) |
| `.\build.ps1 -clean` | deletes `build_app\` first |
| `.\build.bat`, `.\build.bat --debug` | the same from the Command Prompt |

To call CMake yourself, have the toolchain on `PATH`. Pass `-DENABLE_DEBUG=OFF` for a release build: without it CMake makes a debug build.

```powershell
cmake -B build_app -G Ninja -DCMAKE_BUILD_TYPE=Release -DENABLE_DEBUG=OFF
```

```powershell
cmake --build build_app
```

## 4. Unpack your copy of the game

Do this once. The `.ipa` can be anywhere, and the original App Store file works (it does not have to be decrypted). Choose one way:

* **In the launcher:** start it, click **Extract Game Assets** and choose your `.ipa`.

  ```powershell
  .\game\TimeRun_Launcher.exe
  ```

* **Drag and drop** the `.ipa` onto `game\TimeRun_Launcher.exe` (or onto its window).
* **From the command line**, with the **full path** of the file (the quotes inside the quotes keep a path with spaces together). The command waits until the
  extraction is done and prints `0` when it worked:

  ```powershell
  (Start-Process .\game\TimeRun_Launcher.exe -ArgumentList '--extract', '"C:\path\to\your game.ipa"' -Wait -PassThru).ExitCode
  ```

The data is unpacked into `game\data\`. The launcher also applies the port's changes to a few of the game's scripts (`tools/data_patches/`, compiled into the
launcher). It unpacks into `data.partial\` first and only then replaces `data\`, so a failed extraction leaves no half install.

## 5. Play

Start the game from the launcher, which also has the display, control, mod and sound settings, or directly:

```powershell
.\game\TimeRun_PC.exe
```

The first run plays the intro video and the tutorial. Everything the game writes stays in `game\`: settings in `config.ini`, your progress in
`saves\profile.lua`, the log in `logs\timerun.log`. The controls are listed in the [README](README.md#controls).

---

## Updating

```powershell
git pull
```

Then build again. If the update changed anything in `tools/data_patches/`, extract your `.ipa` again, because the patches are applied during extraction.

## When something goes wrong

| What you see | What to do |
| :--- | :--- |
| `cmake` (or `g++`, `ninja`) *is not recognized* | The scripts did not find the toolchain: check step 2. After `setx`, open a new terminal. |
| *running scripts is disabled on this system* | Use the `-ExecutionPolicy Bypass` line of step 3. |
| CMake complains about a compiler path that no longer exists | The project or the toolchain was moved: `.\build.ps1 -clean`. |
| *No space left on device* while compiling | The compiler writes temporary files to your `TEMP` folder (usually on `C:`): free some space there, or point `TEMP` and `TMP` to another drive. |
| *Permission denied* when the build copies the exe | Close the game and the launcher, then build again. |
| The game says its data has not been extracted | Do step 4. |
| *... is not in this IPA* | The file is another game or another version: v2.0.5 is needed. |

---

## Android (optional)

The same source builds an Android app (64-bit ARM, Android 8.0 or newer). You need, in addition to Git, CMake and Ninja:

* the Android SDK (platform 35, build-tools 35.0.0) and NDK r27c, with `ANDROID_HOME` pointing to the SDK folder;
* JDK 21, with `JAVA_HOME` pointing to it (or its `bin` folder on `PATH`);
* the sources of two libraries in `android\deps\`: [SDL 2.30.12](https://github.com/libsdl-org/SDL/releases/tag/release-2.30.12) as `android\deps\SDL2-2.30.12\`, and
  [gl4es](https://github.com/ptitSeb/gl4es) as `android\deps\gl4es\`.

To install on a phone you also need `adb`: the SDK's `platform-tools`, or `adb` on `PATH`. Build with:

```powershell
powershell -ExecutionPolicy Bypass -File .\android\build.ps1
```

The app is `android\build\TimeRun_Relooped.apk`, signed with a debug key unless you add a key of your own. Add `-install` to put it on a connected
phone. On its first start the app asks for your `.ipa`. Details: [android/README.md](android/README.md).

---

## For contributors

The model and texture editing tool ([docs/SKIN_TOOL.md](docs/SKIN_TOOL.md)) is optional and needs Python 3 with `numpy` and `Pillow`.

How the code is organised: [the guided tour in the README](README.md#how-this-project-works-a-guided-tour). How to change one of the game's own scripts:
[tools/README.md](tools/README.md).
