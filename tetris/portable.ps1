# Zero-install build for Windows: needs NOTHING to be installed.
# Downloads a portable C/C++ compiler (Zig) and Lua sources into the .toolchain
# folder (once, ~100 MB, internet required), then builds, tests and runs the game.
#
#   .\portable.ps1 -Run          build + tests + run the game
#   .\portable.ps1 -Arch x86     32-bit build
#   .\portable.ps1 -Config Debug debug build
#   .\portable.ps1 -NoTests      skip tests
param(
    [ValidateSet("x64", "x86")][string]$Arch = "x64",
    [ValidateSet("Debug", "Release")][string]$Config = "Release",
    [switch]$Run,
    [switch]$NoTests
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"   # makes downloads much faster
Set-Location $PSScriptRoot

$ZigVersion = "0.13.0"
$LuaVersion = "5.4.7"

$tool = Join-Path $PSScriptRoot ".toolchain"
New-Item -ItemType Directory -Force $tool | Out-Null
# Keep the compiler cache inside the project folder (self-contained).
$env:ZIG_GLOBAL_CACHE_DIR = Join-Path $tool "zig-cache-global"
$env:ZIG_LOCAL_CACHE_DIR = Join-Path $tool "zig-cache-local"

# 1. Download the tools (only the first time).
$zigDir = Join-Path $tool "zig-windows-x86_64-$ZigVersion"
$zig = Join-Path $zigDir "zig.exe"
if (-not (Test-Path $zig)) {
    Write-Host "Downloading the Zig compiler $ZigVersion (about 80 MB, once)..."
    $zip = Join-Path $tool "zig.zip"
    Invoke-WebRequest -UseBasicParsing -Uri "https://ziglang.org/download/$ZigVersion/zig-windows-x86_64-$ZigVersion.zip" -OutFile $zip
    if (Test-Path $zigDir) { Remove-Item -Recurse -Force $zigDir }
    tar -xf $zip -C $tool
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $zig)) { throw "Could not unpack the Zig archive." }
    Remove-Item $zip
}

$luaSrc = Join-Path $tool "lua-$LuaVersion\src"
if (-not (Test-Path (Join-Path $luaSrc "lua.h"))) {
    Write-Host "Downloading Lua $LuaVersion (once)..."
    $tgz = Join-Path $tool "lua.tar.gz"
    Invoke-WebRequest -UseBasicParsing -Uri "https://www.lua.org/ftp/lua-$LuaVersion.tar.gz" -OutFile $tgz
    tar -xzf $tgz -C $tool
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path (Join-Path $luaSrc "lua.h"))) { throw "Could not unpack the Lua archive." }
    Remove-Item $tgz
}

# 2. Prepare build folders and the embedded game script (logic/tetris.lua).
$target = if ($Arch -eq "x86") { "x86-windows-gnu" } else { "x86_64-windows-gnu" }
$out = Join-Path $PSScriptRoot "build-portable-$Arch-$Config"
$gen = Join-Path $out "generated"
New-Item -ItemType Directory -Force (Join-Path $out "lua") | Out-Null
New-Item -ItemType Directory -Force $gen | Out-Null

$bytes = [System.IO.File]::ReadAllBytes((Join-Path $PSScriptRoot "logic\tetris.lua"))
$hex = ($bytes | ForEach-Object { "0x{0:x2}" -f $_ }) -join ","
Set-Content -Path (Join-Path $gen "tetris_lua.h") -Value ("static const unsigned char kTetrisLua[] = {" + $hex + ",0x00};") -Encoding Ascii

$opt = if ($Config -eq "Debug") { @("-O0", "-g") } else { @("-O2") }

function Invoke-Zig {
    param([string[]]$ZigArgs)
    & $zig @ZigArgs
    if ($LASTEXITCODE -ne 0) { throw "Compilation failed: zig $($ZigArgs -join ' ')" }
}

# 3. Compile Lua (C), the game (C++), the terminal frontend and the tests.
Write-Host "Compiling... (the first build also compiles the C++ runtime, this can take 1-3 minutes)"
$luaObjs = @()
foreach ($file in Get-ChildItem (Join-Path $luaSrc "*.c")) {
    if ($file.Name -in @("lua.c", "luac.c")) { continue }
    $obj = Join-Path $out ("lua\" + $file.BaseName + ".o")
    if (-not (Test-Path $obj)) {
        Invoke-Zig -ZigArgs (@("cc", "-target", $target) + $opt + @("-std=gnu99", "-fno-sanitize=undefined", "-w", "-c", $file.FullName, "-o", $obj))
    }
    $luaObjs += $obj
}

function Compile-Cxx {
    param([string]$Source, [string]$Object)
    Invoke-Zig -ZigArgs (@("c++", "-target", $target, "-std=c++17", "-Wall", "-Wextra", "-fno-sanitize=undefined") + $opt +
        @("-I", (Join-Path $PSScriptRoot "src"), "-I", $gen, "-I", $luaSrc, "-c", (Join-Path $PSScriptRoot $Source), "-o", $Object))
}

function Link-Exe {
    param([string]$Exe, [string[]]$Objects)
    Invoke-Zig -ZigArgs (@("c++", "-target", $target, "-o", $Exe) + $Objects + $luaObjs)
}

$gameObj = Join-Path $out "game.o"
Compile-Cxx "src\game.cpp" $gameObj

$termObj = Join-Path $out "term_main.o"
Compile-Cxx "src\term_main.cpp" $termObj
$tetrisExe = Join-Path $out "tetris.exe"
Link-Exe $tetrisExe @($termObj, $gameObj)

if (-not $NoTests) {
    foreach ($name in @("unit_tests", "property_tests")) {
        $obj = Join-Path $out "$name.o"
        $exe = Join-Path $out "$name.exe"
        Compile-Cxx "tests\$name.cpp" $obj
        Link-Exe $exe @($obj, $gameObj)
        Write-Host "Running $name ..."
        & $exe
        if ($LASTEXITCODE -ne 0) { throw "Tests failed: $name" }
    }
}

Write-Host "Done: $tetrisExe" -ForegroundColor Green
if ($Run) { & $tetrisExe }
