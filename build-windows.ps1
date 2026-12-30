# Native Windows build driver (MSVC ABI, x64, Ninja).
#
# Prerequisites (see docs/en/getting-started/install.md):
#   - Visual Studio 2022 Build Tools with the C++ workload
#   - CMake >= 3.22 and Ninja
#   - git (the script clones/bootstraps vcpkg and installs the x64-windows-static-md
#     dependencies icu glfw3 freetype "harfbuzz[freetype]" libwebp tiff)
#   - Dawn for Windows extracted under third_party/dawn-win (downloaded if absent)
#
# Examples:
#   .\build-windows.ps1
#   .\build-windows.ps1 -Clean
#   .\build-windows.ps1 -Target bamboo_text_example bamboo_gpu_showcase_example
#   .\build-windows.ps1 -Tests
param(
    [string]$BuildDir = "build-win-msvc",
    [ValidateSet("Release", "Debug", "RelWithDebInfo", "MinSizeRel")]
    [string]$Config = "Release",
    [string[]]$Target = @(),
    [switch]$Clean,
    [switch]$Tests,
    [string]$CTestExclude = ""
)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot

function Import-MsvcEnvironment {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    $vsPath = ""
    if (Test-Path $vswhere) {
        $vsPath = & $vswhere -latest -products * `
            -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
            -property installationPath
    }
    if (-not $vsPath) {
        $vsPath = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools"
    }
    $vcvars = Join-Path $vsPath "VC\Auxiliary\Build\vcvars64.bat"
    if (-not (Test-Path $vcvars)) {
        throw "Visual Studio 2022 C++ Build Tools not found (missing $vcvars)."
    }
    # Run vcvars from a temporary batch file instead of a quoted `cmd /c`
    # one-liner. Passing `"vcvars64.bat" >nul && set` directly on the command
    # line can fail with "The input line is too long." on machines with a
    # large PATH/environment (the batch expands the environment inline).
    $envDump = Join-Path $env:TEMP ("bamboo-vcvars-" + [guid]::NewGuid().ToString("N") + ".cmd")
    try {
        $batch = @(
            "@echo off",
            "call `"$vcvars`" >nul",
            "if errorlevel 1 exit /b %errorlevel%",
            "set"
        ) -join "`r`n"
        Set-Content -Path $envDump -Value $batch -Encoding ASCII
        $lines = & cmd.exe /d /s /c "`"$envDump`""
        if ($LASTEXITCODE -ne 0) { throw "vcvars64.bat failed (exit code $LASTEXITCODE)" }
        foreach ($line in $lines) {
            if ($line -match '^([^=]+)=(.*)$') {
                [Environment]::SetEnvironmentVariable($matches[1], $matches[2], "Process")
            }
        }
    } finally {
        Remove-Item -Force -ErrorAction SilentlyContinue $envDump
    }
}

function Find-Tool([string]$name, [string]$packagePattern, [string[]]$fallback) {
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $candidates = @()
    $winget = Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages" -Filter $name -Recurse -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match $packagePattern } | Select-Object -First 1
    if ($winget) { $candidates += $winget.FullName }
    $candidates += $fallback
    foreach ($path in $candidates) {
        if ($path -and (Test-Path $path)) { return $path }
    }
    throw "$name not found. Install it and reopen the terminal."
}

Import-MsvcEnvironment

$cmake = Find-Tool "cmake.exe" "Kitware\.CMake" @("C:\Program Files\CMake\bin\cmake.exe")
$ninja = Find-Tool "ninja.exe" "Ninja-build\.Ninja" @("C:\Program Files\Ninja\ninja.exe")

$vcpkgRoot = if ($env:BAMBOO_VCPKG_ROOT) { $env:BAMBOO_VCPKG_ROOT } else { Join-Path $root ".win-deps\vcpkg" }
$toolchain = Join-Path $vcpkgRoot "scripts\buildsystems\vcpkg.cmake"
if (-not (Test-Path $toolchain)) {
    Write-Host "== vcpkg not found at $vcpkgRoot; cloning into .win-deps/vcpkg"
    New-Item -ItemType Directory -Force -Path (Split-Path $vcpkgRoot -Parent) | Out-Null
    & git clone --depth 1 https://github.com/microsoft/vcpkg $vcpkgRoot
    if ($LASTEXITCODE -ne 0) {
        throw "Failed to clone vcpkg into $vcpkgRoot. Clone it manually or set BAMBOO_VCPKG_ROOT."
    }
}
$vcpkgExe = Join-Path $vcpkgRoot "vcpkg.exe"
if (-not (Test-Path $vcpkgExe)) {
    Write-Host "== bootstrapping vcpkg"
    & cmd.exe /d /c "`"$(Join-Path $vcpkgRoot 'bootstrap-vcpkg.bat')`" -disableMetrics"
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $vcpkgExe)) {
        throw "vcpkg bootstrap failed."
    }
}

