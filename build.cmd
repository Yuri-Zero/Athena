@echo off
setlocal
cd /d "%~dp0"
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR exit /b 1
call "%VSDIR%\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
if not exist build mkdir build
if not exist dist mkdir dist
if not exist dist\Athena\plugins mkdir dist\Athena\plugins
rem The legacy d3d9 bootstrap is retired; AthenaLauncher.exe loads Athena.dll.
if exist dist\d3d9.dll del /q dist\d3d9.dll
pushd build
set "CXX=/nologo /EHsc /std:c++20 /MT /utf-8 /O2 /W4 /Zi"
set "DLL=%CXX% /LD"
set "FLAGS=/DEBUG:FULL /OPT:REF /OPT:ICF /INCREMENTAL:NO"
cl %DLL% ..\loader\athena.cpp /link /OUT:..\dist\Athena.dll /IMPLIB:Athena.lib /PDB:Athena.pdb %FLAGS% bcrypt.lib
if errorlevel 1 exit /b 1
cl %DLL% ..\sdk\Hello.cpp /link /OUT:..\dist\Athena\plugins\Hello.dll /IMPLIB:Hello.lib /PDB:Hello.pdb %FLAGS%
if errorlevel 1 exit /b 1
cl %DLL% ..\src\*.cpp /link /OUT:..\dist\Athena\plugins\V2Extend.dll /IMPLIB:v2.lib /PDB:v2.pdb %FLAGS% gdi32.lib user32.lib comctl32.lib winmm.lib bcrypt.lib mfplat.lib mfreadwrite.lib mfuuid.lib ole32.lib
if errorlevel 1 exit /b 1
cl %CXX% /DUNICODE /D_UNICODE ..\loader\AthenaLauncher.cpp /link /OUT:..\dist\AthenaLauncher.exe /SUBSYSTEM:WINDOWS /PDB:AthenaLauncher.pdb %FLAGS% user32.lib shell32.lib
if errorlevel 1 exit /b 1
if exist ..\tests\test.cpp (
 cl /nologo /EHsc /std:c++20 /MT /utf-8 /O2 /W4 ..\tests\test.cpp /Fe:tests.exe
 if errorlevel 1 exit /b 1
 tests.exe
 if errorlevel 1 exit /b 1
)
popd
