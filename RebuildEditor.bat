@echo off
setlocal EnableExtensions
REM =============================================================================
REM Rebuild gameBaseEditor against Epic UE 5.3.2 and verify UnrealEditor.modules
REM
REM Root cause of "modules missing / different engine version":
REM   1) Editor left open while compiling -> Live Coding / Hot Reload writes
REM      UnrealEditor-*-0001.dll and rewrites UnrealEditor.modules to those names
REM   2) Next launch looks for -0001.dll (or wrong BuildId) -> missing modules dialog
REM
REM This script: kill editor (optional), delete patch DLLs, full -Rebuild, verify.
REM =============================================================================

set "ENGINE=D:\ProgramFiles\Epic Games\UE_5.3"
set "PROJECT_DIR=%~dp0"
set "PROJECT=%PROJECT_DIR%gameBase.uproject"
set "EXPECTED_BUILDID=27405482"
REM UBT's link step needs mt.exe (Windows SDK manifest tool). On this machine
REM the SDK bin folder is not on PATH, so link.exe fails with "mt.exe not found"
REM unless we prepend it here. Verified 2026-12-06 during the module-rebuild fix.
set "WINSDK_BIN=C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64"
if exist "%WINSDK_BIN%\mt.exe" set "PATH=%WINSDK_BIN%;%PATH%"
set "UBT=%ENGINE%\Engine\Build\BatchFiles\Build.bat"
set "KILL_EDITOR=0"

if /I "%~1"=="/kill" set "KILL_EDITOR=1"
if /I "%~1"=="-kill" set "KILL_EDITOR=1"

echo.
echo === RebuildEditor ===
echo Engine:  %ENGINE%
echo Project: %PROJECT%
echo Expect BuildId: %EXPECTED_BUILDID% (UE 5.3.2 CompatibleChangelist)
echo.

if not exist "%UBT%" (
  echo ERROR: Build.bat not found at "%UBT%"
  echo Fix ENGINE path in this script to your UE 5.3.2 install.
  exit /b 1
)
if not exist "%PROJECT%" (
  echo ERROR: gameBase.uproject not found next to this script.
  exit /b 1
)

tasklist /FI "IMAGENAME eq UnrealEditor.exe" 2>nul | find /I "UnrealEditor.exe" >nul
if not errorlevel 1 (
  if "%KILL_EDITOR%"=="1" (
    echo [0/4] Stopping UnrealEditor.exe ...
    taskkill /F /IM UnrealEditor.exe >nul 2>&1
    taskkill /F /IM CrashReportClient.exe >nul 2>&1
    timeout /t 3 /nobreak >nul
  ) else (
    echo ERROR: UnrealEditor.exe is still running.
    echo Close the editor, OR run:  RebuildEditor.bat /kill
    echo Rebuilding with the editor open creates -0001.dll patches and breaks .modules.
    exit /b 2
  )
)

tasklist /FI "IMAGENAME eq UnrealEditor.exe" 2>nul | find /I "UnrealEditor.exe" >nul
if not errorlevel 1 (
  echo ERROR: UnrealEditor.exe still running after kill attempt.
  exit /b 2
)

echo [1/4] Cleaning Live Coding / Hot Reload patch binaries ...
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$n=0; Get-ChildItem -LiteralPath '%PROJECT_DIR%Binaries','%PROJECT_DIR%Plugins' -Recurse -File -ErrorAction SilentlyContinue | Where-Object { $_.Name -match 'UnrealEditor-.+-\d{4}\.(dll|pdb)$' } | ForEach-Object { Remove-Item -LiteralPath $_.FullName -Force -ErrorAction SilentlyContinue; $n++ }; Write-Host ('  Removed ' + $n + ' patch file(s).')"

echo [2/4] Building gameBaseEditor Win64 Development -Rebuild ...
call "%UBT%" gameBaseEditor Win64 Development -Project="%PROJECT%" -WaitMutex -FromMsBuild -Rebuild
if errorlevel 1 (
  echo ERROR: UBT rebuild failed.
  exit /b 3
)

echo.
echo [3/4] Rewriting UnrealEditor.modules to canonical DLL names + BuildId ...
powershell -NoProfile -ExecutionPolicy Bypass -File "%PROJECT_DIR%Scripts\WriteEditorModules.ps1" -ProjectDir "%PROJECT_DIR%" -BuildId "%EXPECTED_BUILDID%"
if errorlevel 1 (
  echo ERROR: Failed to write UnrealEditor.modules
  exit /b 4
)

echo.
echo [4/4] Verifying UnrealEditor.modules BuildId ...
set "FAIL=0"
call :CheckModules "%PROJECT_DIR%Binaries\Win64\UnrealEditor.modules" gameBase
call :CheckModules "%PROJECT_DIR%Plugins\AIUEBridge\Binaries\Win64\UnrealEditor.modules" AIUEBridge
call :CheckModules "%PROJECT_DIR%Plugins\BlueprintWebSocket_5.3\Binaries\Win64\UnrealEditor.modules" BlueprintWebSocket
call :CheckModules "%PROJECT_DIR%Plugins\CesiumVegetation\Binaries\Win64\UnrealEditor.modules" CesiumVegetation
call :CheckModules "%PROJECT_DIR%Plugins\CesiumBuildingGenerator\Binaries\Win64\UnrealEditor.modules" CesiumBuildingGenerator

if not "%FAIL%"=="0" (
  echo.
  echo ERROR: Module manifest check failed. Do not open the editor yet.
  exit /b 5
)

echo.
echo OK - all modules report BuildId %EXPECTED_BUILDID% with canonical DLL names.
echo Open gameBase.uproject with UE 5.3.2 now.
echo After C++ changes: close editor, then run RebuildEditor.bat /kill
exit /b 0

:CheckModules
set "MODFILE=%~1"
set "LABEL=%~2"
if not exist "%MODFILE%" (
  echo   FAIL: missing %MODFILE%
  set "FAIL=1"
  goto :eof
)
findstr /C:"\"BuildId\": \"%EXPECTED_BUILDID%\"" "%MODFILE%" >nul
if errorlevel 1 (
  echo   FAIL: %LABEL% BuildId mismatch in %MODFILE%
  type "%MODFILE%"
  set "FAIL=1"
) else (
  findstr /C:"-000" "%MODFILE%" >nul
  if not errorlevel 1 (
    echo   FAIL: %LABEL% still references a hot-reload -000N.dll
    type "%MODFILE%"
    set "FAIL=1"
  ) else (
    echo   OK: %LABEL% BuildId=%EXPECTED_BUILDID%
  )
)
goto :eof
