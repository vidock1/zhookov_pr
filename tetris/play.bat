@echo off
rem Zero-install launcher for Windows: nothing has to be installed beforehand.
rem Downloads a portable compiler once (internet required), builds and starts the game.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0portable.ps1" -Run %*
if errorlevel 1 pause
