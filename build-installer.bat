@echo off
setlocal
cd /d %~dp0
echo ============================================
echo  Windows Workspace Settings - installer build
echo ============================================

rem Step 1: publish the app via build.bat (same SDK check and publish
rem logic), without launching it afterwards.
call build.bat nolaunch
if errorlevel 1 goto :failed
if not exist "publish\WindowsWorkspace.exe" goto :failed
if not exist "publish\resources.pri" (
  echo publish\resources.pri is missing, the app would not start.
  goto :failed
)

rem Step 2: find Inno Setup 6 (ISCC.exe), install via winget if missing.
set "ISCC="
call :findiscc
if not defined ISCC (
  echo Inno Setup not found, installing via winget...
  winget install --id JRSoftware.InnoSetup -e --accept-source-agreements --accept-package-agreements
  call :findiscc
)
if not defined ISCC (
  echo Inno Setup still not found. Install it from https://jrsoftware.org/isdl.php and retry.
  goto :failed
)
echo Using Inno Setup: %ISCC%

rem Step 3: Simplified Chinese wizard language file is bundled in the
rem package (installer\ChineseSimplified.isl). No download needed;
rem just verify it exists and is not empty.
if not exist "installer\ChineseSimplified.isl" (
  echo installer\ChineseSimplified.isl is missing. Re-extract the full package and retry.
  goto :failed
)
for %%A in ("installer\ChineseSimplified.isl") do if %%~zA EQU 0 (
  echo installer\ChineseSimplified.isl is empty. Re-extract the full package and retry.
  goto :failed
)
echo Using bundled Simplified Chinese language file.

rem Step 4: compile the installer and verify the output exists.
"%ISCC%" installer.iss
if errorlevel 1 goto :failed
if not exist "output\WindowsWorkspaceSettings-Setup-3.1.75.exe" goto :failed

echo.
echo Installer build succeeded:
echo   %CD%\output\WindowsWorkspaceSettings-Setup-3.1.75.exe
echo Double-click it to install.
pause
endlocal
exit /b 0

:findiscc
if exist "%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe" set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not defined ISCC if exist "%ProgramFiles%\Inno Setup 6\ISCC.exe" set "ISCC=%ProgramFiles%\Inno Setup 6\ISCC.exe"
if not defined ISCC if exist "%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe" set "ISCC=%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe"
if not defined ISCC (
  for /f "delims=" %%I in ('where ISCC.exe 2^>nul') do if not defined ISCC set "ISCC=%%I"
)
exit /b 0

:failed
echo.
echo Installer build failed. Screenshot the error above and send it to Copilot.
pause
endlocal
exit /b 1
