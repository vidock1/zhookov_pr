@echo off
rem Windows launcher: works from cmd.exe, PowerShell and double-click.
rem Usage: build.bat [-Run] [-Arch x86] [-Config Debug] [-Clean] [-NoTests]
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" %*
