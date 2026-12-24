@echo off
rem Builds, tests and zips the Windows version. Double-click it; Docs\CINQTOP-Setup.md says what to install first.
cd /d "%~dp0.."
powershell -NoProfile -ExecutionPolicy Bypass -File "Tools\ue.ps1" make_windows
pause
