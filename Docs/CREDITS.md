# 第三方资产署名与许可清单 (Third-Party Credits & Licenses)

《小马逻辑》使用的第三方资产按下表所列条款授权。角色模型和施法动捕另有各自的使用条款。

## 1. 3D 模型与贴图 (Models & Textures)

| 类别 | 资产包 / 资源名称 | 作者 / 来源 | 许可证 | 项目内用途与路径 |
| :--- | :--- | :--- | :--- | :--- |
| **植物与环境** | Stylized Nature MegaKit (`Quaternius`) | Quaternius (https://quaternius.com / Poly Pizza) | CC0 1.0 | 风格化树干与双层簇叶树 (`QTree_1..3`)、灌木 (`QBush`)、花丛、短草叶簇、三叶草与蕨类 (`/Game/Vendor/Quaternius`) |
| **牧场建筑与道具** | Farm Village / Medieval Village MegaKit | Quaternius | CC0 1.0 | 主体农舍、木栅栏、水井、木推车、木桶、干草垛、石板路径 (`/Game/Vendor/FarmVillage`) |
| **角色与小怪骨骼** | KayKit Adventurers 2.0 (`Ranger`) & Character Pack: Skeletons 1.0 (`Skeleton_Rogue`) + `Rig_Medium` 动画集 | Kay Lousberg (https://kaylousberg.com) | CC0 1.0 | 主角骨骼与动作、捣蛋鬼骨骼与动作 (`/Game/Characters`) |
| **现用主角模型** | [Adventurer Girl – Free Stylized Chibi Character (PBR)](https://riftfoundry.itch.io/adventurer-girl-free-stylized-chibi-character-pbr) | Riftfoundry | 免费用于个人及商业项目，作者要求原始资产不得原样转发 | 原始网格与 4K PBR，项目新增蒙皮并适配 KayKit 动作 (`/Game/Characters/Adventurer`) |
| **幻想与通用道具** | KayKit Dungeon / Medieval / Nature Packs | Kay Lousberg (https://kaylousberg.com) | CC0 1.0 | 宝箱、木箱、部分石块与辅助装饰 (`/Game/Vendor/KayKit`) |
| **程序化网格与冰面材质** | 自研 Python 生成网格 (`Apple`, `HintStar`, `WoodBridge`) 与 `M_XiaomaIce` | 本项目原创生成 (`Tools/build_and_import_props.py`) | CC0 / MIT | 3D 苹果、五角星、木桥板与冰面半透白霜材质 (`/Game/Props`, `/Game/Materials`) |
| **风格化细分高模与氛围材质** | Blender 4.0 原创细分平滑模型（`ObsHayBale`, `ObsWoodStump`, `ObsMossRock`, `Clover3D`, `Pony_Blue..Mint`, `ButterflyWingL/Body`, `Petal3D`）及柔和渐变材质 | 本项目原创生成 (`Tools/blender_build_m1_props.py`, `Tools/create_ponies.py`, `Tools/blender_build_m3_fx_meshes.py`) | CC0 / MIT | 牧场障碍物、立体四叶草、高平滑双色六色小马、双翅尾突蝴蝶、飘落花瓣/落叶、半透明浅金指示线与道具径向微光圈 (`/Game/Props`, `/Game/Ponies`, `/Game/Materials`) |
| **角色模型** | Ultimate Stylized Character Pack | Quaternius | CC0 1.0 | 草帽小人主角模型 (`/Game/Vendor/Characters`) |
| **写实高精度草地纹理** | `Grass_005` / `Stylized_Grass` PBR Textures | Poly Haven (https://polyhaven.com) | CC0 1.0 | 地面 PBR 漫反射、法线与粗糙度贴图，以及高密草叶簇纹理 (`/Game/Vendor/PolyHaven`) |

## Adventurer B 版施法动作

- 动捕来自 Rokoko 的 Magic Pack。源文件为 `MagicPack/Mixamo/WandSpells_mixamo.fbx`，预览制作脚本把该文件第 382–502 帧重定向为 B 版。Rokoko 的发布页明确允许在游戏等项目中使用该动捕，包括商业使用。[Rokoko 发布页](https://www.rokoko.com/resources/rokoko-mocap-free-magic-themed-animations)
- 最终制作来源为 `Previews/WandCast/WandCast_ThumbLoop_B.blend`，SHA-256 为 `26a385ada5489a65c71f68ce30d9906247e1eacdb0386d4b6a63a5cc5ecbb38a`。导出包含批准的 B 版姿势、右手和右前臂之间的权重修正，以及完整的 `WandGripRight` 形变。该形变也含预览里的局部腿、脚与髋部修型。
- `Tools/export_adventurer_wand_b.py` 在 Blender 4.0 后台打开该文件后运行，以 `-- <Adventurer.glb> <输出目录>` 指定原角色 GLB 与导出位置。输出为更新后的 `Adventurer.glb`、动画 `Spellcast_WandB.glb` 和抓握坐标 `Spellcast_WandB.json`。将这三项放在 `Content/ImportSource/Characters/Adventurer` 后，用 UE 5.5 的 Python 命令行运行 `Tools/import_adventurer_wand_b.py`。加上 `-WandBValidateOnly` 可检查已保存资产。
- 游戏动画 `/Game/Characters/Adventurer/Spellcast_WandB` 采用预览第 1–58 帧，共 58 个姿势采样，24 fps 下时长为 2.375 秒。出云标记在预览第 44 帧，对应动画时间 43/24 秒。插槽 `WandGrip` 的父骨为 `hand_r`，局部 +Z 指向杖尖。

## 2. 音频与音乐 (Audio & Sound Effects)

| 类别 | 资产名称 / 来源包 | 作者 / 来源 | 许可证 | 项目内用途与路径 |
| :--- | :--- | :--- | :--- | :--- |
| **背景音乐 (BGM)** | `laugos_journey.ogg` (OpenGameArt Music) | `zuujis-cc0/opengameart-music-19` (GitHub / OpenGameArt) | CC0 1.0 | 治愈田园循环背景音乐 (`/Game/Audio/BGM_Pastoral`) |
| **环境底噪 (Ambient)** | `aud_wind_0.mp3` (Drift Audio) | `probably-oxy/drift-audio` (GitHub) | CC0 1.0 | 柔和微风环境底噪 (`/Game/Audio/AMB_MeadowBreeze`) |
| **UI 与交互音效** | Interface Sounds / RPG Audio / Impact Sounds | Kenney (https://kenney.nl/assets) | CC0 1.0 | 走格、推箱、开箱、拾取、滑冰、被撞、召唤小马、轻抚小马、过关、答错、按钮悬停/点击及星级弹出 (`/Game/Audio/SFX_*`) |

## 3. 工程工具与自动化插件

- **Unreal Engine 5.5.4**：引擎运行时、UMG 界面框架与自动化测试框架。
- **ATDev UEMCP (`xiaoma_python`)**：本地开发期 UE 编辑器 Python 远程调度工具。
- **Python 标准库 (`unittest`)**：25 关关卡唯一解、连通性与推理链路自动化校验。

> 注：以上所有 CC0 资产均可在商业与非商业项目中自由修改、分发与打包，无需额外授权费用。
