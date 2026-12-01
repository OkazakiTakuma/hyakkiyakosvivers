@echo off
setlocal
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\setup.ps1"
set "setup_exit_code=%ERRORLEVEL%"
if /i not "%~1"=="--no-pause" pause
exit /b %setup_exit_code%
