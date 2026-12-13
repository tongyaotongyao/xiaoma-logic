@echo off
setlocal
set "GAME_DIR=%~dp0Releases\Current\Windows"
if not exist "%GAME_DIR%\XiaomaLogic.exe" (
    echo Windows build missing: "%GAME_DIR%\XiaomaLogic.exe"
    echo See README.md for packaging instructions.
    exit /b 1
)
start "" /D "%GAME_DIR%" "%GAME_DIR%\XiaomaLogic.exe" %*
exit /b %errorlevel%
