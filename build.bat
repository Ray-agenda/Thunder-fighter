@echo off
REM ============================================
REM  Thunder Fighter - Build script
REM  Usage: build.bat
REM  - Uses MSVC if Visual Studio is installed
REM  - Otherwise falls back to MSYS2 ucrt64 gcc
REM ============================================
setlocal
cd /d "%~dp0"

set "VCDIR=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
set "MSYS_GCC=C:\msys64\ucrt64\bin\gcc.exe"

REM ---- Source layout: prefer src\ subdir, fall back to project root ----
set "SRC=src"
if not exist "%SRC%\main.c" set "SRC=."

if not exist build mkdir build

if exist "%VCDIR%" goto msvc
if exist "%MSYS_GCC%" goto gcc

echo [ERROR] No compiler found.
echo         Install Visual Studio, or MSYS2 ucrt64 at C:\msys64\ucrt64
exit /b 1

:msvc
call "%VCDIR%" >nul
set "SDL2=external\SDL2"
set "SDL2TTF=external\SDL2_ttf"
if not exist "%SDL2%\include" (
    echo [ERROR] external\SDL2 not found. Adjust paths in this script.
    exit /b 1
)
echo [BUILD] Compiling with MSVC...
cl /nologo /W3 /Od /Zi /utf-8 /Iinclude ^
   /I"%SDL2%\include" ^
   /I"%SDL2TTF%\include" ^
   /Fo"build\\" /Fd"build\\" ^
   %SRC%\main.c %SRC%\game.c %SRC%\object.c %SRC%\logic.c %SRC%\art_sound.c ^
   /Fe:build\thunder_fighter.exe ^
   /link /LIBPATH:"%SDL2%\lib\x64" /LIBPATH:"%SDL2TTF%\lib\x64" ^
   SDL2.lib SDL2main.lib SDL2_ttf.lib imm32.lib
if %errorlevel% neq 0 (
    echo [ERROR] Build FAILED.
    exit /b 1
)
copy /Y "%SDL2%\lib\x64\SDL2.dll" build\ >nul
copy /Y "%SDL2TTF%\lib\x64\SDL2_ttf.dll" build\ >nul
goto done

:gcc
set "PATH=C:\msys64\ucrt64\bin;%PATH%"
echo [BUILD] Compiling with MSYS2 gcc...
gcc -Wall -O2 -o build\thunder_fighter.exe ^
    %SRC%\main.c %SRC%\game.c %SRC%\object.c %SRC%\logic.c %SRC%\art_sound.c ^
    -IC:\msys64\ucrt64\include\SDL2 ^
    -LC:\msys64\ucrt64\lib ^
    -lSDL2 -lSDL2_ttf
if %errorlevel% neq 0 (
    echo [ERROR] Build FAILED.
    exit /b 1
)
goto done

:done
echo [OK] Build succeeded: build\thunder_fighter.exe
endlocal