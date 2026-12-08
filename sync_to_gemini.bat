@echo off
chcp 65001 >nul
setlocal
set "PYTHONUTF8=1"
set "ROOT=%~dp0"
python "%ROOT%Tools\sync_to_gemini.py" %*
endlocal
