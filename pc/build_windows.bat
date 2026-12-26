@echo off
rem SPDX-License-Identifier: GPL-3.0-only
rem Doble clic para compilar con las ROMs de rom\, o "build_windows.bat --sin-rom" desde una consola.
rem Necesita MSYS2 (https://www.msys2.org) en C:\msys64, o en la carpeta que diga la variable MSYS2.
setlocal
if "%MSYS2%"=="" set "MSYS2=C:\msys64"
if not exist "%MSYS2%\usr\bin\bash.exe" (
    echo ERROR: no encuentro MSYS2 en %MSYS2%. Instalalo desde https://www.msys2.org
    pause
    exit /b 1
)
cd /d "%~dp0.."
set MSYSTEM=UCRT64
set CHERE_INVOKING=1
"%MSYS2%\usr\bin\bash.exe" -lc "bash pc/build_windows.sh %*"
set CODIGO=%ERRORLEVEL%
pause
exit /b %CODIGO%
