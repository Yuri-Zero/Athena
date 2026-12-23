@echo off
setlocal
cd /d "%~dp0"
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR exit /b 1
call "%VSDIR%\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
if not exist out mkdir out
pushd out
cl /nologo /EHsc /std:c++20 /O2 /MT /utf-8 /W4 /LD ..\Hello.cpp /link /OUT:Hello.dll
if errorlevel 1 exit /b 1
popd
