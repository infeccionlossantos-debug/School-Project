@echo off
cd /d "%~dp0"
if not exist build\gallimon_test.exe (
    call build.bat
    if errorlevel 1 exit /b 1
)
build\gallimon_test.exe %*
exit /b %ERRORLEVEL%
