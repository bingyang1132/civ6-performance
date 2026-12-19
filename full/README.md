# 文明6性能优化（完整版） / Civ6 Performance (Full)

[中文](#中文) | [English](#english)

## 中文

第二个条目“文明6性能优化（完整版）”0.2.0 的生成说明。创意工坊：<https://steamcommunity.com/sharedfiles/filedetails/?id=3856548507>
压缩包：[Releases](https://github.com/bingyang1132/civ6-performance/releases) 里的 `Civ6PerformancePlugins-0.2.0.zip`。

完整版由三部分组成，没有本仓库单独维护的代码：

| 部分 | 来源 | 在模组里的位置 |
|---|---|---|
| 兼容版的全部 Lua/SQL | 本仓库 [`Civ6Performance/`](../Civ6Performance)，**逐字节相同、路径相同**（发布脚本从同一份源生成，检查脚本逐字节核对） | `Civ6Performance_LuaFix.lua`、`SQL/`、`UI/FrontEnd/LoadSaveMenu_Shared.lua` |
| Civ6DllMods 基础插件（GameCore 1.0.0.4） | [Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) 的发布包，原样、原文件名，按其作者的分发方式随附（见 [`THIRD_PARTY_Civ6DllMods.txt`](Civ6PerformancePlugins/THIRD_PARTY_Civ6DllMods.txt)） | `Binaries/Win64/Plugins/Global/Civ6BasePlugin_Global.dll`、`Binaries/Win64/Plugins/GameCore/Civ6BasePlugin_GameCore.dll` |
| Civ6DllLoader 1.5.5 的薄壳和加载器本体 | [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) 官方发布包，原样，经作者同意随附（见 [`THIRD_PARTY_Civ6DllLoader.txt`](Civ6PerformancePlugins/THIRD_PARTY_Civ6DllLoader.txt)） | `Binaries/Win64/GameCore_XP2_Shell_FinalRelease.dll`、`Binaries/Win64/Civ6DllLoader.runtime.dll` |

本文件夹里的 [`Civ6PerformancePlugins/`](Civ6PerformancePlugins) 是模组自己的文本文件（modinfo、自动安装加载器的 `Config.sql`、标记文件、说明、
`SHA256SUMS.txt`），不含二进制文件，也不重复兼容版的 Lua/SQL。

**两个条目二选一，不要同时启用两个。** 优先用完整版；如果遇到兼容性问题（例如崩溃，或导致其他模组失效），改用兼容版。
两个 modinfo 都用 `<Blocks>` 声明对方，但实测有的环境下仍能同时启用两个。完整版的 Lua/SQL 组件还带
`criteria="Civ6PerformanceFull_CompatibleEditionNotInUse"`（`<ModInUse inverse="1">7598d7cd-22e8-4756-9794-d38aee9c9743</ModInUse>`），本意是兼容版正在使用时这些组件不执行；
两个同时启用时这条后备是否生效，还没有在游戏里验证过。

0.1.x 版自己的两个插件（Civ6Perf_GameCore、Civ6Perf_SyncFix）从 0.2.0 起不再发布：它们的三项功能都在基础插件里
（GreatWorkOptimizer 是 Civ6DllMods 先做的；CityPlotScan、SyncArchiveIndex 由本仓库作者移植进去）。它们的源码归档在
[`archive/plugins/`](../archive/plugins/README.md)。

## English

How item 2, "Civ6 Performance (Full)" 0.2.0, is put together. Steam Workshop: <https://steamcommunity.com/sharedfiles/filedetails/?id=3856548507>
Zip: `Civ6PerformancePlugins-0.2.0.zip` on the [Releases](https://github.com/bingyang1132/civ6-performance/releases) page.

The full edition has three parts and no code of its own in this repository:

| Part | Source | Place in the mod |
|---|---|---|
| All Lua/SQL of the Compatible edition | [`Civ6Performance/`](../Civ6Performance) of this repository, **byte-identical, same paths** (generated from the same source by the release script, compared byte by byte by the checks) | `Civ6Performance_LuaFix.lua`, `SQL/`, `UI/FrontEnd/LoadSaveMenu_Shared.lua` |
| Civ6DllMods base plugin (GameCore 1.0.0.4) | release of [Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods), unchanged, original file names, included the way its authors distribute it (see [`THIRD_PARTY_Civ6DllMods.txt`](Civ6PerformancePlugins/THIRD_PARTY_Civ6DllMods.txt)) | `Binaries/Win64/Plugins/Global/Civ6BasePlugin_Global.dll`, `Binaries/Win64/Plugins/GameCore/Civ6BasePlugin_GameCore.dll` |
| Shell and runtime of Civ6DllLoader 1.5.5 | official release of [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader), unchanged, included with its author's permission (see [`THIRD_PARTY_Civ6DllLoader.txt`](Civ6PerformancePlugins/THIRD_PARTY_Civ6DllLoader.txt)) | `Binaries/Win64/GameCore_XP2_Shell_FinalRelease.dll`, `Binaries/Win64/Civ6DllLoader.runtime.dll` |

[`Civ6PerformancePlugins/`](Civ6PerformancePlugins) in this folder holds the mod's own text files (modinfo, the `Config.sql` that installs the
loader, the marker file, the readme, `SHA256SUMS.txt`); no binaries, and not a second copy of the Compatible edition's Lua/SQL.

**Use one of the two items; do not enable both.** Prefer the Full edition; if it causes compatibility problems (for example
a crash, or another mod stops working), use the Compatible edition instead. Both modinfo files declare `<Blocks>` for the
other one, but in a test both could still be enabled. The full edition's Lua/SQL components also carry
`criteria="Civ6PerformanceFull_CompatibleEditionNotInUse"` (`<ModInUse inverse="1">7598d7cd-22e8-4756-9794-d38aee9c9743</ModInUse>`), meant to keep them from running while the
Compatible edition is in use; whether this fallback works with both enabled has not been tested in game.

The two plugins of 0.1.x (Civ6Perf_GameCore, Civ6Perf_SyncFix) are no longer released from 0.2.0 on: their three functions
are in the base plugin (GreatWorkOptimizer was done first by Civ6DllMods; CityPlotScan and SyncArchiveIndex were ported
there by this repository's author). Their source is archived in [`archive/plugins/`](../archive/plugins/README.md).
