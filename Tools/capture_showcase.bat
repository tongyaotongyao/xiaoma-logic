@echo off
set "EXE=D:\Agent-workspace\xiaoma-logic\Builds\AdventureLatest\Windows\XiaomaLogic\Binaries\Win64\XiaomaLogic.exe"
set "OUT=D:\Agent-workspace\xiaoma-logic\Previews"

echo [1/8] Capturing Main Menu (Wood Board)...
"%EXE%" XiaomaLogic -ShotDelay=1.0 -ShotOut="%OUT%\p6_menu.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [2/8] Capturing Level Select (Wood Board + Stars)...
"%EXE%" XiaomaLogic -AutoScreen=LevelSelect -ShotDelay=1.0 -ShotOut="%OUT%\latest_levels.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [3/8] Capturing Level 13 BoardView (Ranger + SkeletonRogue + Apple/Box)...
"%EXE%" XiaomaLogic -AutoLevel=13 -ShotDelay=1.0 -ShotOut="%OUT%\lvl13_board.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [4/8] Capturing Level 13 Overview (Tab Global View)...
"%EXE%" XiaomaLogic -AutoLevel=13 -Overview -ShotDelay=1.0 -ShotOut="%OUT%\lvl13_overview.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [5/8] Capturing Level 18 Bridge & Ice Mechanics...
"%EXE%" XiaomaLogic -AutoLevel=18 -ShotDelay=1.0 -ShotOut="%OUT%\lvl18_bridge.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [6/8] Capturing Level 21 Gate & Fence Mechanics...
"%EXE%" XiaomaLogic -AutoLevel=21 -ShotDelay=1.0 -ShotOut="%OUT%\lvl21_gate.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [7/8] Capturing Settings Modal (Audio Sliders + Quality + Controls)...
"%EXE%" XiaomaLogic -AutoScreen=Settings -ShotDelay=1.0 -ShotOut="%OUT%\p6_settings.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [8/8] Capturing Won Celebration Overlay (Stars + Confetti + Cheer)...
"%EXE%" XiaomaLogic -AutoLevel=13 -AutoScreen=Won -ShotDelay=0.85 -ShotOut="%OUT%\p6_won.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [Sync] Syncing status and screenshots to Gemini Drive...
call "%~dp0..\sync_to_gemini.bat" --quiet

echo Done!
if /I "%~1" NEQ "--nopause" pause
