@echo off
setlocal
cd /d "%~dp0.."
if not exist "build\server\risk_server.exe" (
    echo Build the project first:
    echo   cmake -S . -B build
    echo   cmake --build build
    exit /b 1
)
build\server\risk_server.exe --port 5555 %*