# A stale glfw3_DIR from the environment (for example pointing at an
# x64-windows package) would shadow the x64-windows-static-md config that the
# vcpkg toolchain provides, producing ABI/library mismatches.
if ($env:glfw3_DIR) {
    Write-Host "== ignoring glfw3_DIR from environment ($env:glfw3_DIR); using vcpkg instead"
    Remove-Item Env:glfw3_DIR
}

$vcpkgTriplet = "x64-windows-static-md"
$vcpkgDeps = @("icu", "glfw3", "freetype", "harfbuzz[freetype]", "libwebp", "tiff")
Write-Host "== vcpkg install ($vcpkgTriplet)"
& $vcpkgExe install --triplet $vcpkgTriplet @vcpkgDeps
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$dawnRoot = if ($env:BAMBOO_DAWN_ROOT) { $env:BAMBOO_DAWN_ROOT } else { Join-Path $root "third_party\dawn-win" }
if (-not (Test-Path (Join-Path $dawnRoot "include\dawn\webgpu_cpp.h"))) {
    Write-Host "Windows Dawn not found at $dawnRoot; CMake will download/extract the pinned prebuilt archive there."
}

$buildPath = Join-Path $root $BuildDir
if ($Clean -and (Test-Path $buildPath)) {
    Remove-Item -Recurse -Force $buildPath
}

# An existing CMakeCache can pin glfw3_DIR to a different install/triplet
# (e.g. an x64-windows package instead of x64-windows-static-md), which makes
# find_package(glfw3) fail or link the dynamic glfw3.dll. Drop that cache
# entry so the vcpkg toolchain resolves the correct static-md config.
$cmakeCache = Join-Path $buildPath "CMakeCache.txt"
$uncacheArgs = @()
if (Test-Path $cmakeCache) {
    $expectedGlfwDir = (Join-Path $vcpkgRoot "installed\$vcpkgTriplet\share\glfw3") -replace '\\', '/'
    $cachedGlfw = Select-String -Path $cmakeCache -Pattern '^glfw3_DIR:(?:PATH|FILEPATH|UNINITIALIZED)=(.*)$' |
        Select-Object -First 1
    if ($cachedGlfw) {
        $cachedValue = $cachedGlfw.Matches[0].Groups[1].Value.Trim().Trim('"') -replace '\\', '/'
        if ($cachedValue -and $cachedValue -ne $expectedGlfwDir) {
            Write-Host "== clearing stale glfw3_DIR cache entry ($cachedValue)"
            $uncacheArgs += @("-U", "glfw3_DIR")
        }
    }
}

Write-Host "== BamboUI / Windows native (MSVC x64, Ninja) -> $buildPath"
& $cmake @uncacheArgs -S $root -B $buildPath -G Ninja `
    "-DCMAKE_BUILD_TYPE=$Config" `
    "-DCMAKE_MAKE_PROGRAM=$ninja" `
    "-DCMAKE_TOOLCHAIN_FILE=$toolchain" `
    "-DVCPKG_TARGET_TRIPLET=$vcpkgTriplet" `
    "-DBAMBOO_DAWN_ROOT=$dawnRoot" `
    "-DBAMBOO_DAWN_MODE=local"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$buildArgs = @("--build", $buildPath, "--parallel")
if ($Target.Count -gt 0) {
    $buildArgs += @("--target")
    $buildArgs += $Target
}
& $cmake @buildArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "== artifacts: $buildPath"

if ($Tests) {
    $ctest = Join-Path (Split-Path $cmake -Parent) "ctest.exe"
    if (-not (Test-Path $ctest)) { $ctest = "ctest" }
    $ctestArgs = @("--test-dir", $buildPath, "--output-on-failure")
    if ($CTestExclude) { $ctestArgs += @("-E", $CTestExclude) }
    # Run ctest in this same process so the imported MSVC environment is
    # available to tests that invoke the compiler/build tool (hot reload).
    & $ctest @ctestArgs
    exit $LASTEXITCODE
}
