@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not exist "v2game.exe" goto :missing
if not exist "AthenaLauncher.exe" goto :missing
if not exist "Athena.dll" goto :missing
if not exist "Athena\plugins\V2Extend.dll" goto :missing
if not exist "mod\AthenaScriptedGUI.mod" goto :missing
if not exist "mod\AthenaScriptedGUI\interface\sg_council.gui" goto :missing
if not exist "Athena.ini" (
    copy /B "Athena\ScriptedGUI.default.ini" "Athena.ini" >nul
    if errorlevel 1 goto :config
)
"AthenaLauncher.exe" -mod=mod/AthenaScriptedGUI.mod
set "result=%errorlevel%"
popd
exit /b %result%

:missing
echo Extract the complete Scripted GUI demo next to Victoria 2's v2game.exe.
goto :error
:config
echo Could not create Athena.ini. Check the game folder permissions.
:error
popd
pause
exit /b 1
