# Android build

The app is a single APK: SDL2's activity and `libmain.so`, which is the game. The renderer's desktop OpenGL calls run on OpenGL ES through gl4es. The game
data is not included: the app extracts it from the user's own `.ipa`.

## What you need

None of these are part of the repository.

* **Android SDK** (platform 35, build-tools 35.0.0) and **NDK r27c**, for example installed with Google's command line tools (`sdkmanager`). Set
  `ANDROID_HOME` (or `ANDROID_SDK_ROOT`) to the SDK folder; without either, `tools/android/sdk` is used. If the path contains spaces, which some of the
  SDK's tools cannot handle, the build script creates a link without spaces, `<drive>:\tr_android_sdk`.
* **JDK 21:** `JAVA_HOME` points to it, or its `bin` folder is on `PATH`.
* **CMake and Ninja**, found as for the desktop build ([SETUP.md](../SETUP.md)).
* **Library sources** in `android/deps/`: [SDL 2.30.12](https://github.com/libsdl-org/SDL/releases/tag/release-2.30.12) as `SDL2-2.30.12/` and
  [gl4es](https://github.com/ptitSeb/gl4es) as `gl4es/`. The build script makes a one-line change to gl4es that some PowerVR graphics drivers need.
* **adb**, only to install on a phone: from the SDK's `platform-tools`, or on `PATH`.

## Build and install

From the project folder:

```powershell
powershell -ExecutionPolicy Bypass -File .\android\build.ps1
```

| Option | Effect |
| :--- | :--- |
| `-install` | also install on the connected phone |
| `-clean` | start from an empty build folder |
| `-config Debug` | debug build of the native code |

The result is `android/build/TimeRun_Relooped.apk`. `android/run.sh <seconds>` (Git Bash) builds, installs, starts the app and collects a screenshot and the
log into `android/build/last`.

### Signing

If `android/release.keystore` and `android/release.properties` (containing `storePassword=...`; the key's alias is `timerun`) exist, the APK is signed with
that key, otherwise with a debug key. A phone only accepts an update signed with the same key as the installed app, so keep your key safe. Neither file is
stored in git.

## Using the app

On its first start the app asks for your `.ipa`, copies and extracts it, and restarts into the game.

To change settings later, long-press the app icon and choose **Settings** (or turn on *Show this screen at every start*). There you find the display options,
the [soft mods](../docs/MODS.md), the volumes, and tools to import the game file again, reset the save and manage the logs. *Save and play* writes
`files/config.ini` and restarts the game.

## For development

The app's folder on the phone is `/sdcard/Android/data/org.timerun.relooped/files`. Game data can be copied there instead of extracting it on the phone:

```powershell
adb shell mkdir -p /sdcard/Android/data/org.timerun.relooped/files
```

```powershell
adb push game/data /sdcard/Android/data/org.timerun.relooped/files/
```

In that folder, `args.txt` holds command line options (`--diagnostics --verbose ...`; words like `TIMERUN_X=1` set environment variables, see
[docs/LOGGING.md](../docs/LOGGING.md)), and `logs/timerun.log` is the log (also visible with `adb logcat -s TimeRun`).

## Tested devices and limitations

* Tested on a Motorola Moto G54 5G (PowerVR BXM-8-256), at about 55 to 60 frames per second. Other phones and graphics chips have not been tried.
* The game fills the screen and stays in portrait. It pauses in the background and resumes afterwards.
* On slower phones, lower the antialiasing (default 4x) or the render scale.
