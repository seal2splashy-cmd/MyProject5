@echo off
rem Written by Claude for MyProject5. Double-click to run. Output goes to Saved\Logs\claude_check.log.
setlocal
set "PROJ=%~dp0..\.."
pushd "%PROJ%"
set "PROJ=%CD%"
if "%UE_ROOT%"=="" set "UE_ROOT=C:\Program Files\Epic Games\UE_5.9"
if not exist Saved\Logs mkdir Saved\Logs
set "LOG=%PROJ%\Saved\Logs\claude_check.log"
echo [%date% %time%] start > "%LOG%"
git pull --ff-only >> "%LOG%" 2>&1
echo PULL_EXIT=%ERRORLEVEL% >> "%LOG%"
git log --oneline -1 >> "%LOG%" 2>&1
rem Compile check: builds the GAME target, so the editor can stay open.
call "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" MyProject5 Win64 Development -Project="%PROJ%\MyProject5.uproject" -WaitMutex -NoHotReloadFromIDE >> "%LOG%" 2>&1
echo BUILD_EXIT=%ERRORLEVEL% >> "%LOG%"
echo [%date% %time%] done >> "%LOG%"
popd
