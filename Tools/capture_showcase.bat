@echo off
set "EXE=D:\Agent-workspace\xiaoma-logic\Builds\AdventureLatest\Windows\XiaomaLogic\Binaries\Win64\XiaomaLogic.exe"
set "OUT=D:\Agent-workspace\xiaoma-logic\Previews"

echo [1/5] Capturing Main Menu (Wood Board)...
"%EXE%" XiaomaLogic -ShotDelay=1.0 -ShotOut="%OUT%\p6_menu.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [2/5] Capturing Level 13 BoardView (Default)...
"%EXE%" XiaomaLogic -AutoLevel=13 -ShotDelay=1.0 -ShotOut="%OUT%\lvl13_board.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [3/5] Capturing Level 13 Overview (Tab Global View)...
"%EXE%" XiaomaLogic -AutoLevel=13 -Overview -ShotDelay=1.0 -ShotOut="%OUT%\lvl13_overview.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [4/5] Capturing Settings Modal (Audio Sliders + Controls)...
"%EXE%" XiaomaLogic -AutoScreen=Settings -ShotDelay=1.0 -ShotOut="%OUT%\p6_settings.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [5/5] Capturing Won Celebration Overlay (Stars + Confetti)...
"%EXE%" XiaomaLogic -AutoLevel=13 -AutoScreen=Won -ShotDelay=0.85 -ShotOut="%OUT%\p6_won.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [Sync] Syncing status and screenshots to Gemini Drive...
call "%~dp0..\sync_to_gemini.bat" --quiet

echo Done!
if /I "%~1" NEQ "--nopause" pause
