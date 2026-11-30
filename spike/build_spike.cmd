@echo off
rem Builds the throwaway spike PetChirpSpike.asi (MinHook compiled from CDGearHideWheel's vendored copy).
setlocal
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set MH=%~dp0..\..\CDGearHideWheel\third_party\minhook
cd /d "%~dp0"
if not exist out mkdir out
cl /nologo /LD /O2 /MT /std:c++20 /EHsc /utf-8 /W3 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /I "%MH%\include" ^
  petchirp_spike.cpp "%MH%\src\buffer.c" "%MH%\src\hook.c" "%MH%\src\trampoline.c" "%MH%\src\hde\hde64.c" ^
  /Fo:out\ /Fe:out\PetChirpSpike.asi /link user32.lib || exit /b 1
echo Built: %~dp0out\PetChirpSpike.asi
