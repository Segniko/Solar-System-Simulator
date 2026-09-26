@echo off
REM Convenience wrapper so the project can be built by double-clicking.
REM Everything real happens in build.ps1.
REM
REM ===========================================================================
REM WHY THIS FILE EXISTS AT ALL
REM ===========================================================================
REM Double-clicking a .ps1 in Explorer does not run it -- Windows opens it in an
REM editor instead, and by default PowerShell's execution policy would block it
REM even if it did. A .bat file, by contrast, has been directly executable since
REM DOS. So this is a three-line shim whose only job is to launch the real build
REM with the awkward parts handled.
REM
REM   @echo off   stop printing each command before running it. The leading @
REM               suppresses the echo of this very line.
REM   REM         a comment.
REM   setlocal    scope any environment changes to this script, so nothing leaks
REM               back into the calling shell.
REM ===========================================================================
setlocal

REM Hand off to build.ps1 with the two flags that make this reliable:
REM
REM   -NoProfile          skip the user's PowerShell profile. Faster, and a
REM                       personal profile cannot break the build.
REM   -ExecutionPolicy Bypass
REM                       run the script even though the machine-wide policy is
REM                       usually Restricted. Scoped to this one invocation --
REM                       it changes no system setting.
REM   -File "...".ps1     run this script file.
REM
REM   %~dp0   the drive and path of THIS batch file, with a trailing backslash.
REM           Using it means the build works when launched from any directory;
REM           a bare "build.ps1" would only resolve if the current directory
REM           happened to be the project root. (%0 is the script's own path;
REM           ~dp asks for just its drive and directory.)
REM   %*      forward every argument through, so `build.bat -Clean -Run` reaches
REM           build.ps1 intact.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" %*

REM `if errorlevel 1` is the batch idiom for "exit code was 1 OR GREATER", not
REM "equal to 1". build.ps1 signals every failure with `exit 1`, so this catches
REM them all.
REM
REM The pause matters specifically for the double-click case: Explorer closes
REM the console the instant the script ends, and without this the error message
REM would flash past unread.
if errorlevel 1 (
    echo.
    echo Build failed.
    pause
    exit /b 1
)

echo.
echo Run with:  build\SolarSystem.exe
pause
