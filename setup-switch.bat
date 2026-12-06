@echo off
rem Fura3DXPlus - Nintendo Switch setup (Windows)
rem Run this AFTER building the desktop port (setup.bat), or drag-and-drop an existing Fura3DXPlus-* build folder onto this script.
cd /d "%~dp0"
title Fura3DXPlus - Nintendo Switch Setup

set "PY="
if exist ".super3dx\venv\Scripts\python.exe" set "PY=.super3dx\venv\Scripts\python.exe"
if not defined PY python --version >nul 2>&1 && set "PY=python"
if not defined PY py -3 --version >nul 2>&1 && set "PY=py -3"
if not defined PY if exist "%LOCALAPPDATA%\Programs\Python\Python312\python.exe" set PY="%LOCALAPPDATA%\Programs\Python\Python312\python.exe"
if defined PY goto run

echo Python 3 is not installed on this PC. Fura3DXPlus needs it to run Switch setup.
where winget >nul 2>&1
if errorlevel 1 (
    echo.
    echo Please install Python 3 from https://www.python.org/ ^(tick "Add python.exe to PATH"^) and run this again.
    pause
    exit /b 1
)
choice /m "Install Python 3.12 now with winget (free, from the Microsoft/Python catalogue)"
if errorlevel 2 (
    echo Okay. Install Python 3 from https://www.python.org/ and run this again.
    pause
    exit /b 1
)
winget install -e --id Python.Python.3.12 --scope user --accept-package-agreements --accept-source-agreements
if exist "%LOCALAPPDATA%\Programs\Python\Python312\python.exe" set PY="%LOCALAPPDATA%\Programs\Python\Python312\python.exe"
if not defined PY (
    echo.
    echo Python was installed, but is not on PATH yet. Close this window and run setup-switch.bat again.
    pause
    exit /b 1
)

:run
%PY% build.py switch-setup %*
echo.
pause
