@echo off
setlocal DisableDelayedExpansion
if /I "%~1"=="--test" goto tests
if exist "%~dp0PORTABLE.txt" goto portable
set "BIN=%~dp0build-windows\Release\nativeai.exe"
if not exist "%BIN%" (
  if not exist "%~dp0build.cmd" (
    echo No binary found. Extract a complete portable package or build from source. 1>&2
    exit /b 1
  )
  call "%~dp0build.cmd"
  if errorlevel 1 exit /b 1
)
if not defined NATIVEAI_ENGINE if exist "%~dp0build-engine-windows\bin\Release\llama-cli.exe" set "NATIVEAI_ENGINE=%~dp0build-engine-windows\bin\Release\llama-cli.exe"
if not defined NATIVEAI_ENGINE if exist "%~dp0engine\build\bin\Release\llama-cli.exe" set "NATIVEAI_ENGINE=%~dp0engine\build\bin\Release\llama-cli.exe"
if not defined NATIVEAI_ENGINE if exist "%~dp0.deps\llama.cpp\build\bin\Release\llama-cli.exe" set "NATIVEAI_ENGINE=%~dp0.deps\llama.cpp\build\bin\Release\llama-cli.exe"
goto launch
:portable
set "BIN=%~dp0bin\nativeai.exe"
set "NATIVEAI_ENGINE=%~dp0bin\llama-cli.exe"
set "NATIVEAI_METAL_ENGINE="
if not exist "%BIN%" goto incomplete
if not exist "%NATIVEAI_ENGINE%" goto incomplete
:launch
if /I "%~1"=="gui" (
  echo GUI is currently macOS-only; use CLI. 1>&2
  exit /b 1
)
"%BIN%" %*
exit /b %errorlevel%
:incomplete
echo Incomplete portable package; extract a complete archive. 1>&2
exit /b 1
:tests
if not "%~2"=="" exit /b 2
if not exist "%~dp0test.cmd" (
  echo Developer tests require a source checkout and test.cmd. 1>&2
  exit /b 2
)
call "%~dp0test.cmd"
exit /b %errorlevel%
