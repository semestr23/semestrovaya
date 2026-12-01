@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build_client_exe.ps1" %*
