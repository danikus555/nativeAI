@echo off
setlocal DisableDelayedExpansion
if not "%~1"=="" exit /b 2
where cmake >nul 2>nul || (echo Developer build requires local CMake and Visual Studio C++ Build Tools. 1>&2 & exit /b 1)
if not defined VCPKG_ROOT (echo Developer build requires VCPKG_ROOT with zlib already installed. No automatic installation. 1>&2 & exit /b 1)
if not exist "%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" exit /b 1
set "VCPKG_DEFAULT_TRIPLET=x64-windows-static"
if not exist "%VCPKG_ROOT%\installed\%VCPKG_DEFAULT_TRIPLET%\include\zlib.h" (echo Install zlib for the selected triplet explicitly before building. 1>&2 & exit /b 1)
cmake -S "%~dp0." -B "%~dp0build-windows" -A x64 -DCMAKE_TOOLCHAIN_FILE="%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=%VCPKG_DEFAULT_TRIPLET% -DVCPKG_MANIFEST_MODE=OFF -DBUILD_TESTING=ON -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
if errorlevel 1 exit /b 1
cmake --build "%~dp0build-windows" --config Release
exit /b %errorlevel%
