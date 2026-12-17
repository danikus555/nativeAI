@echo off
setlocal DisableDelayedExpansion
if "%~1"=="" goto usage
if "%~2"=="" goto usage
if not "%~4"=="" goto usage
if "%~3"=="" (
  powershell.exe -NoProfile -File "%~dp0packaging\package-windows.ps1" -Engine "%~f1" -Notices "%~f2"
) else (
  powershell.exe -NoProfile -File "%~dp0packaging\package-windows.ps1" -Engine "%~f1" -Notices "%~f2" -RuntimeDir "%~f3"
)
exit /b %errorlevel%
:usage
echo Usage: package.cmd CPU_LLAMA_CLI.exe NOTICES_DIR [RUNTIME_DLL_DIR]
exit /b 2
