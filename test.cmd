@echo off
setlocal
cd /d "%~dp0"
if "%ZIG%"=="" set "ZIG=zig"
set "FLAGS=-std=c++17 -O1 -fno-exceptions -fno-rtti -nostdlib++"
set "LIBS=-luser32 -lgdi32 -limm32 -lole32 -loleaut32 -loleacc -luuid -lshell32 -ladvapi32"
"%ZIG%" c++ %FLAGS% tests.cpp -o tests.exe || exit /b 1
.\tests.exe || exit /b 1
"%ZIG%" c++ %FLAGS% menu_tests.cpp -o menu_tests.exe %LIBS% || exit /b 1
.\menu_tests.exe || exit /b 1
"%ZIG%" c++ %FLAGS% login_tests.cpp -o login_tests.exe %LIBS% || exit /b 1
.\login_tests.exe || exit /b 1
echo All tests passed.

