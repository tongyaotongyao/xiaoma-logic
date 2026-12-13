@echo off
setlocal
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
if not defined UE_ROOT set "UE_ROOT=D:\Epic Games\UE_5.5"
if not defined XIAOMA_PREVIEW_DIR set "XIAOMA_PREVIEW_DIR=%ROOT%\Previews"
set "EDITOR=%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
set "OUT=%XIAOMA_PREVIEW_DIR%"
if not exist "%EDITOR%" (
    echo UnrealEditor-Cmd.exe not found. Set UE_ROOT to your UE 5.5 installation.
    exit /b 1
)
if not exist "%OUT%\." (
    mkdir "%OUT%" || exit /b 1
)

call :capture p6_menu 1.0 || exit /b 1
call :capture latest_levels 1.0 "-AutoScreen=LevelSelect" || exit /b 1
call :capture lvl13_board 1.0 "-AutoLevel=13" || exit /b 1
call :capture lvl13_overview 1.0 "-AutoLevel=13" -Overview || exit /b 1
call :capture lvl18_bridge 1.0 "-AutoLevel=18" || exit /b 1
call :capture lvl21_gate 1.0 "-AutoLevel=21" || exit /b 1
call :capture p6_settings 1.0 "-AutoScreen=Settings" || exit /b 1
call :capture p6_won 0.85 "-AutoLevel=13" "-AutoScreen=Won" || exit /b 1

echo Captures saved to "%OUT%".
if /I not "%~1"=="--nopause" pause
exit /b 0

:capture
echo Capturing %~1...
"%EDITOR%" "%ROOT%\XiaomaLogic.uproject" -game -UserDir="%ROOT%\Saved\Showcase" -ShotOut="%OUT%\%~1.png" -ShotDelay=%~2 -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900 -unattended -nopause -nosplash %~3 %~4
if errorlevel 1 exit /b 1
if not exist "%OUT%\%~1.png" (
    echo Capture missing: "%OUT%\%~1.png"
    exit /b 1
)
exit /b 0
