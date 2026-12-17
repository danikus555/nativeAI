@echo off
setlocal DisableDelayedExpansion
if not "%~1"=="" exit /b 2
call "%~dp0build.cmd"
if errorlevel 1 exit /b 1
ctest --test-dir "%~dp0build-windows" -C Release --output-on-failure
exit /b %errorlevel%
