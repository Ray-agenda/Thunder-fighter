@echo off
REM ============================================
REM  Thunder Fighter - Build script (MSVC)
REM  Usage: build.bat
REM ============================================
setlocal

set "VCDIR=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCDIR%" (
    echo [ERROR] vcvars64.bat not found at:
    echo         %VCDIR%
    echo         Adjust VCDIR in this script to your VS install.
    exit /b 1
)
call "%VCDIR%" >nul

REM External libs live in the parent folder (..\external)
set "SDL2=%CD%\..\external\SDL2"
set "SDL2TTF=%CD%\..\external\SDL2_ttf"
set "SDL2IMAGE=%CD%\..\external\SDL2_image\SDL2_image-2.8.3"

if not exist build mkdir build

echo [BUILD] Compiling...
REM /DSDL_MAIN_HANDLED: main.c has its own main(), don't use SDL2main's main
cl /nologo /W3 /Od /Zi /utf-8 /DSDL_MAIN_HANDLED /Isrc ^
   /I"%SDL2%\include" ^
   /I"%SDL2TTF%\include" ^
   /I"%SDL2IMAGE%\include" ^
   /Fo"build\\" /Fd"build\\" ^
   src\main.c src\game.c src\object.c src\logic.c src\art_sound.c ^
   /Fe:build\thunder_fighter.exe ^
   /link /LIBPATH:"%SDL2%\lib\x64" /LIBPATH:"%SDL2TTF%\lib\x64" /LIBPATH:"%SDL2IMAGE%\lib\x64" ^
   SDL2.lib SDL2_ttf.lib SDL2_image.lib imm32.lib user32.lib gdi32.lib winmm.lib ole32.lib setupapi.lib

if %errorlevel% neq 0 (
    echo [ERROR] Build FAILED.
    exit /b 1
)

REM Copy runtime DLLs next to the exe so it can run
copy /Y "%SDL2%\lib\x64\SDL2.dll" build\ >nul
copy /Y "%SDL2TTF%\lib\x64\SDL2_ttf.dll" build\ >nul
copy /Y "%SDL2IMAGE%\lib\x64\SDL2_image.dll" build\ >nul

REM Copy assets next to the exe
if not exist build\assets mkdir build\assets
copy /Y assets\bg.png build\assets\ >nul 2>nul

echo [OK] Build succeeded: build\thunder_fighter.exe
endlocal
