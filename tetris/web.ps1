# One-click web version for Windows: installs everything by itself.
# Downloads the Emscripten SDK and Lua (once, into the .toolchain folder), builds the
# game to WebAssembly, starts a local web server and opens the browser.
#
#   .\web.ps1               build + start the server + open the browser
#   .\web.ps1 -Port 9000    use another port
#   .\web.ps1 -NoServe      only build (result: build-web\tetris_sdl.html)
param(
    [int]$Port = 8000,
    [switch]$NoServe
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"   # makes downloads much faster
Set-Location $PSScriptRoot

$LuaVersion = "5.4.7"
$tool = Join-Path $PSScriptRoot ".toolchain"
$out = Join-Path $PSScriptRoot "build-web"
if ($PSScriptRoot -match '[^\x00-\x7F]') {
    # Emscripten tools often break on paths with non-Latin letters (e.g. a Cyrillic user name),
    # so the tools and the build result go to a plain ASCII folder instead.
    $tool = "$($env:SystemDrive)\tetris-toolchain"
    $out = Join-Path $tool "build-web"
    Write-Host "The project path contains non-Latin characters; using $tool for tools and the build result." -ForegroundColor Yellow
}
New-Item -ItemType Directory -Force $tool | Out-Null

# 1. Emscripten SDK (portable, kept inside the project folder).
$emsdk = Join-Path $tool "emsdk-main"
if (-not (Test-Path (Join-Path $emsdk "emsdk.bat"))) {
    Write-Host "Downloading the Emscripten SDK installer (once)..."
    $zip = Join-Path $tool "emsdk.zip"
    Invoke-WebRequest -UseBasicParsing -Uri "https://github.com/emscripten-core/emsdk/archive/refs/heads/main.zip" -OutFile $zip
    tar -xf $zip -C $tool
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path (Join-Path $emsdk "emsdk.bat"))) { throw "Could not unpack the Emscripten SDK archive." }
    Remove-Item $zip
}
# The emsdk installer needs Python. Use the system one if it really works; the
# "python" shortcut of the Microsoft Store does not count. Otherwise download a
# small portable Python into .toolchain (once).
function Test-Python {
    param([string]$Exe)
    try {
        $v = & $Exe --version 2>&1
        return ($LASTEXITCODE -eq 0 -and "$v" -match "^Python 3")
    } catch {
        return $false
    }
}
$py = $null
foreach ($candidate in @("python", "python3")) {
    $cmd = Get-Command $candidate -ErrorAction SilentlyContinue
    if ($cmd -and (Test-Python $cmd.Source)) { $py = $cmd.Source; break }
}
if (-not $py) {
    $embedDir = Join-Path $tool "python-embed"
    $py = Join-Path $embedDir "python.exe"
    if (-not (Test-Path $py)) {
        Write-Host "Python was not found - downloading a small portable Python (once)..."
        $zip = Join-Path $tool "python-embed.zip"
        Invoke-WebRequest -UseBasicParsing -Uri "https://www.python.org/ftp/python/3.12.8/python-3.12.8-embed-amd64.zip" -OutFile $zip
        New-Item -ItemType Directory -Force $embedDir | Out-Null
        tar -xf $zip -C $embedDir
        if ($LASTEXITCODE -ne 0) { throw "Could not unpack the portable Python archive." }
        Remove-Item $zip
    }
    if (-not (Test-Python $py)) { throw "The portable Python does not start: $py" }
}

