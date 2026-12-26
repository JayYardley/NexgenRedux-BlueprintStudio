@echo off
setlocal
pushd "%~dp0" || exit /b 1
where cmake >nul 2>&1
if errorlevel 1 (
  echo CMake not found. Install Visual Studio Build Tools with Desktop development with C++ and CMake.
  goto :fail
)
set "NEED_SUBMODULES="
if not exist "NexgenRedux-Media\media\showcase" set "NEED_SUBMODULES=1"
if not exist "engine\third_party\angelscript" set "NEED_SUBMODULES=1"
if defined NEED_SUBMODULES (
  echo Initializing required repository submodules...
  git submodule update --init --recursive engine/third_party NexgenRedux-Media
  if errorlevel 1 goto :fail
)
if not exist "build-studio-local\CMakeCache.txt" (
  echo First build: configuring persistent Visual Studio x64 build directory...
  cmake -S engine -B build-studio-local -A x64
  if errorlevel 1 goto :fail
)
if /I "%~1"=="--configure" (
  cmake -S engine -B build-studio-local
  if errorlevel 1 goto :fail
)
cmake --build build-studio-local --config Release --target blueprint_studio --parallel
if errorlevel 1 goto :fail
set "STUDIO=%CD%\build-studio-local\showcase\Release\nexgen-blueprint-studio.exe"
if not exist "%STUDIO%" goto :fail
echo Built: "%STUDIO%"
if /I "%~1"=="--run" start "" "%STUDIO%"
popd
exit /b 0
:fail
echo Build failed. See the compiler error above.
popd
exit /b 1
