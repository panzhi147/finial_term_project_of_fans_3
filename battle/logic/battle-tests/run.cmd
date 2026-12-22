@echo off
setlocal
cd /d "%~dp0"
python run_tests.py --open %*
set "code=%errorlevel%"
if "%code%"=="2" pause
if %code% GTR 3 pause
exit /b %code%
