@echo off
setlocal
cd /d %~dp0
rem "build.bat nolaunch" only publishes (used by build-installer.bat);
rem double-clicking without arguments keeps the original behaviour:
rem build, then launch the app, pause on failure.
set "NOLAUNCH="
if /i "%~1"=="nolaunch" set "NOLAUNCH=1"
echo ============================================
echo  Windows Workspace Settings - WinUI 3 build
echo ============================================

rem Find a dotnet that actually has an SDK. A bare runtime host in PATH
rem (no SDK) must not win over the real SDK in Program Files.
set "DOTNET="
if exist "%ProgramFiles%\dotnet\dotnet.exe" (
  "%ProgramFiles%\dotnet\dotnet.exe" --list-sdks 2>nul | findstr /R "^8\. ^9\. ^10\." >nul
  if not errorlevel 1 set "DOTNET=%ProgramFiles%\dotnet\dotnet.exe"
)
if not defined DOTNET (
  where dotnet >nul 2>nul
  if not errorlevel 1 (
    dotnet --list-sdks 2>nul | findstr /R "^8\. ^9\. ^10\." >nul
    if not errorlevel 1 set "DOTNET=dotnet"
  )
)
if not defined DOTNET (
  if exist "%USERPROFILE%\.dotnet\dotnet.exe" (
    "%USERPROFILE%\.dotnet\dotnet.exe" --list-sdks 2>nul | findstr /R "^8\. ^9\. ^10\." >nul
    if not errorlevel 1 set "DOTNET=%USERPROFILE%\.dotnet\dotnet.exe"
  )
)
if not defined DOTNET (
  echo No .NET SDK found, installing via winget...
  winget install --id Microsoft.DotNet.SDK.8 -e --accept-source-agreements --accept-package-agreements
  set "DOTNET=%ProgramFiles%\dotnet\dotnet.exe"
)

echo Using: %DOTNET%
"%DOTNET%" --list-sdks
powershell -NoProfile -ExecutionPolicy Bypass -File make-icon.ps1
echo Building WinUI 3 app (first build downloads Windows App SDK, please wait)...
"%DOTNET%" publish SurfaceTabletMode\SurfaceTabletMode.csproj -c Release -r win-x64 -p:Platform=x64 --self-contained true -o publish
if errorlevel 1 goto :failed
if not exist "publish\WindowsWorkspace.exe" goto :failed

echo.
if defined NOLAUNCH (
  echo Build succeeded: publish\WindowsWorkspace.exe
) else (
  echo Build succeeded. Launching...
  start "" publish\WindowsWorkspace.exe
)
endlocal
exit /b 0

:failed
echo.
echo Build failed. Screenshot the error above and send it to Copilot.
if not defined NOLAUNCH pause
endlocal
exit /b 1
