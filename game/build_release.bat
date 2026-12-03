@echo off
setlocal
cd /d "%~dp0"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo No se encontro vswhere.
    exit /b 1
)
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS (
    echo No se encontro MSVC.
    exit /b 1
)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1

if not exist build\release mkdir build\release
if not exist dist\Gallimon mkdir dist\Gallimon

cl /nologo /std:c++20 /EHsc /W4 /utf-8 /O2 /MT /DNDEBUG /DNOMINMAX /I src /Fo:build\release\ /Fe:dist\Gallimon\Gallimon.exe ^
    src\json\Json.cpp src\rng\Rng.cpp src\sim\Formulas.cpp src\sim\Battle.cpp src\data\Catalog.cpp src\data\Demo.cpp src\save\Profile.cpp src\save\Slots.cpp ^
    src\gfx\Renderer.cpp src\gfx\Presentation.cpp src\audio\Audio.cpp src\ui\Widgets.cpp src\app\BattleScreen.cpp src\app\Paths.cpp src\app\UserSettings.cpp src\text\Text.cpp src\app\ConsoleApp.cpp src\app\WindowApp.cpp src\main.cpp ^
    d2d1.lib dwrite.lib windowscodecs.lib ole32.lib user32.lib gdi32.lib winmm.lib xaudio2.lib psapi.lib /link /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup
if errorlevel 1 exit /b 1

robocopy data dist\Gallimon\data /E /NFL /NDL /NJH /NJS /NC /NS
if errorlevel 8 exit /b 1
robocopy assets dist\Gallimon\assets /E /XF *.ps1 /NFL /NDL /NJH /NJS /NC /NS
if errorlevel 8 exit /b 1

echo Distribucion lista: dist\Gallimon\Gallimon.exe
exit /b 0
