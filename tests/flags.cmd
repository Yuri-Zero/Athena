@echo off
setlocal
cd /d "%~dp0..\build"
if not exist qa\gfx\flags\JAP.tga exit /b 1
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR exit /b 1
call "%VSDIR%\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++20 /MT /utf-8 /O2 /W4 ..\tests\flags.cpp /Fe:flags.exe /link user32.lib d3d9.lib
if errorlevel 1 exit /b 1
flags.exe
exit /b %errorlevel%
