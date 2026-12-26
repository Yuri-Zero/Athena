@echo off
setlocal
if not exist "%~dp0..\build\render-obj" mkdir "%~dp0..\build\render-obj"
cd /d "%~dp0..\build" || exit /b 1
if not "%~1"=="--scripted" if not exist qa\gfx\pictures\events\airship.tga exit /b 1
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR exit /b 1
call "%VSDIR%\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++20 /MT /utf-8 /O2 /W4 /Fo:render-obj\ ^
    ..\tests\render.cpp ..\src\media.cpp ..\src\sg_catalog.cpp ..\src\sg_runtime.cpp ..\src\sg_input.cpp ^
    /Fe:render.exe /link gdi32.lib user32.lib comctl32.lib winmm.lib d3d9.lib mfplat.lib mfreadwrite.lib mfuuid.lib ole32.lib
if errorlevel 1 exit /b 1
render.exe "%~1"
exit /b %errorlevel%
