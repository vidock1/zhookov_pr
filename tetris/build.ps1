# Build the project with one command (Windows, PowerShell).
# Uses Visual Studio + CMake if they are installed; otherwise automatically falls
# back to a portable compiler (see portable.ps1), so NOTHING has to be installed.
#
#   .\build.ps1                 build + tests
#   .\build.ps1 -Run            build + tests + run the game
#   .\build.ps1 -Arch x86       32-bit build
#   .\build.ps1 -Config Debug   debug build
#   .\build.ps1 -Clean          rebuild from scratch
#   .\build.ps1 -NoTests        skip tests
#   .\build.ps1 -Sdl            also build the windowed SDL2 version (Visual Studio only)
param(
    [ValidateSet("x64", "x86")][string]$Arch = "x64",
    [ValidateSet("Debug", "Release")][string]$Config = "Release",
    [switch]$Run,
    [switch]$Clean,
    [switch]$NoTests,
    [switch]$Sdl
)

$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

# 1. Try to set up the Visual Studio compiler.
$useVs = $true
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vsPath = $null
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    }
    if ($vsPath) {
        $vsArch = if ($Arch -eq "x86") { "x86" } else { "amd64" }
        & (Join-Path $vsPath "Common7\Tools\Launch-VsDevShell.ps1") -Arch $vsArch -SkipAutomaticLocation
        Set-Location $PSScriptRoot
    } else {
        $useVs = $false
    }
}
if ($useVs -and -not (Get-Command cmake -ErrorAction SilentlyContinue)) { $useVs = $false }

# 2. No Visual Studio / CMake: use the portable toolchain (downloads it once).
if (-not $useVs) {
    Write-Host "Visual Studio with C++ (or CMake) not found - using the portable compiler instead." -ForegroundColor Yellow
    if ($Sdl) { Write-Host "Note: -Sdl is not supported in portable mode and is ignored." -ForegroundColor Yellow }
    & (Join-Path $PSScriptRoot "portable.ps1") -Arch $Arch -Config $Config -Run:$Run -NoTests:$NoTests
    exit 0
}

# 3. Visual Studio path: CMake + Ninja (or NMake).
$generator = if (Get-Command ninja -ErrorAction SilentlyContinue) { "Ninja" } else { "NMake Makefiles" }

$buildDir = "build-$Arch-$Config"
if ($Clean -and (Test-Path $buildDir)) { Remove-Item -Recurse -Force $buildDir }

$sdlFlag = if ($Sdl) { "ON" } else { "OFF" }
cmake -S . -B $buildDir -G $generator "-DCMAKE_BUILD_TYPE=$Config" "-DTETRIS_BUILD_SDL=$sdlFlag"
if ($LASTEXITCODE -ne 0) { throw "CMake configuration failed (see messages above)." }

cmake --build $buildDir
if ($LASTEXITCODE -ne 0) { throw "Build failed (see messages above)." }

if (-not $NoTests) {
    ctest --test-dir $buildDir --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw "Tests failed." }
}

Write-Host "Done: $buildDir\tetris.exe" -ForegroundColor Green
if ($Run) {
    if ($Sdl) { & ".\$buildDir\tetris_sdl.exe" } else { & ".\$buildDir\tetris.exe" }
}
