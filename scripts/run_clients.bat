@echo off
setlocal
cd /d "%~dp0.."
set "PY=python"
where py >nul 2>nul && set "PY=py -3"
set "PYW=%PY%"
where pythonw >nul 2>nul && set "PYW=pythonw"
start "risk-client-Anna" %PYW% client-python\main.py --host 127.0.0.1 --port 5555 --nick Anna
start "risk-client-Boris" %PYW% client-python\main.py --host 127.0.0.1 --port 5555 --nick Boris
