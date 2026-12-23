@echo off
setlocal
pushd "%~dp0"
if defined VSCMD_VER goto compile
set "VSROOT="
for /f "usebackq delims=" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%V"
if not defined VSROOT (
 echo Visual Studio C++ Build Tools x64 gerekli.
 exit /b 1
)
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
:compile
if not exist bin mkdir bin
rc /nologo /fo bin\app.res app.rc
if errorlevel 1 exit /b 1
cl /nologo /W4 /O2 /MT /EHsc /utf-8 /std:c++17 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /permissive- /Fo:bin\ /Fe:bin\WinFolderView.exe main.cpp bin\app.res user32.lib gdi32.lib shell32.lib shlwapi.lib comctl32.lib ole32.lib uuid.lib dwmapi.lib /link /MANIFEST:EMBED /SUBSYSTEM:WINDOWS /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA
if errorlevel 1 exit /b 1
if /i not "%~1"=="test" exit /b 0
cl /nologo /W4 /O2 /MT /EHsc /utf-8 /std:c++17 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /permissive- /Fo:bin\ /Fe:bin\test.exe test.cpp bin\app.res user32.lib gdi32.lib shell32.lib shlwapi.lib comctl32.lib ole32.lib uuid.lib dwmapi.lib /link /MANIFEST:EMBED /SUBSYSTEM:CONSOLE /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA
if errorlevel 1 exit /b 1
bin\test.exe "%CD%\bin\Deneme-%RANDOM%"
exit /b %errorlevel%
