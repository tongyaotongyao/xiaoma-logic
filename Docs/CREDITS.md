# 第三方资产署名与许可清单 (Third-Party Credits & Licenses)

本项目（**XiaomaLogic / 小马逻辑**）在场景美术、道具模型、地面贴图及交互音频中均严格采用开源免版权（CC0 / CC-BY）第三方资产，具体来源与许可证清单如下：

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
