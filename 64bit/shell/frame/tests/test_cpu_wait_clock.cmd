@echo off
rem shell\frame\tests\test_cpu_wait_clock.cmd <outdir> [asan] - builds and runs test_cpu_wait_clock.cpp (ticket 5927): the
rem ring sink's CPU-sync GPU wait with a stand-in GPU and a stand-in clock (no device, no real time), x64 (the server's
rem bitness) and x86 (ring_sink.cpp stays bitness-clean). About 30 s. Exit 0 = both runs passed every check.
rem asan: MSVC /fsanitize=address (/MD; the runtime DLLs copied beside the binaries). Needs VS 2022 (VSDIR overridable).
rem <outdir> on C: or F: (rule 15), e.g. F:\c5-64bit-work\5927\clock. Nothing built is committed.
if /i "%~1"=="-h" goto :usage
if /i "%~1"=="--help" goto :usage
setlocal
set "ROOT=%~dp0.."
set "OUT=%~1"
set "VARIANT=%~2"
if "%OUT%"=="" (echo usage: test_cpu_wait_clock.cmd ^<outdir^> [asan] & exit /b 2)
set "CRT=/MT"
set "SAN="
if /i "%VARIANT%"=="asan" (set "CRT=/MD" & set "SAN=/fsanitize=address")
if not "%VARIANT%"=="" if /i not "%VARIANT%"=="asan" (echo unknown variant "%VARIANT%" & exit /b 2)
set VSCMD_SKIP_SENDTELEMETRY=1
if "%VSDIR%"=="" set "VSDIR=C:\Program Files\Microsoft Visual Studio\2022\Community"
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
for %%d in ("%OUT%\x64" "%OUT%\x86") do if not exist "%%~d" mkdir "%%~d"
set "FLAGS=/nologo /Od /Zi %CRT% %SAN% /W4 /EHsc /std:c++14 /DUNICODE /D_UNICODE /DNOMINMAX /I "%ROOT%\..\common" /I "%ROOT%""
set RC=0
for %%a in (x64 x86) do call :one %%a || set RC=1
if "%RC%"=="0" (echo ALL PASSED) else (echo FAILED)
exit /b %RC%

:one
setlocal
call "%VSDIR%\VC\Auxiliary\Build\vcvarsall.bat" %1 >nul || exit /b 1
echo [%1] build
cl %FLAGS% "%ROOT%\tests\test_cpu_wait_clock.cpp" /Fo"%OUT%\%1\\" /Fd"%OUT%\%1\\" /Fe"%OUT%\%1\test_cpu_wait_clock.exe" /link /DEBUG || exit /b 1
if defined SAN (
  if "%1"=="x64" copy /y "%VCToolsInstallDir%bin\Hostx64\x64\clang_rt.asan_dynamic-x86_64.dll" "%OUT%\%1\" >nul
  if "%1"=="x86" copy /y "%VCToolsInstallDir%bin\Hostx86\x86\clang_rt.asan_dynamic-i386.dll" "%OUT%\%1\" >nul
)
echo [%1] run
"%OUT%\%1\test_cpu_wait_clock.exe"
set E=%ERRORLEVEL%
echo [%1] exit %E%
endlocal & exit /b %E%

:usage
echo usage: shell\frame\tests\test_cpu_wait_clock.cmd ^<outdir^> [asan]
echo   Builds and runs the CPU-sync wait's stand-in clock test (ticket 5927), x64 and x86, into ^<outdir^>\x64 and \x86.
echo   asan    the MSVC /fsanitize=address variant
echo   Exit: 0 every check passed (last line ALL PASSED), 1 a build or a check failed, 2 usage.
exit /b 0
