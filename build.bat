@echo off
REM ============================================
REM  Thunder Fighter - Build script (MSVC only)
REM  Usage: build.bat
REM  Requires: Visual Studio 2022 (Community/BuildTools)
REM            with "Desktop development with C++"
REM  Libraries: external\SDL2, external\SDL2_ttf,
REM             external\SDL2_image (VC x64 flavor)
REM ============================================
setlocal
cd /d "%~dp0"

set "VCDIR="
for /f "usebackq tokens=*" %%i in (`where /r "C:\Program Files\Microsoft Visual Studio" vcvars64.bat 2^>nul`) do if not defined VCDIR set "VCDIR=%%i"
for /f "usebackq tokens=*" %%i in (`where /r "C:\Program Files (x86)\Microsoft Visual Studio" vcvars64.bat 2^>nul`) do if not defined VCDIR set "VCDIR=%%i"

if not defined VCDIR (
    echo [ERROR] Visual Studio not found.
    echo         Install "Visual Studio 2022 Build Tools" with the
    echo         "Desktop development with C++" workload.
    exit /b 1
)

REM ---- Source layout: prefer src\ subdir, fall back to project root ----
set "SRC=src"
if not exist "%SRC%\main.c" set "SRC=."

set "SDL2=external\SDL2"
set "SDL2TTF=external\SDL2_ttf"
set "SDL2IMG=external\SDL2_image"
if not exist "%SDL2%\include" (
    echo [ERROR] external\SDL2 not found.
    echo         Download the VC x64 dev packages from libsdl.org into external\.
    exit /b 1
)
if not exist "%SDL2TTF%\include" (
    echo [ERROR] external\SDL2_ttf not found.
    exit /b 1
)
if not exist "%SDL2IMG%\include" (
    echo [ERROR] external\SDL2_image not found.
    exit /b 1
)

if not exist build mkdir build

echo [BUILD] Using: %VCDIR%
call "%VCDIR%" >nul

echo [BUILD] Compiling with MSVC...
cl /nologo /W3 /Od /Zi /utf-8 ^
   /I"%SDL2%\include" ^
   /I"%SDL2TTF%\include" ^
   /I"%SDL2IMG%\include" ^
   /Fo"build\\" /Fd"build\\" ^
   %SRC%\main.c %SRC%\game.c %SRC%\object.c %SRC%\logic.c %SRC%\art_sound.c ^
   /Fe:build\thunder_fighter.exe ^
   /link /LIBPATH:"%SDL2%\lib\x64" /LIBPATH:"%SDL2TTF%\lib\x64" /LIBPATH:"%SDL2IMG%\lib\x64" ^
   SDL2.lib SDL2main.lib SDL2_ttf.lib SDL2_image.lib imm32.lib
if %errorlevel% neq 0 (
    echo [ERROR] Build FAILED.
    exit /b 1
)

copy /Y "%SDL2%\lib\x64\SDL2.dll" build\ >nul
copy /Y "%SDL2TTF%\lib\x64\SDL2_ttf.dll" build\ >nul
copy /Y "%SDL2IMG%\lib\x64\SDL2_image.dll" build\ >nul

echo [OK] Build succeeded: build\thunder_fighter.exe
endlocal