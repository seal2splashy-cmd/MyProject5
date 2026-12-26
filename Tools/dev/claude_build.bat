@echo off
rem Written by Claude for MyProject5. Double-click to run. Output goes to Saved\Logs\claude_build.log.
setlocal
set "PROJ=%~dp0..\.."
pushd "%PROJ%"
set "PROJ=%CD%"
if "%UE_ROOT%"=="" set "UE_ROOT=C:\Program Files\Epic Games\UE_5.9"
if not exist Saved\Logs mkdir Saved\Logs
set "LOG=%PROJ%\Saved\Logs\claude_build.log"
echo [%date% %time%] start > "%LOG%"
git pull --ff-only >> "%LOG%" 2>&1
echo PULL_EXIT=%ERRORLEVEL% >> "%LOG%"
git log --oneline -1 >> "%LOG%" 2>&1
rem Full build of the EDITOR target. Close Unreal first (the script waits up to 2 minutes for it).
set /a N=0
:waitloop
tasklist /FI "IMAGENAME eq UnrealEditor.exe" 2>nul | find /I "UnrealEditor.exe" >nul
if errorlevel 1 goto build
set /a N+=1
if %N% GEQ 24 goto stillopen
timeout /t 5 /nobreak >nul
goto waitloop
:stillopen
echo EDITOR_STILL_OPEN >> "%LOG%"
:build
call "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" MyProject5Editor Win64 Development -Project="%PROJ%\MyProject5.uproject" -WaitMutex -NoHotReloadFromIDE >> "%LOG%" 2>&1
set BE=%ERRORLEVEL%
echo BUILD_EXIT=%BE% >> "%LOG%"
echo [%date% %time%] done >> "%LOG%"
if "%BE%"=="0" start "" "%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe" "%PROJ%\MyProject5.uproject" -log
popd
