@echo off
rem Windows: cift tikla, ZL kurulsun
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1"
echo.
pause
