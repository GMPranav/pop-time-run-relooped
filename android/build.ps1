# Builds the Android APK (arm64-v8a).
#
#   .\build.ps1             native build + Java + package + sign        -> android\build\TimeRun_Relooped.apk
#   .\build.ps1 -install    the same, then installs it on the connected phone with adb
#   .\build.ps1 -clean      throw the build folder away first
#   .\build.ps1 -config Debug   a debug build of the native code (default: Release)
#
# Needs the Android SDK / NDK (ANDROID_HOME, or tools\android\sdk; see android\README.md), a JDK (JAVA_HOME, or javac on PATH), the sources in
# android\deps and, for -install, adb (the SDK's platform-tools, or adb on PATH).
#
# Steps, in order:  1. find the SDK / NDK   2. put the tools on PATH   3. patch gl4es   4. native build (cmake)
#                   5. Java -> dex          6. resources              7. package the APK   8. sign it   9. install (optional)

param([switch]$install, [switch]$clean, [string]$config = "Release")
$ErrorActionPreference = "Continue"

$androidPlatform = "android-35"                                        # the SDK platform whose android.jar the Java code is compiled against

# ---- Folders ----
$root = Split-Path -Parent $MyInvocation.MyCommand.Path               # android\
$out  = "$root\build"                                                  # everything this script makes goes here

# Stops the whole script with the failing command's exit code (used after every external tool).
function Stop-OnError {
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}


# ======================================================================================================================
# 1. The SDK / NDK
# ======================================================================================================================

# The folder named by ANDROID_HOME (or ANDROID_SDK_ROOT), else tools\android\sdk next to the repository's other tools.
function Find-AndroidSdk {
    $sdk = $env:ANDROID_HOME
    if (-not $sdk) { $sdk = $env:ANDROID_SDK_ROOT }
    if (-not $sdk) { $sdk = Join-Path (Split-Path -Parent $root) "tools\android\sdk" }
    if (-not (Test-Path "$sdk\ndk")) {
        Write-Host "[ANDROID] no SDK / NDK in '$sdk': set ANDROID_HOME to the folder that has ndk\, build-tools\ and platforms\ (see android/README.md)"
        exit 1
    }
    return $sdk
}

# The SDK's .bat tools do not cope with spaces in paths.  When the SDK path has one, a junction without any
# (on the same drive as the SDK) stands in for it.  Returns the path to use.
function Get-SpaceFreeSdkPath($sdkReal) {
    if ($sdkReal -notmatch '\s') { return $sdkReal }

    $junction = (Split-Path -Qualifier $sdkReal) + "\tr_android_sdk"
    $existing = Get-Item $junction -Force -ErrorAction SilentlyContinue
    $pointsElsewhere = $existing -and $existing.LinkType -eq "Junction" -and ($existing.Target | Select-Object -First 1) -ne $sdkReal
    if ($pointsElsewhere) { $existing.Delete(); $existing = $null }
    if (-not $existing) { New-Item -ItemType Junction -Path $junction -Target $sdkReal | Out-Null }
    return $junction
}

# The JDK (javac, keytool; d8 and apksigner run on it): JAVA_HOME, else the one whose javac is on PATH.
function Find-Jdk {
    $jdk = $env:JAVA_HOME
    if (-not $jdk) {
        $javac = Get-Command javac -ErrorAction SilentlyContinue
        if ($javac) { $jdk = Split-Path -Parent (Split-Path -Parent $javac.Source) }
    }
    if (-not $jdk -or -not (Test-Path "$jdk\bin\javac.exe")) {
        Write-Host "[ANDROID] no JDK in '$jdk': set JAVA_HOME to a JDK 21 folder (the one with bin\javac.exe) or put its bin folder on PATH"
        exit 1
    }
    return $jdk
}

# adb, for -install: the SDK's platform-tools, else the one on PATH.
function Find-Adb($sdkFolder) {
    if (Test-Path "$sdkFolder\platform-tools\adb.exe") { return "$sdkFolder\platform-tools\adb.exe" }
    $onPath = Get-Command adb -ErrorAction SilentlyContinue
    if ($onPath) { return $onPath.Source }
    Write-Host "[ANDROID] adb not found: install the SDK's platform-tools (sdkmanager platform-tools) or put adb on PATH"
    exit 1
}

