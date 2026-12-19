@echo off
REM Hollowroot build -> release\Hollowroot.exe (also runs the self-test). Full log: build.log
setlocal
cd /d "%~dp0"
set LOG=%~dp0build.log
echo Hollowroot build %date% %time% > "%LOG%"

REM Find cmake: PATH first, then the copy bundled with Visual Studio
set "CMAKE=cmake"
where cmake >nul 2>nul && goto :havecmake
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR goto :nocmake
set "CMAKE=%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" goto :nocmake
:havecmake
echo Using cmake: %CMAKE%
echo Using cmake: %CMAKE% >> "%LOG%"

"%CMAKE%" -S . -B build >> "%LOG%" 2>&1 || goto :fail
echo [1/3] configured
"%CMAKE%" --build build --config Release >> "%LOG%" 2>&1 || goto :fail
echo [2/3] release built
"%CMAKE%" --build build --config Debug >> "%LOG%" 2>&1 || goto :fail
build\Debug\Hollowroot.exe --selftest >> "%LOG%" 2>&1 || goto :fail
echo [3/3] self-test passed
if not exist release mkdir release
copy /y build\Release\Hollowroot.exe release\Hollowroot.exe >nul || goto :fail
if exist assets\sprites xcopy /E /I /Y /Q assets\sprites release\assets\sprites >nul

if exist assets\hero xcopy /E /I /Y /Q assets\hero release\assets\hero >nul || goto :fail
if exist assets\creatures xcopy /E /I /Y /Q assets\creatures release\assets\creatures >nul
if exist assets\sfx xcopy /E /I /Y /Q assets\sfx release\assets\sfx >nul
if exist assets\fonts xcopy /E /I /Y /Q assets\fonts release\assets\fonts >nul
if exist assets\music xcopy /E /I /Y /Q assets\music release\assets\music >nul
if exist assets\icons xcopy /E /I /Y /Q assets\icons release\assets\icons >nul
if exist assets\ui xcopy /E /I /Y /Q assets\ui release\assets\ui >nul || goto :fail
copy /Y CREDITS.md release\CREDITS.md >nul || goto :fail
echo BUILD OK: release\Hollowroot.exe
echo BUILD OK >> "%LOG%"
if not "%1"=="nopause" pause
exit /b 0
:nocmake
echo CMake not found. Install CMake (cmake.org) or the Visual Studio "C++ CMake tools" component.
echo CMake not found >> "%LOG%"
:fail
echo BUILD FAILED - see build.log
echo BUILD FAILED >> "%LOG%"
if not "%1"=="nopause" pause
exit /b 1
