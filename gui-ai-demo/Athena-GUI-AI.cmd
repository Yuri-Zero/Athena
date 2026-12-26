@echo off
setlocal
cd /d "%~dp0" || exit /b 1
if not exist "AthenaLauncher.exe" (
    echo Install Athena 1.0 with V2Extend 0.22.0 next to v2game.exe first.
    pause
    exit /b 1
)
"AthenaLauncher.exe" -mod=mod/AthenaGuiAI.mod
exit /b %errorlevel%
