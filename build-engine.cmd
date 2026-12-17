@echo off
setlocal DisableDelayedExpansion
if "%~1"=="" goto usage
if not "%~2"=="" goto usage
where cmake >nul 2>nul || exit /b 1
where git >nul 2>nul || exit /b 1
set "SOURCE=%~f1"
rem Require a clean local checkout of the existing approved engine tag.
git -C "%SOURCE%" diff --quiet HEAD -- || (echo Engine source differs from HEAD. 1>&2 & exit /b 1)
for /f %%H in ('git -C "%SOURCE%" rev-parse HEAD') do set "HEAD_SHA=%%H"
for /f %%H in ('git -C "%SOURCE%" rev-parse "refs/tags/b5046^{commit}"') do set "TAG_SHA=%%H"
if not defined HEAD_SHA exit /b 1
if not defined TAG_SHA exit /b 1
if not "%HEAD_SHA%"=="%TAG_SHA%" (echo Expected local llama.cpp b5046 checkout. 1>&2 & exit /b 1)
cmake -S "%SOURCE%" -B "%~dp0build-engine-windows" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded -DGGML_NATIVE=OFF -DGGML_METAL=OFF -DGGML_CUDA=OFF -DGGML_VULKAN=OFF -DLLAMA_CURL=OFF -DBUILD_SHARED_LIBS=OFF -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_SERVER=OFF -DFETCHCONTENT_FULLY_DISCONNECTED=ON
if errorlevel 1 exit /b 1
cmake --build "%~dp0build-engine-windows" --config Release --target llama-cli
if errorlevel 1 exit /b 1
"%~dp0build-engine-windows\bin\Release\llama-cli.exe" --version
exit /b %errorlevel%
:usage
echo Usage: build-engine.cmd PATH_TO_LOCAL_LLAMA_CPP_B5046
exit /b 2
