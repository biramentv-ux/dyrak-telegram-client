@echo off
setlocal
set "ROOT=%~dp0.."
set "PATH=%ROOT%\build\phase0-deps\ucrt64\bin;C:\msys64\ucrt64\bin;%PATH%"
if not exist "%ROOT%\build\phase0-native\tc_phase0.exe" (
  echo Phase 0 has not been built.
  pause
  exit /b 1
)
if /I "%~1"=="--probe" goto probe
"%ROOT%\build\phase0-native\tc_phase0.exe" --local-login phase0-test
echo.
pause
exit /b
:probe
"%ROOT%\build\phase0-native\tc_phase0.exe" --probe
exit /b %errorlevel%