$sdk      = Get-SpaceFreeSdkPath (Find-AndroidSdk)
$javaHome = Find-Jdk
if ($install) { $adb = Find-Adb $sdk }                                                      # (looked up first: a missing adb stops before the build)
$ndk      = (Get-ChildItem "$sdk\ndk" | Select-Object -First 1).FullName                    # the NDK version that is installed
$bt       = (Get-ChildItem "$sdk\build-tools" | Select-Object -First 1).FullName            # d8, aapt2, zipalign, apksigner
$platform = "$sdk\platforms\$androidPlatform\android.jar"
$llvmBin  = "$ndk\toolchains\llvm\prebuilt\windows-x86_64"                                   # the NDK's clang tools and sysroot


# ======================================================================================================================
# 2. Tools on PATH: cmake and w64devkit (ninja) from the project's own tools\, then the folder named by CPP_DEPS_DIR, then PATH as it is
# ======================================================================================================================

$env:JAVA_HOME = $javaHome
$toolDirs = @()
foreach ($toolRoot in @((Join-Path (Split-Path -Parent $root) "tools"), $env:CPP_DEPS_DIR)) {
    if (-not $toolRoot) { continue }
    foreach ($sub in 'cmake', 'w64devkit') {
        if (Test-Path "$toolRoot\$sub\bin") { $toolDirs += "$toolRoot\$sub\bin" }
    }
}
$env:PATH = (($toolDirs + "$env:JAVA_HOME\bin") -join ';') + ';' + $env:PATH

if ($clean -and (Test-Path $out)) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Force "$out\lib\arm64-v8a" | Out-Null


# ======================================================================================================================
# 3. gl4es patch
#    gl4es splits a packed depth-stencil renderbuffer into two buffers on PowerVR (old GPUs); the driver of this phone wants the packed one
#    (and says so: "depth and stencil attachments ... do not refer to the same image"), which the Prince's shadow volumes need.
#    The sources of gl4es are not part of the repository: the one-line change is applied here, once.
# ======================================================================================================================

function Update-Gl4es {
    $file = "$root\deps\gl4es\src\gl\framebuffers.c"
    if (-not (Test-Path $file)) { return }
    $text = [System.IO.File]::ReadAllText($file)
    $before = "(hardext.depthstencil==0 || ((hardext.vendor&VEND_IMGTEC)==VEND_IMGTEC))"
    $after  = "(hardext.depthstencil==0)"
    if ($text.Contains($before)) {
        [System.IO.File]::WriteAllText($file, $text.Replace($before, $after))
        Write-Host "[ANDROID] gl4es: packed depth-stencil kept on PowerVR"
    }
}


# ======================================================================================================================
# 4. Native build: libmain.so (the game) and libSDL2.so, with cmake + ninja and the NDK's toolchain
# ======================================================================================================================

function Build-Native {
    Write-Host "[ANDROID] native build" -ForegroundColor Green
    cmake -S "$root" -B "$out\cmake" -G Ninja `
        "-DCMAKE_TOOLCHAIN_FILE=$ndk\build\cmake\android.toolchain.cmake" `
        -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 -DANDROID_STL=c++_shared `
        "-DCMAKE_BUILD_TYPE=$config"
    Stop-OnError
    cmake --build "$out\cmake" --target main SDL2
    Stop-OnError
}


# ======================================================================================================================
# 5. Java side: SDL's activity + ours, compiled with javac and turned into classes.dex by d8
# ======================================================================================================================

function Build-Dex {
    Write-Host "[ANDROID] packaging" -ForegroundColor Green

    $classes = "$out\classes"
    if (Test-Path $classes) { Remove-Item -Recurse -Force $classes }
    New-Item -ItemType Directory -Force $classes | Out-Null

    $sdlSources = Get-ChildItem "$root\deps\SDL2-2.30.12\android-project\app\src\main\java\org\libsdl\app\*.java" | ForEach-Object { $_.FullName }
    $ourSources = Get-ChildItem "$root\java" -Recurse -Filter *.java | ForEach-Object { $_.FullName }
    & "$env:JAVA_HOME\bin\javac.exe" -nowarn -source 8 -target 8 -classpath $platform -d $classes ($sdlSources + $ourSources) 2>&1 |
        Where-Object { $_ -notmatch "warning|^Note:" }
    Stop-OnError

    New-Item -ItemType Directory -Force "$out\dex" | Out-Null
    $classFiles = Get-ChildItem $classes -Recurse -Filter *.class | ForEach-Object { $_.FullName }
    & "$bt\d8.bat" --release --min-api 26 --lib $platform --output "$out\dex" $classFiles
    Stop-OnError
}


# ======================================================================================================================
# 6. Resources and manifest: aapt2 compiles res\ and links them with AndroidManifest.xml into base.apk (no code in it yet)
# ======================================================================================================================

function Build-Resources {
    & "$bt\aapt2.exe" compile --dir "$root\res" -o "$out\res.zip"
    Stop-OnError
    & "$bt\aapt2.exe" link -o "$out\base.apk" -I $platform --manifest "$root\AndroidManifest.xml" `
        --min-sdk-version 26 --target-sdk-version 34 -R "$out\res.zip" --auto-add-overlay
    Stop-OnError
}


