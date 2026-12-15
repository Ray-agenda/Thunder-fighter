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

set "SDL2=%CD%\external\SDL2"
set "SDL2TTF=%CD%\external\SDL2_ttf"

if not exist build mkdir build

echo [BUILD] Compiling...
cl /nologo /W3 /Od /Zi /utf-8 /Iinclude ^
   /I"%SDL2%\include" ^
   /I"%SDL2TTF%\include" ^
   /Fo"build\\" /Fd"build\\" ^
   src\main.c src\game.c src\object.c src\logic.c src\art_sound.c ^
   /Fe:build\thunder_fighter.exe ^
   /link /LIBPATH:"%SDL2%\lib\x64" /LIBPATH:"%SDL2TTF%\lib\x64" ^
   SDL2.lib SDL2main.lib SDL2_ttf.lib imm32.lib

if %errorlevel% neq 0 (
    echo [ERROR] Build FAILED.
    exit /b 1
)

REM Copy runtime DLLs next to the exe so it can run
copy /Y "%SDL2%\lib\x64\SDL2.dll" build\ >nul
copy /Y "%SDL2TTF%\lib\x64\SDL2_ttf.dll" build\ >nul

echo [OK] Build succeeded: build\thunder_fighter.exe
endlocal