if (-not (Test-Path (Join-Path $emsdk "upstream\emscripten\emcc.py"))) {
    Write-Host "Installing Emscripten (about 1 GB, 5-20 minutes, once). Please wait..." -ForegroundColor Yellow
    & $py (Join-Path $emsdk "emsdk.py") install latest
    if ($LASTEXITCODE -ne 0) { throw "emsdk install failed (see messages above)." }
    & $py (Join-Path $emsdk "emsdk.py") activate latest
    if ($LASTEXITCODE -ne 0) { throw "emsdk activate failed (see messages above)." }
}
# Set up the Emscripten environment by hand (more reliable than emsdk_env.ps1).
function Find-First {
    param([string]$Root, [string]$Name, [int]$Depth)
    Get-ChildItem -LiteralPath $Root -Recurse -Depth $Depth -Force -Filter $Name -ErrorAction SilentlyContinue | Select-Object -First 1
}
$emccItem = Find-First (Join-Path $emsdk "upstream") "emcc.py" 3
$cfgItem = Find-First $emsdk ".emscripten" 1
if (-not $cfgItem) {
    Write-Host "Emscripten config not found - activating again (watch for errors below)..." -ForegroundColor Yellow
    & $py (Join-Path $emsdk "emsdk.py") activate latest
    $cfgItem = Find-First $emsdk ".emscripten" 1
}
if (-not $emccItem -or -not $cfgItem) {
    Write-Host ""
    Write-Host "Emscripten was not installed correctly." -ForegroundColor Red
    Write-Host "  emcc.py found:       $([bool]$emccItem)"
    Write-Host "  .emscripten found:   $([bool]$cfgItem)"
    Write-Host "  emsdk folder:        $emsdk"
    Write-Host "Contents of the emsdk folder:"
    Get-ChildItem -LiteralPath $emsdk -Force | ForEach-Object { Write-Host "    $($_.Name)" }
    foreach ($sub in @("upstream", "upstream\emscripten")) {
        $subPath = Join-Path $emsdk $sub
        Write-Host "Contents of ${sub}:"
        if (Test-Path $subPath) {
            Get-ChildItem -LiteralPath $subPath -Force | Select-Object -First 40 | ForEach-Object { Write-Host "    $($_.Name)" }
        } else {
            Write-Host "    (folder does not exist)"
        }
    }
    throw "Emscripten install is incomplete. Send the messages above to the author. To retry from scratch, delete the folder $emsdk and run again."
}
$emccPy = $emccItem.FullName
$emConfig = $cfgItem.FullName
# emcc runs on the full Python that emsdk installs for itself (fall back to ours).
$runPy = $py
$bundledPy = Get-ChildItem (Join-Path $emsdk "python") -Recurse -Filter python.exe -ErrorAction SilentlyContinue | Select-Object -First 1
if ($bundledPy) { $runPy = $bundledPy.FullName }
$pathParts = @((Split-Path $runPy))
$nodeExe = Get-ChildItem (Join-Path $emsdk "node") -Recurse -Filter node.exe -ErrorAction SilentlyContinue | Select-Object -First 1
if ($nodeExe) { $pathParts += (Split-Path $nodeExe.FullName) }
$pathParts += (Split-Path $emccPy)
$env:EMSDK = $emsdk
$env:EM_CONFIG = $emConfig
$env:EMSDK_PYTHON = $runPy
$env:PATH = ($pathParts -join ";") + ";" + $env:PATH

# 2. Lua sources (shared with portable.ps1).
$luaSrc = Join-Path $tool "lua-$LuaVersion\src"
if (-not (Test-Path (Join-Path $luaSrc "lua.h"))) {
    Write-Host "Downloading Lua $LuaVersion (once)..."
    $tgz = Join-Path $tool "lua.tar.gz"
    Invoke-WebRequest -UseBasicParsing -Uri "https://www.lua.org/ftp/lua-$LuaVersion.tar.gz" -OutFile $tgz
    tar -xzf $tgz -C $tool
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path (Join-Path $luaSrc "lua.h"))) { throw "Could not unpack the Lua archive." }
    Remove-Item $tgz
}

# 3. Embed the game script (logic/tetris.lua) into a header.
$gen = Join-Path $out "generated"
$objDir = Join-Path $out "obj"
New-Item -ItemType Directory -Force (Join-Path $objDir "lua") | Out-Null
New-Item -ItemType Directory -Force $gen | Out-Null

$bytes = [System.IO.File]::ReadAllBytes((Join-Path $PSScriptRoot "logic\tetris.lua"))
$hex = ($bytes | ForEach-Object { "0x{0:x2}" -f $_ }) -join ","
Set-Content -Path (Join-Path $gen "tetris_lua.h") -Value ("static const unsigned char kTetrisLua[] = {" + $hex + ",0x00};") -Encoding Ascii

# 4. Compile everything to WebAssembly.
function Invoke-Emcc {
    param([string[]]$EmccArgs)
    & $runPy $emccPy @EmccArgs
    if ($LASTEXITCODE -ne 0) { throw "Compilation failed: emcc $($EmccArgs -join ' ')" }
}

