@echo off
setlocal EnableExtensions DisableDelayedExpansion
rem Usage: scripts\build_mingw.bat [mingwBinPath]
set "ROOT=%~dp0.."
set "MINGW_BIN=C:\Users\User\Projects\smallTools\x86_64-16.2.0-release-posix-seh-ucrt-rt_v14-rev1\mingw64\bin"
if not "%~1"=="" set "MINGW_BIN=%~1"
if not exist "%MINGW_BIN%\g++.exe" (
  echo MinGW g++.exe not found: "%MINGW_BIN%" 1>&2
  exit /b 1
)
if not exist "%MINGW_BIN%\mingw32-make.exe" (
  echo MinGW mingw32-make.exe not found: "%MINGW_BIN%" 1>&2
  exit /b 1
)
set "BUILD_DIR=%ROOT%\out\build\x64-mingw"
if not "%~2"=="" (
  echo Usage: scripts\build_mingw.bat [mingwBinPath] 1>&2
  exit /b 2
)
set "CMAKE_EXE="
for /f "delims=" %%I in ('where cmake.exe 2^>nul') do if not defined CMAKE_EXE set "CMAKE_EXE=%%I"
if not defined CMAKE_EXE (
  echo CMake not found. 1>&2
  exit /b 1
)
for %%I in ("%CMAKE_EXE%") do set "CMAKE_BIN=%%~dpI"
rem Avoid sh.exe from Git/MSYS in PATH: MinGW Makefiles uses cmd.exe.
set "PATH=%MINGW_BIN%;%CMAKE_BIN%;%SystemRoot%\System32;%SystemRoot%;%SystemRoot%\System32\WindowsPowerShell\v1.0"
"%MINGW_BIN%\g++.exe" --version
if errorlevel 1 exit /b 1
set "MINGW_CMAKE=%MINGW_BIN:\=/%"
set "WINRT_CMAKE=%WEATHER_CPPWINRT_INCLUDE:\=/%"
"%CMAKE_EXE%" -S "%ROOT%" -B "%BUILD_DIR%" -G "MinGW Makefiles" "-DCMAKE_CXX_COMPILER:FILEPATH=%MINGW_CMAKE%/g++.exe" "-DCMAKE_MAKE_PROGRAM:FILEPATH=%MINGW_CMAKE%/mingw32-make.exe" "-DCMAKE_RC_COMPILER:FILEPATH=%MINGW_CMAKE%/windres.exe" "-DWEATHER_CPPWINRT_INCLUDE:PATH=%WINRT_CMAKE%" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DWEATHER_BUILD_MODULAR=ON
if errorlevel 1 exit /b 1
"%CMAKE_EXE%" --build "%BUILD_DIR%" --parallel 2
if errorlevel 1 exit /b 1
"%CMAKE_BIN%ctest.exe" --test-dir "%BUILD_DIR%" -C Release --output-on-failure --no-tests=error
exit /b %errorlevel%
