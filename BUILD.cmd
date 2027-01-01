@echo off
cd /d "%~dp0"
set "CXX=g++"
if exist "C:\msys64\mingw64\bin\g++.exe" set "CXX=C:\msys64\mingw64\bin\g++.exe"
echo Close any running RAFTAAR PRO engine before rebuilding.
"%CXX%" -std=c++17 -O2 -Wall -Wextra -Wpedantic main.cpp -o raftaar_pro.exe -lws2_32 -static
if errorlevel 1 goto fail
raftaar_pro.exe --test
if errorlevel 1 goto fail
echo Build and engine tests passed. Run START-RAFTAAR.cmd.
pause
exit /b 0
:fail
echo Build failed. A modern C++17 MinGW compiler is required.
pause
exit /b 1
