@echo off
rem Builds Pet Chirp Settings (Release) with Visual Studio's bundled CMake + Ninja, then runs the tests.
setlocal
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS (echo No Visual Studio with the C++ tools found & exit /b 1)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set PATH=%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%
cd /d "%~dp0"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release >nul || exit /b 1
cmake --build build || exit /b 1
echo --- unit tests
build\PetChirpTests.exe || exit /b 1
echo --- resolve test (the game's exe, by search alone)
set "CDEXE=C:\Program Files (x86)\Steam\steamapps\common\Crimson Desert\bin64\CrimsonDesert.exe"
if exist "%CDEXE%" (build\PetChirpResolveTest.exe "%CDEXE%" || exit /b 1) else (echo skipped: "%CDEXE%" not found)
echo All done.
