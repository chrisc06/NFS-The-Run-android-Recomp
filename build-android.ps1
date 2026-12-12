# Windows host. Run after generating the four modules under pc/generated.
[CmdletBinding()]
param(
    [ValidateSet('4k', '16k')][string]$Variant = '4k',
    [switch]$Thin,
    [ValidateRange(1, 128)][int]$Jobs = 2,
    [string]$Platform = 'android-37.0',
    [string]$BuildTools = '36.0.0'
)
$ErrorActionPreference = 'Stop'

function Invoke-AndroidTool {
    param([string]$Tool, [string[]]$Arguments)
    & $Tool @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$Tool exited with code $LASTEXITCODE"
    }
}

if (!$env:ANDROID_HOME -or !$env:JAVA_HOME) {
    throw 'Set ANDROID_HOME and JAVA_HOME before building.'
}
$ndk = $env:ANDROID_NDK_HOME
if (!$ndk) { $ndk = Join-Path $env:ANDROID_HOME 'ndk/29.0.14206865' }
$toolchain = Join-Path $ndk 'build/cmake/android.toolchain.cmake'
$tools = Join-Path $env:ANDROID_HOME "build-tools/$BuildTools"
$androidJar = Join-Path $env:ANDROID_HOME "platforms/$Platform/android.jar"
$java = Join-Path $env:JAVA_HOME 'bin'
$keystore = Join-Path $env:USERPROFILE '.android/debug.keystore'
$native = (Join-Path $PSScriptRoot 'android-game').Replace('\', '/')
$out = Join-Path $native 'out'
$suffix = if ($Variant -eq '16k') { '-16k' } else { '' }
$offset = if ($Variant -eq '16k') { 'ON' } else { 'OFF' }
$build = "android-arm64-api33$suffix"
$module = 'nfs_the_run_NFS_Main'
$package = @('android-game/package.py', $Variant)
if ($Thin) {
    $suffix += '-thin'
    $module += '_thin'
    $package += '--thin'
}

Push-Location $PSScriptRoot
try {
    foreach ($tool in @('cmake', 'ninja', 'python')) {
        Get-Command $tool -CommandType Application -ErrorAction Stop | Out-Null
    }
    foreach ($inputPath in @(
        $toolchain, $androidJar, "$tools/d8.bat", "$tools/aapt2.exe", "$tools/zipalign.exe",
        "$tools/apksigner.bat", "$java/javac.exe", "$java/jar.exe", "$java/keytool.exe",
        'rexglue-sdk-source/CMakeLists.txt', 'rexglue-sdk-source/thirdparty/sdl3/android-project/app/src/main/java',
        'pc/generated/default/sources.cmake', 'pc/generated/nfs_main/sources.cmake',
        'pc/generated/nfs_splash/sources.cmake', 'pc/generated/engine_buildinfo/sources.cmake'
    )) {
        if (!(Test-Path -LiteralPath $inputPath)) { throw "Missing $inputPath" }
    }
    # Check the data layout before the lengthy native build. No device access.
    Invoke-AndroidTool 'python' @('tools/generate.py', '--apply-only')
    Invoke-AndroidTool 'python' @('android-game/deploy.py')
    Invoke-AndroidTool 'cmake' @(
        '-S', 'rexglue-sdk-source', '-B', $build, '-G', 'Ninja',
        "-DREX_ANDROID_GAME_DIR=$native", "-DCMAKE_TOOLCHAIN_FILE=$toolchain",
        "-DREX_PHYSICAL_OFFSET_IN_CODE=$offset", '-DANDROID_ABI=arm64-v8a',
        '-DANDROID_PLATFORM=android-33', '-DCMAKE_BUILD_TYPE=Release',
        '-DREXGLUE_BUILD_TESTS=OFF', '-DREXGLUE_ENABLE_TRACY=OFF'
    )
    Invoke-AndroidTool 'cmake' @(
        '--build', $build, '--target', 'nfs_the_run_Engine_BuildInfo', 'nfs_the_run_NFS_Splash',
        $module, 'main', 'rexgpu-xenos-vulkan', 'rexui', 'rexhid', 'rexapu',
        'rexui-sdl3', 'rexhid-sdl3', 'rexapu-sdl3', 'rexfilesystem', '--parallel', $Jobs
    )

    New-Item -ItemType Directory -Force -Path "$out/classes", "$out/dex" | Out-Null
    $sdl = 'rexglue-sdk-source/thirdparty/sdl3/android-project/app/src/main/java'
    $sources = @(Get-ChildItem -LiteralPath $sdl -Recurse -Filter '*.java' -File | Select-Object -ExpandProperty FullName)
    if (!$sources.Count) { throw 'SDL Java sources are missing.' }
    $sources += "$native/RunActivity.java"
    Invoke-AndroidTool "$java/javac.exe" (@(
        '-encoding', 'UTF-8', '--release', '17', '-classpath', $androidJar, '-d', "$out/classes"
    ) + $sources)
    Invoke-AndroidTool "$java/jar.exe" @('cf', "$out/classes.jar", '-C', "$out/classes", '.')
    Invoke-AndroidTool "$tools/d8.bat" @('--min-api', '33', '--lib', $androidJar, '--output', "$out/dex", "$out/classes.jar")
    Invoke-AndroidTool "$tools/aapt2.exe" @('link', '-I', $androidJar, '--manifest', "$native/AndroidManifest.xml", '-o', "$out/base.apk")

    Invoke-AndroidTool 'python' $package
    $apk = "$out/TheRun-arm64$suffix-debug.apk"
    Invoke-AndroidTool "$tools/zipalign.exe" @('-P', '16', '-f', '4', "$out/unsigned$suffix.apk", "$out/aligned$suffix.apk")
    if (!(Test-Path -LiteralPath $keystore)) {
        New-Item -ItemType Directory -Path (Split-Path $keystore) -Force | Out-Null
        Invoke-AndroidTool "$java/keytool.exe" @(
            '-genkeypair', '-keystore', $keystore, '-alias', 'androiddebugkey',
            '-storepass', 'android', '-keypass', 'android', '-keyalg', 'RSA', '-keysize', '2048',
            '-validity', '10000', '-dname', 'CN=Android Debug,O=Android,C=US'
        )
    }
    Invoke-AndroidTool "$tools/apksigner.bat" @(
        'sign', '--ks', $keystore, '--ks-key-alias', 'androiddebugkey', '--ks-pass', 'pass:android',
        '--key-pass', 'pass:android', '--out', $apk, "$out/aligned$suffix.apk"
    )
    Invoke-AndroidTool "$tools/apksigner.bat" @('verify', '--verbose', $apk)
    Write-Output "Verified $apk"
} finally {
    Pop-Location
}
