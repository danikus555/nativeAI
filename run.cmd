@echo off
setlocal
cd /d "%~dp0"
where cmake >nul 2>nul || (echo CMake and Visual Studio C++ Build Tools required. & exit /b 1)
if not defined VCPKG_ROOT (echo Set VCPKG_ROOT to a local vcpkg installation with zlib installed. & exit /b 1)
cmake -S . -B build-windows -DCMAKE_TOOLCHAIN_FILE="%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" -DBUILD_TESTING=ON
if errorlevel 1 exit /b 1
cmake --build build-windows --config Release
if errorlevel 1 exit /b 1
if "%~1"=="--test" (
  ctest --test-dir build-windows -C Release --output-on-failure
  exit /b
)
if not defined NATIVEAI_ENGINE if exist "%~dp0engine\build\bin\Release\llama-cli.exe" set "NATIVEAI_ENGINE=%~dp0engine\build\bin\Release\llama-cli.exe"
if "%~1"=="" (
  build-windows\Release\nativeai.exe start
  exit /b
)
build-windows\Release\nativeai.exe %*
exit /b
