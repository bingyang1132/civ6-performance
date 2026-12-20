# 文明6性能优化（完整版） / Civ6 Performance (Full)

[中文](#中文) | [English](#english)

## 中文

第二个条目“文明6性能优化（完整版）”0.2.2 的生成说明。创意工坊：<https://steamcommunity.com/sharedfiles/filedetails/?id=3856548507>
压缩包：[Releases](https://github.com/bingyang1132/civ6-performance/releases) 里的 `Civ6PerformancePlugins-0.2.2.zip`。

**0.2.2：恢复“跳过替你白算的巨作摆放”（本仓库自己的插件 Civ6Perf_GameCore 0.2.2，和 0.1.x 相同的做法，
不改变游戏结果）；Civ6DllMods 基础插件仍暂时移除。** 0.2.0 中人物颜色异常、边境线异常和联机进封建时代崩溃来自基础插件的两个模块
（UnlockModelLimit：DX11 缓冲区没有释放，句柄耗尽；GreatWorkOptimizer：跳过与否不确定，联机不同步），已提交修复给作者
（<https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7>）。作者发布修复版后再加回，届时城市扫图和同步表提速一起回来。

完整版由三部分组成：

| 部分 | 来源 | 在模组里的位置 |
|---|---|---|
| 兼容版的全部 Lua/SQL | 本仓库 [`Civ6Performance/`](../Civ6Performance)，**逐字节相同、路径相同**（发布脚本从同一份源生成，检查脚本逐字节核对） | `Civ6Performance_LuaFix.lua`、`SQL/`、`UI/FrontEnd/LoadSaveMenu_Shared.lua` |
| 游戏核心插件 Civ6Perf_GameCore 0.2.2（只有 SkipHumanGreatWorks） | 本文件夹的 [`GameCore/`](GameCore)：源码、离线测试和 `build.ps1`（`/Brepro`，可逐字节复现：DLL sha256 `3b1d2805f8791b41867ea66ef4c4340a521747a7c63e66bd11377dedd113f8af`）；设置文件 [`Civ6Perf_GameCore.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/GameCore/Civ6Perf_GameCore.ini) | `Binaries/Win64/Plugins/GameCore/Civ6Perf_GameCore.dll`、`.ini` |
| Civ6DllLoader 1.5.5 的薄壳和加载器本体 | [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) 官方发布包，原样，经作者同意随附（见 [`THIRD_PARTY_Civ6DllLoader.txt`](Civ6PerformancePlugins/THIRD_PARTY_Civ6DllLoader.txt)） | `Binaries/Win64/GameCore_XP2_Shell_FinalRelease.dll`、`Binaries/Win64/Civ6DllLoader.runtime.dll` |

本文件夹里的 [`Civ6PerformancePlugins/`](Civ6PerformancePlugins) 是模组自己的文本文件（modinfo、自动安装加载器的 `Config.sql`、标记文件、说明、
插件的 ini、`SHA256SUMS.txt`），不含二进制文件，也不重复兼容版的 Lua/SQL。

**游戏核心插件做什么**：游戏每回合会替人类玩家也跑一遍“巨作收藏分析”（`AI::CultureAi_GreatWorks::Execute`，AI 自动摆放巨作的搜索；
作者的和而不同后期存档上每回合 94–160 s），算出的方案对人类从不执行。插件对人类只调用 `CalculateGreatWorkValues` 并设置这项任务的
完成标记（原版在这项分析结尾做的同一步），跳过搜索本身；AI 玩家不变，结果与原版相同。这一项是 Civ6DllMods 的 GreatWorkOptimizer
先做的；本插件是 0.1.x 同名插件的同一做法，源码由 [`archive/plugins/`](../archive/plugins/README.md) 里的 0.1.x 源码生成，
去掉了城市扫图的代码（那一项归基础插件的 CityPlotScan）。另一个插件已经挂在同一地址时，本插件让出并写日志。
构建：`GameCore\build.ps1 -Sdk <含 HookAPI.h 的文件夹> [-Test]`（需要 Visual Studio 2022 Build Tools 和 Civ6DllLoader 1.5.5
的 `HookAPI.h`，它不在本仓库里）。

**两个条目二选一，不要同时启用两个。** 优先用完整版；如果遇到兼容性问题（例如崩溃，或导致其他模组失效），改用兼容版。
两个 modinfo 都用 `<Blocks>` 声明对方，但实测有的环境下仍能同时启用两个。完整版的 Lua/SQL 组件还带
`criteria="Civ6PerformanceFull_CompatibleEditionNotInUse"`（`<ModInUse inverse="1">7598d7cd-22e8-4756-9794-d38aee9c9743</ModInUse>`），本意是兼容版正在使用时这些组件不执行；
两个同时启用时这条后备是否生效，还没有在游戏里验证过。

0.2.0 随附 Civ6DllMods 基础插件（1.0.0.4），0.1.x 自己的两个插件（Civ6Perf_GameCore、Civ6Perf_SyncFix）那时不再发布：
它们的三项功能都在基础插件里（GreatWorkOptimizer 是 Civ6DllMods 先做的；CityPlotScan、SyncArchiveIndex 由本仓库作者移植进去）。
0.2.1 紧急移除了基础插件；0.2.2 只把巨作一项用自己的插件补回来。0.1.x 两个插件的源码归档在
[`archive/plugins/`](../archive/plugins/README.md)。

## English

How item 2, "Civ6 Performance (Full)" 0.2.2, is put together. Steam Workshop: <https://steamcommunity.com/sharedfiles/filedetails/?id=3856548507>
Zip: `Civ6PerformancePlugins-0.2.2.zip` on the [Releases](https://github.com/bingyang1132/civ6-performance/releases) page.

**0.2.2: the skip of the great-work placement computed for you for nothing is back (this repository's own plugin
Civ6Perf_GameCore 0.2.2, the same method as 0.1.x, game results unchanged); the Civ6DllMods base plugin is still
temporarily removed.** The wrong character colours, broken borders and multiplayer crash on entering the Medieval Era in
0.2.0 came from two of its modules (UnlockModelLimit: DX11 buffers never released, handle exhaustion; GreatWorkOptimizer:
nondeterministic skip, multiplayer desync); a fix was sent to its authors (<https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7>). It comes back once they
publish the fixed release, together with the city scan and sync table speed-ups.

The full edition has three parts:

| Part | Source | Place in the mod |
|---|---|---|
| All Lua/SQL of the Compatible edition | [`Civ6Performance/`](../Civ6Performance) of this repository, **byte-identical, same paths** (generated from the same source by the release script, compared byte by byte by the checks) | `Civ6Performance_LuaFix.lua`, `SQL/`, `UI/FrontEnd/LoadSaveMenu_Shared.lua` |
| GameCore plugin Civ6Perf_GameCore 0.2.2 (SkipHumanGreatWorks only) | [`GameCore/`](GameCore) in this folder: source, offline test and `build.ps1` (`/Brepro`, reproducible byte for byte: DLL sha256 `3b1d2805f8791b41867ea66ef4c4340a521747a7c63e66bd11377dedd113f8af`); settings file [`Civ6Perf_GameCore.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/GameCore/Civ6Perf_GameCore.ini) | `Binaries/Win64/Plugins/GameCore/Civ6Perf_GameCore.dll`, `.ini` |
| Shell and runtime of Civ6DllLoader 1.5.5 | official release of [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader), unchanged, included with its author's permission (see [`THIRD_PARTY_Civ6DllLoader.txt`](Civ6PerformancePlugins/THIRD_PARTY_Civ6DllLoader.txt)) | `Binaries/Win64/GameCore_XP2_Shell_FinalRelease.dll`, `Binaries/Win64/Civ6DllLoader.runtime.dll` |

[`Civ6PerformancePlugins/`](Civ6PerformancePlugins) in this folder holds the mod's own text files (modinfo, the `Config.sql` that installs the
loader, the marker file, the readme, the plugin's ini, `SHA256SUMS.txt`); no binaries, and not a second copy of the
Compatible edition's Lua/SQL.

**What the GameCore plugin does**: every turn the game also runs the "great work collection analysis" for human players
(`AI::CultureAi_GreatWorks::Execute`, the AI's great-work placement search; 94-160 s per turn on the author's late-game HD save)
and never applies its result to a human. For humans the plugin only calls `CalculateGreatWorkValues` and sets the job's
done flag (the same step the base game does at the end of that analysis) and skips the search itself; AI players are
unchanged and results equal the base game's. The GreatWorkOptimizer of Civ6DllMods did this first; this plugin uses the
same method as the plugin of the same name in 0.1.x, and its source is generated from the 0.1.x source in
[`archive/plugins/`](../archive/plugins/README.md) with the city-scan code left out (that job belongs to the base plugin's
CityPlotScan). If another plugin already hooks the same address, this plugin steps back and logs it.
Build: `GameCore\build.ps1 -Sdk <folder with HookAPI.h> [-Test]` (needs Visual Studio 2022 Build Tools and `HookAPI.h` of
Civ6DllLoader 1.5.5, which is not part of this repository).

**Use one of the two items; do not enable both.** Prefer the Full edition; if it causes compatibility problems (for example
a crash, or another mod stops working), use the Compatible edition instead. Both modinfo files declare `<Blocks>` for the
other one, but in a test both could still be enabled. The full edition's Lua/SQL components also carry
`criteria="Civ6PerformanceFull_CompatibleEditionNotInUse"` (`<ModInUse inverse="1">7598d7cd-22e8-4756-9794-d38aee9c9743</ModInUse>`), meant to keep them from running while the
Compatible edition is in use; whether this fallback works with both enabled has not been tested in game.

0.2.0 bundled the Civ6DllMods base plugin (1.0.0.4), and the two plugins of 0.1.x (Civ6Perf_GameCore, Civ6Perf_SyncFix)
were no longer released then: their three functions are in the base plugin (GreatWorkOptimizer was done first by
Civ6DllMods; CityPlotScan and SyncArchiveIndex were ported there by this repository's author). 0.2.1 removed the base
plugin as a hotfix; 0.2.2 brings back only the great-work skip, with our own plugin. The source of the two 0.1.x
plugins is archived in [`archive/plugins/`](../archive/plugins/README.md).
