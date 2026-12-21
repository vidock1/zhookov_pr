@echo off
rem One-click web version for Windows. Installs everything itself (internet required),
rem builds the game to WebAssembly, starts a local server and opens the browser.
rem Usage: web.bat [-Port 9000] [-NoServe]
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0web.ps1" %*
if errorlevel 1 pause
