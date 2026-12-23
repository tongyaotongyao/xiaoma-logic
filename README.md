# 小马逻辑

《小马逻辑》是用 Unreal Engine 5.5.4 开发的 Windows 益智游戏。25 关均使用六色小马。每行、每列、每个色区各放一匹小马，任意两匹小马不能在八个相邻方向上接触。

## 启动与操作

- 从 GitHub 克隆工程后，用 UE 5.5.4 打开 [XiaomaLogic.uproject](XiaomaLogic.uproject) 即可运行主地图 `/Game/Maps/Main`。独立试玩版可用下方命令在本机打包，再运行归档目录内与 `Engine/` 和 `XiaomaLogic/` 同级的 `XiaomaLogic.exe`。
- `WASD` 移动，`E` 交互，`Tab` 切换全局俯瞰，`Z` 撤销，`R` 重开，`Esc` 暂停。集齐本关宝箱可获得第 3 颗星。
- 手动成功召唤会消耗一次额度。第 1–5 关各有 20 次，第 6–10 关各有 18 次，第 11–25 关各有 16 次。撤销会恢复相应次数，续局会保留剩余额度。
- 本机已有 `Releases/Current/Windows/` 时，也可双击 [Launch.bat](Launch.bat) 启动其中的版本。游戏会自动保存进度，排查构建问题时请保留各运行目录中的 `Saved/SaveGames/`。

## 开发、测试与打包

以下命令在项目根目录的 PowerShell 中运行。将引擎路径按本机安装位置调整。

```powershell
$env:UE_ROOT = 'D:\Epic Games\UE_5.5'
git config --local core.quotepath false
& "$env:UE_ROOT\Engine\Build\BatchFiles\Build.bat" XiaomaLogicEditor Win64 Development "-Project=$PWD\XiaomaLogic.uproject" -WaitMutex -FromMsBuild
python Tools/validate_adventure.py --quiet
python -X utf8 -m unittest discover -s Tests -v
& "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\XiaomaLogic.uproject" '-ExecCmds=Automation RunTests XiaomaLogic.Puzzle.AllLevels;Quit' -unattended -nopause -nosplash -nullrhi -stdout
```

打包到 `Releases/` 下的新目录，便于验证后再发布。

```powershell
$release = Join-Path $PWD ('Releases\Win64-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
& "$env:UE_ROOT\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$PWD\XiaomaLogic.uproject" -noP4 -platform=Win64 -clientconfig=Development -cook -build -stage -pak -archive "-archivedirectory=$release" -utf8output -unattended -nopause
```

验证新包后，把旧的 `Releases/Current/` 连同需要保留的存档归入 `Archive/`，再把验收通过的目录命名为 `Current`。当前包的校验清单位于 `Releases/Current/SHA256SUMS.txt`。验收截图用 [Tools/capture_showcase.bat](Tools/capture_showcase.bat) 生成到 `Previews/`。需要同步时单独运行 [sync_to_gemini.bat](sync_to_gemini.bat)。

## 目录索引

| 目录 | 用途 |
| --- | --- |
| `Source/`、`Content/`、`Config/` | C++、UE 资产和工程配置 |
| `Tools/`、`Tests/` | 开发及验收脚本、测试、MCP 运行环境 |
| `ImportSource/`、`downloads/` | 原始模型和第三方素材，`downloads/` 也保留独立的 MCP 仓库 |
| `Releases/` | 本机生成的 Windows 交付包 |
| `Previews/`、`Archive/` | 本机验收证据、打包日志和有保留价值的历史产物 |
| `Saved/`、`Binaries/`、`Build/` | UE 本机状态、编辑器及游戏二进制、打包文件顺序配置 |
| [Docs/](Docs/) | 项目资料、[同学交接](Docs/Team/)和[历史记录](Docs/History/) |

查阅[当前冒险策划](Docs/ADVENTURE_DESIGN.md)、[基础棋盘规则](Docs/GAMEPLAY_RULES.md)、[署名与许可](Docs/CREDITS.md)、[资源清单](Docs/RESOURCE_INVENTORY.md)或 [MCP 配置](Docs/MCP_SETUP.md)。历史构建的原有入口和版次记录见 Git 中的旧版 README。
