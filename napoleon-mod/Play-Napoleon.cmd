@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not exist "v2game.exe" goto :missing
if not exist "AthenaLauncher.exe" goto :missing
if not exist "Athena.dll" goto :missing
if not exist "Athena\plugins\V2Extend.dll" goto :missing
if not exist "mod\AthenaNapoleon.mod" goto :missing
if not exist "Athena.ini" (
    copy /B "Athena\Napoleon.default.ini" "Athena.ini" >nul
    if errorlevel 1 goto :config
)
"AthenaLauncher.exe" -mod=mod/AthenaNapoleon.mod
set "result=%errorlevel%"
popd
exit /b %result%

:missing
echo Extract the entire Napoleon package into your Victoria 2 game folder next to v2game.exe.
goto :error
:config
echo Could not create Athena.ini. Check the game folder permissions.
:error
popd
pause
exit /b 1
