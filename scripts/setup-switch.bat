@echo off
rem Shortcut to build Nintendo Switch output via the unified setup.py (reuses shared output/data/).
cd /d "%~dp0.."
call setup.bat --mode build --platforms switch %*
