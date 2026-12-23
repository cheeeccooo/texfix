@echo off
rem Configura (la prima volta) e compila Texfix per Windows, da qualsiasi terminale. Come build.sh su macOS e Linux.
rem   build.cmd [release^|debug]                    compila (se non dici quale: release)
rem   build.cmd [release^|debug] prove [prova...]   compila e lancia le prove del motore
rem   build.cmd misure [--scrivi]                  compila e misura i tempi di cio' che l'interfaccia rifa' spesso
rem   build.cmd [release^|debug] avvia [cartella]   compila e apre il programma
rem   build.cmd setup                              compila e crea build\Texfix-Setup.exe (vuole Inno Setup)
rem Il programma finisce in build\Release o build\Debug, le cartelle di lavoro di CMake in build\cmake.
setlocal
set "ROOT=%~dp0"
set "CONFIG=Release"
if /i "%~1"=="release" (
  shift /1
) else if /i "%~1"=="debug" (
  set "CONFIG=Debug"
  shift /1
)
set "TREE=%ROOT%build\cmake\%CONFIG%"
set "OUT=%ROOT%build\%CONFIG%"
set "WHAT=%~1"
if not defined WHAT goto :build
if /i "%WHAT%%CONFIG%"=="setupDebug" (
  echo Il Setup si fa solo in release: build.cmd setup
  exit /b 1
)
for %%w in (prove misure avvia setup) do if /i "%WHAT%"=="%%w" goto :known
echo Non conosco "%WHAT%": build.cmd [release^|debug] [prove^|misure^|avvia^|setup]
exit /b 1
:known
if /i "%WHAT%%CONFIG%"=="misureDebug" (
  echo Le misure valgono solo in release: build.cmd misure
  exit /b 1
)

:build
if /i "%WHAT%%CONFIG%"=="setupDebug" (
  echo Il Setup si fa solo in release: build.cmd setup
  exit /b 1
)
rem L'ambiente di MSVC a 64 bit, con CMake e Ninja che arrivano con Visual Studio
if defined VCToolsInstallDir goto :tools
set "VSINSTALL="
for /f "usebackq delims=" %%v in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2^>nul`) do set "VSINSTALL=%%v"
if not defined VSINSTALL (
  echo Manca il compilatore C++ di Visual Studio: lancia install.cmd
  exit /b 1
)
call "%VSINSTALL%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 -no_logo || exit /b 1
:tools
where cmake >nul 2>nul || (
  echo Manca CMake: lancia install.cmd
  exit /b 1
)
if exist "%TREE%\CMakeCache.txt" goto :compile
rem Dove sta Qt: quello indicato con TEXFIX_QT, o quello scaricato da install.cmd in .strumenti\qt
set "QTDIR="
for /f "delims=" %%q in ('dir /b /ad /o-n "%ROOT%.strumenti\qt\*" 2^>nul') do if not defined QTDIR if exist "%ROOT%.strumenti\qt\%%q\msvc2022_64\bin" set "QTDIR=%ROOT%.strumenti\qt\%%q\msvc2022_64"
if defined TEXFIX_QT set "QTDIR=%TEXFIX_QT%"
if not defined QTDIR (
  echo Manca Qt: lancia install.cmd
  exit /b 1
)
rem Con Ninja una ricompilazione senza modifiche e' immediata; se manca va bene il progetto di Visual Studio
set "GENERATOR="
where ninja >nul 2>nul && set "GENERATOR=-G Ninja -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl"
cmake -S "%ROOT%." -B "%TREE%" %GENERATOR% -DCMAKE_BUILD_TYPE=%CONFIG% "-DCMAKE_PREFIX_PATH=%QTDIR%" || exit /b 1

:compile
rem Al massimo 4 processi, come build.sh
if not defined TEXFIX_JOBS set "TEXFIX_JOBS=4"
cmake --build "%TREE%" --config %CONFIG% --parallel %TEXFIX_JOBS% || exit /b 1

if not defined WHAT exit /b 0
if /i "%WHAT%"=="setup" goto :setup
if /i "%WHAT%"=="prove" "%OUT%\texfix_tests.exe" %2 %3 %4 %5 %6 %7 %8 %9
if /i "%WHAT%"=="misure" "%OUT%\texfix_bench.exe" %2 %3 %4 %5 %6 %7 %8 %9
if /i "%WHAT%"=="avvia" start "" "%OUT%\Texfix.exe" %2 %3 %4 %5 %6 %7 %8 %9
exit /b %errorlevel%

:setup
set "ISCC="
for %%d in ("%ProgramFiles(x86)%" "%ProgramFiles%" "%LOCALAPPDATA%\Programs") do if exist "%%~d\Inno Setup 6\ISCC.exe" set "ISCC=%%~d\Inno Setup 6\ISCC.exe"
if defined TEXFIX_ISCC set "ISCC=%TEXFIX_ISCC%"
if not defined ISCC (
  echo Manca Inno Setup: winget install JRSoftware.InnoSetup
  exit /b 1
)
rem La versione sta solo in CMakeLists.txt; le librerie di C++ vanno accanto al programma, chi installa non le deve avere
for /f "tokens=3" %%v in ('findstr /b "project(Texfix" "%ROOT%CMakeLists.txt"') do set "VERSION=%%v"
set "CRT="
for /d %%d in ("%VCToolsRedistDir%x64\Microsoft.VC*.CRT") do set "CRT=%%~d"
if not defined CRT (
  echo Non trovo le librerie di C++ di Visual Studio
  exit /b 1
)
"%ISCC%" /Qp "/DVersion=%VERSION%" "/DCrt=%CRT%" "%ROOT%installer\Texfix.iss"
exit /b %errorlevel%
