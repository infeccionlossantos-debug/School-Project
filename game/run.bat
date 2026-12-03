@echo off
cd /d "%~dp0"
if not exist build\gallimon.exe (
    call build.bat
    if errorlevel 1 exit /b 1
)
if /I "%~1"=="console" (
    build\gallimon.exe --console %2 %3 %4 %5
) else if /I "%~1"=="--console" (
    build\gallimon.exe %*
) else if /I "%~1"=="--check" (
    build\gallimon.exe %*
) else (
    start "" build\gallimon.exe %*
)
exit /b %ERRORLEVEL%
