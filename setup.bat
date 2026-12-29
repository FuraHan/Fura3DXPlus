@echo off
rem Unified Fura3DXPlus setup & builder (Windows)
rem Finds (or installs) Python 3, then launches setup.py (Data only / Platform build(s) only / Both / Tools).
cd /d "%~dp0"
title Fura3DXPlus Setup

if not exist "setup.py" (
  echo [ERROR] setup.py not found! Make sure you downloaded and extracted the full repository.
  echo.
  pause
  exit /b 1
)

set "PY="
if exist ".super3dx\venv\Scripts\python.exe" set PY=".super3dx\venv\Scripts\python.exe"
if not defined PY python --version >nul 2>nul && set "PY=python"
if not defined PY py -3 --version >nul 2>nul && set "PY=py -3"
if not defined PY if exist "%LOCALAPPDATA%\Programs\Python\Python312\python.exe" set PY="%LOCALAPPDATA%\Programs\Python\Python312\python.exe"
if defined PY goto run

echo [ERROR] Python 3 is not installed on this PC. Fura3DXPlus needs it to run setup.
where winget >nul 2>nul
if errorlevel 1 (
  echo.
  echo Please install Python 3 from https://www.python.org/downloads/ ^(tick "Add python.exe to PATH"^) and double-click this file again.
  pause
  exit /b 1
)

choice /m "Install Python 3.12 now with winget (free, from the Microsoft/Python catalogue)"
if errorlevel 2 (
  echo Okay. Install Python 3 from https://www.python.org/downloads/ and double-click this file again.
  pause
  exit /b 1
)

winget install -e --id Python.Python.3.12 --scope user --accept-package-agreements --accept-source-agreements
if exist "%LOCALAPPDATA%\Programs\Python\Python312\python.exe" set PY="%LOCALAPPDATA%\Programs\Python\Python312\python.exe"
if not defined PY (
  echo.
  echo Python was installed, but I cannot find it yet. Close this window and double-click setup.bat again.
  pause
  exit /b 1
)

:run
if not "%~1"=="" goto run_cli
rem The Setup app needs Python too, and looks for it on the PATH: a Python installed a moment ago is not on this window's yet
set "PATH=%PATH%;%LOCALAPPDATA%\Programs\Python\Python312"
if exist "Fura3DXPlus-Setup.exe" ( start "" "Fura3DXPlus-Setup.exe" & exit /b 0 )
if exist "output\Fura3DXPlus-Setup.exe" ( start "" "output\Fura3DXPlus-Setup.exe" & exit /b 0 )
if exist "target\release\Fura3DXPlus-Setup.exe" ( start "" "target\release\Fura3DXPlus-Setup.exe" & exit /b 0 )
:run_cli
rem (setup.py has no --cli: it only means "no window")
if "%~1"=="--cli" ( %PY% setup.py & echo. & pause & exit /b )
(
  %PY% setup.py %*
  echo.
  pause
  exit /b
)