# ======================================================================================================================
# 7. Package: base.apk + classes.dex + the three native libraries (stripped in a Release build), then zipalign
# ======================================================================================================================

function New-AlignedApk {
    $strip = "$llvmBin\bin\llvm-strip.exe"
    $libs = @(
        "$out\cmake\libmain.so",
        "$out\cmake\sdl2\libSDL2.so",
        "$llvmBin\sysroot\usr\lib\aarch64-linux-android\libc++_shared.so"
    )

    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $unsigned = "$out\unsigned.apk"
    Copy-Item "$out\base.apk" $unsigned -Force
    $zip = [System.IO.Compression.ZipFile]::Open($unsigned, "Update")
    [void][System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, "$out\dex\classes.dex", "classes.dex")
    foreach ($lib in $libs) {
        $name = Split-Path -Leaf $lib
        $copy = "$out\lib\arm64-v8a\$name"
        Copy-Item $lib $copy -Force
        if ($config -eq "Release") { & $strip --strip-unneeded $copy }
        [void][System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $copy, "lib/arm64-v8a/$name")
    }
    $zip.Dispose()

    & "$bt\zipalign.exe" -f -p 4 $unsigned "$out\aligned.apk"
}


# ======================================================================================================================
# 8. Sign
#    The release key (android\release.keystore + release.properties, both kept out of the repository) signs the APK when it exists,
#    the debug key otherwise.  An installed copy can only be updated by an APK with the same key: keep these two files (and a copy of them) safe.
# ======================================================================================================================

function Sign-Apk {
    $keystore = "$root\release.keystore"
    $alias = "timerun"
    if (Test-Path $keystore) {
        $line = Get-Content "$root\release.properties" | Where-Object { $_ -like "storePassword=*" }
        $password = ($line -replace "^storePassword=", "").Trim()
        Write-Host "[ANDROID] signing with the release key" -ForegroundColor Green
    } else {
        $keystore = "$root\debug.keystore"
        $alias = "debug"
        $password = "android"
        if (-not (Test-Path $keystore)) {
            & "$env:JAVA_HOME\bin\keytool.exe" -genkeypair -keystore $keystore -storepass $password -keypass $password `
                -alias debug -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=TimeRun Relooped Debug"
        }
    }
    & "$bt\apksigner.bat" sign --ks $keystore --ks-key-alias $alias --ks-pass "pass:$password" --key-pass "pass:$password" `
        --out "$out\TimeRun_Relooped.apk" "$out\aligned.apk"
    Stop-OnError
}


# ======================================================================================================================
# Run the steps
# ======================================================================================================================

Update-Gl4es
Build-Native
Build-Dex
Build-Resources
New-AlignedApk
Sign-Apk
Write-Host "[ANDROID] built $out\TimeRun_Relooped.apk" -ForegroundColor Green

# 9. Install on the connected phone (adb)
if ($install) {
    & $adb install -r "$out\TimeRun_Relooped.apk"
}