Write-Host "Compiling to WebAssembly... (the first build also downloads and builds SDL2, this can take a few minutes)"
$luaObjs = @()
foreach ($file in Get-ChildItem (Join-Path $luaSrc "*.c")) {
    if ($file.Name -in @("lua.c", "luac.c")) { continue }
    $obj = Join-Path $objDir ("lua\" + $file.BaseName + ".o")
    if (-not (Test-Path $obj)) {
        Invoke-Emcc -EmccArgs @("-O2", "-w", "-c", $file.FullName, "-o", $obj)
    }
    $luaObjs += $obj
}

$includes = @("-I", (Join-Path $PSScriptRoot "src"), "-I", $gen, "-I", $luaSrc)
$gameObj = Join-Path $objDir "game.o"
$mainObj = Join-Path $objDir "main.o"
Invoke-Emcc -EmccArgs (@("-std=c++17", "-O2", "-Wall", "-Wextra", "-sUSE_SDL=2") + $includes + @("-c", (Join-Path $PSScriptRoot "src\game.cpp"), "-o", $gameObj))
Invoke-Emcc -EmccArgs (@("-std=c++17", "-O2", "-Wall", "-Wextra", "-sUSE_SDL=2") + $includes + @("-c", (Join-Path $PSScriptRoot "src\main.cpp"), "-o", $mainObj))

$html = Join-Path $out "tetris_sdl.html"
Invoke-Emcc -EmccArgs (@("-O2", "-sUSE_SDL=2", "-sDEFAULT_TO_CXX", $mainObj, $gameObj) + $luaObjs + @("-o", $html))   # link as C++
Copy-Item $html (Join-Path $out "index.html") -Force
Write-Host "Done: $html" -ForegroundColor Green

if ($NoServe) { exit 0 }

# 5. Local web server (built into PowerShell, nothing to install) and the browser.
$root = [System.IO.Path]::GetFullPath($out).TrimEnd('\') + '\'
$mime = @{
    ".html" = "text/html; charset=utf-8"; ".js" = "text/javascript; charset=utf-8"
    ".wasm" = "application/wasm"; ".css" = "text/css"; ".png" = "image/png"; ".ico" = "image/x-icon"
}
$listener = $null
for ($p = $Port; $p -lt $Port + 20; $p++) {
    $candidate = New-Object System.Net.HttpListener
    $candidate.Prefixes.Add("http://localhost:$p/")
    try { $candidate.Start(); $listener = $candidate; $Port = $p; break } catch { $candidate.Close() }
}
if (-not $listener) { throw "Could not start the local web server (ports $Port-$($Port + 19) are busy)." }

$url = "http://localhost:$Port/"
Write-Host ""
Write-Host "The game is running at $url" -ForegroundColor Green
Write-Host "Click on the page once so the keyboard works. Press Ctrl+C here to stop the server."
Start-Process $url

try {
    while ($true) {
        $task = $listener.GetContextAsync()
        while (-not $task.AsyncWaitHandle.WaitOne(300)) { }   # short waits keep Ctrl+C working
        $ctx = $task.Result
        try {
            $rel = [System.Uri]::UnescapeDataString($ctx.Request.Url.AbsolutePath).TrimStart('/')
            if ($rel -eq "") { $rel = "index.html" }
            $file = [System.IO.Path]::GetFullPath((Join-Path $root $rel))
            if ($file.StartsWith($root) -and (Test-Path -LiteralPath $file -PathType Leaf)) {
                $data = [System.IO.File]::ReadAllBytes($file)
                $ext = [System.IO.Path]::GetExtension($file).ToLower()
                $ctx.Response.ContentType = if ($mime.ContainsKey($ext)) { $mime[$ext] } else { "application/octet-stream" }
                $ctx.Response.ContentLength64 = $data.Length
                $ctx.Response.OutputStream.Write($data, 0, $data.Length)
            } else {
                $ctx.Response.StatusCode = 404
            }
        } catch {
            # the browser may close a connection early - ignore
        } finally {
            $ctx.Response.Close()
        }
    }
} finally {
    $listener.Stop()
    $listener.Close()
}
