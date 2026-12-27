@echo off
setlocal
cd /d "%~dp0"
if "%ZIG%"=="" set "ZIG=zig"
"%ZIG%" c++ -std=c++17 -O2 -g0 -fno-exceptions -fno-rtti -nostdlib++ -municode -Wl,--subsystem,windows main.cpp app.rc -o CaretHint.exe -luser32 -lgdi32 -limm32 -lole32 -loleaut32 -loleacc -luuid -lshell32 -ladvapi32
if not "%errorlevel%"=="0" exit /b 1
echo Built CaretHint.exe
