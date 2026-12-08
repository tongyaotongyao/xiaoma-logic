@echo off
set "EXE=D:\Agent-workspace\xiaoma-logic\Builds\AdventureLatest\Windows\XiaomaLogic\Binaries\Win64\XiaomaLogic.exe"
set "OUT=D:\Agent-workspace\xiaoma-logic\Previews"

echo [1/5] Capturing Level 13 BoardView (Default)...
"%EXE%" XiaomaLogic -AutoLevel=13 -ShotDelay=1.0 -ShotOut="%OUT%\lvl13_board.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [2/5] Capturing Level 13 Overview (Tab Global View)...
"%EXE%" XiaomaLogic -AutoLevel=13 -Overview -ShotDelay=1.0 -ShotOut="%OUT%\lvl13_overview.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [3/5] Capturing Level 11 BoardView...
"%EXE%" XiaomaLogic -AutoLevel=11 -ShotDelay=1.0 -ShotOut="%OUT%\lvl11.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [4/5] Capturing Level 22 Overview...
"%EXE%" XiaomaLogic -AutoLevel=22 -Overview -ShotDelay=1.0 -ShotOut="%OUT%\lvl22.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo [5/5] Capturing Level 13 Motion/FX Frame...
"%EXE%" XiaomaLogic -AutoLevel=13 -DemoEffects -ShotDelay=1.6 -ShotOut="%OUT%\lvl13_fx.png" -RenderOffScreen -WINDOWED -ResX=1600 -ResY=900

echo Done!
if /I "%~1" NEQ "--nopause" pause
