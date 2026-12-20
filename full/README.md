# 文明6性能优化（完整版） / Civ6 Performance (Full)

[中文](#中文) | [English](#english)

## 中文

第二个条目“文明6性能优化（完整版）”0.2.3 的生成说明。创意工坊：<https://steamcommunity.com/sharedfiles/filedetails/?id=3856548507>
压缩包：[Releases](https://github.com/bingyang1132/civ6-performance/releases) 里的 `Civ6PerformancePlugins-0.2.3.zip`。

**0.2.3：完整版恢复 0.1.x 本仓库自己的三项插件优化（跳过巨作摆放、城市扫图、同步表），插件和 0.1.1 逐字节相同，
不改变游戏结果；Civ6DllMods 基础插件仍暂时移除。** 0.2.0 中人物颜色异常、边境线异常和联机进封建时代崩溃来自基础插件的两个模块
（UnlockModelLimit：DX11 缓冲区没有释放，句柄耗尽；GreatWorkOptimizer：跳过与否不确定，联机不同步），已提交修复给作者
（<https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7>）。作者发布修复版后再考虑加回。

完整版由三部分组成：

| 部分 | 来源 | 在模组里的位置 |
|---|---|---|
| 兼容版的全部 Lua/SQL | 本仓库 [`Civ6Performance/`](../Civ6Performance)，**逐字节相同、路径相同**（发布脚本从同一份源生成，检查脚本逐字节核对） | `Civ6Performance_LuaFix.lua`、`SQL/`、`UI/FrontEnd/LoadSaveMenu_Shared.lua` |
| 本仓库自己的两个插件：Civ6Perf_GameCore（游戏核心插件：SkipHumanGreatWorks、FastPlotChangedRequirement）和 Civ6Perf_SyncFix（全局插件：同步表修复） | 0.1.1 随附的文件，**原样**（文件版本 0.1.0）。源码、离线测试和构建脚本在 [`archive/plugins/`](../archive/plugins/README.md)（`/Brepro`，可逐字节复现这两个 DLL）；设置文件 [`Civ6Perf_GameCore.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/GameCore/Civ6Perf_GameCore.ini)、[`Civ6Perf_SyncFix.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/Global/Civ6Perf_SyncFix.ini) | `Binaries/Win64/Plugins/GameCore/Civ6Perf_GameCore.dll`、`.ini`；`Binaries/Win64/Plugins/Global/Civ6Perf_SyncFix.dll`、`.ini` |
| Civ6DllLoader 1.5.5 的薄壳和加载器本体 | [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) 官方发布包，原样，经作者同意随附（见 [`THIRD_PARTY_Civ6DllLoader.txt`](Civ6PerformancePlugins/THIRD_PARTY_Civ6DllLoader.txt)） | `Binaries/Win64/GameCore_XP2_Shell_FinalRelease.dll`、`Binaries/Win64/Civ6DllLoader.runtime.dll` |

| 插件文件 | sha256（和 0.1.1 相同） |
|---|---|
| `Civ6Perf_GameCore.dll` | `f8ddb7b13b21574280d852b5f7740d3460e3c3e3e473a66dad9857f2862790fd` |
| `Civ6Perf_GameCore.ini` | `a6ccea1dccc255a453366e878de6c7970d28d32211cd25a7c333c642e716b51d` |
| `Civ6Perf_SyncFix.dll` | `42d46af6fedf246e64edc4ce736a0a67e28f4a8511dd8903adf0642d6dcdbedc` |
| `Civ6Perf_SyncFix.ini` | `e35d327bcc5ba3c3a4040ad3d8d211146bec50f31600e6c4e6506104c7e5930a` |

本文件夹里的 [`Civ6PerformancePlugins/`](Civ6PerformancePlugins) 是模组自己的文本文件（modinfo、自动安装加载器的 `Config.sql`、标记文件、说明、
两个插件的 ini、`SHA256SUMS.txt`），不含二进制文件，也不重复兼容版的 Lua/SQL。两个 ini 也是 0.1.1 的原样，文件头写着当时的模组名
“文明6性能优化-可选插件 0.1.1”。

**两个插件做什么**（都不改变游戏结果）：
- SkipHumanGreatWorks：游戏每回合会替人类玩家也跑一遍“巨作收藏分析”（`AI::CultureAi_GreatWorks::Execute`，AI 自动摆放巨作的搜索；
  作者的和而不同后期存档上每回合 94–160 s），算出的方案对人类从不执行。插件对人类只调用 `CalculateGreatWorkValues` 并设置这项任务的
  完成标记（原版在这项分析结尾做的同一步），跳过搜索本身；AI 玩家不变。这一项是 Civ6DllMods 的 GreatWorkOptimizer 先做的。
- FastPlotChangedRequirement（城市扫图）：任何一格的归属或改良变化时，“城市拥有已改良的某资源”条件只用游戏自己的同一个判断检查变化的那一格，
  不再把全图逐格扫一遍；条件更新的次数、顺序和参数与原版相同。
- 同步表修复（Civ6Perf_SyncFix，全局插件，所以齿轮面板里的“启用全局插件”也要勾上）：修改器登记/注销不再沿几万长的链表逐个比较；
  每批开始时整表核对，不一致就关掉快速路径。

另一个插件已经挂在同一地址时，对应的那一项让出并写日志。

**两个条目二选一，不要同时启用两个。** 优先用完整版；如果遇到兼容性问题（例如崩溃，或导致其他模组失效），改用兼容版。
两个 modinfo 都用 `<Blocks>` 声明对方，但实测有的环境下仍能同时启用两个。完整版的 Lua/SQL 组件还带
`criteria="Civ6PerformanceFull_CompatibleEditionNotInUse"`（`<ModInUse inverse="1">7598d7cd-22e8-4756-9794-d38aee9c9743</ModInUse>`），本意是兼容版正在使用时这些组件不执行；
两个同时启用时这条后备是否生效，还没有在游戏里验证过。

经过：0.1.x 随附这两个插件。0.2.0 改为随附 Civ6DllMods 基础插件（1.0.0.4），因为同样的三项功能都在基础插件里（GreatWorkOptimizer
是 Civ6DllMods 先做的；CityPlotScan、SyncArchiveIndex 由本仓库作者移植进去）。0.2.1 紧急移除了基础插件；0.2.2 只用自己的插件补回巨作一项；
0.2.3 把 0.1.1 的两个插件原样放回来。

## English

How item 2, "Civ6 Performance (Full)" 0.2.3, is put together. Steam Workshop: <https://steamcommunity.com/sharedfiles/filedetails/?id=3856548507>
Zip: `Civ6PerformancePlugins-0.2.3.zip` on the [Releases](https://github.com/bingyang1132/civ6-performance/releases) page.

**0.2.3: the Full edition brings back this repository's own three plugin speed-ups of 0.1.x (great-work skip, city scan,
sync table), with plugins byte-identical to 0.1.1, game results unchanged; the Civ6DllMods base plugin is still temporarily
removed.** The wrong character colours, broken borders and multiplayer crash on entering the Medieval Era in 0.2.0 came from
two of its modules (UnlockModelLimit: DX11 buffers never released, handle exhaustion; GreatWorkOptimizer: nondeterministic
skip, multiplayer desync); a fix was sent to its authors (<https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7>). Adding it back will be considered once they
publish the fixed release.

The full edition has three parts:

| Part | Source | Place in the mod |
|---|---|---|
| All Lua/SQL of the Compatible edition | [`Civ6Performance/`](../Civ6Performance) of this repository, **byte-identical, same paths** (generated from the same source by the release script, compared byte by byte by the checks) | `Civ6Performance_LuaFix.lua`, `SQL/`, `UI/FrontEnd/LoadSaveMenu_Shared.lua` |
| This repository's own two plugins: Civ6Perf_GameCore (GameCore plugin: SkipHumanGreatWorks, FastPlotChangedRequirement) and Civ6Perf_SyncFix (Global plugin: sync table fix) | the files shipped with 0.1.1, **unchanged** (file version 0.1.0). Source, offline tests and build scripts: [`archive/plugins/`](../archive/plugins/README.md) (`/Brepro`, rebuilds both DLLs byte for byte); settings files [`Civ6Perf_GameCore.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/GameCore/Civ6Perf_GameCore.ini), [`Civ6Perf_SyncFix.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/Global/Civ6Perf_SyncFix.ini) | `Binaries/Win64/Plugins/GameCore/Civ6Perf_GameCore.dll`, `.ini`; `Binaries/Win64/Plugins/Global/Civ6Perf_SyncFix.dll`, `.ini` |
| Shell and runtime of Civ6DllLoader 1.5.5 | official release of [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader), unchanged, included with its author's permission (see [`THIRD_PARTY_Civ6DllLoader.txt`](Civ6PerformancePlugins/THIRD_PARTY_Civ6DllLoader.txt)) | `Binaries/Win64/GameCore_XP2_Shell_FinalRelease.dll`, `Binaries/Win64/Civ6DllLoader.runtime.dll` |

| Plugin file | sha256 (same as 0.1.1) |
|---|---|
| `Civ6Perf_GameCore.dll` | `f8ddb7b13b21574280d852b5f7740d3460e3c3e3e473a66dad9857f2862790fd` |
| `Civ6Perf_GameCore.ini` | `a6ccea1dccc255a453366e878de6c7970d28d32211cd25a7c333c642e716b51d` |
| `Civ6Perf_SyncFix.dll` | `42d46af6fedf246e64edc4ce736a0a67e28f4a8511dd8903adf0642d6dcdbedc` |
| `Civ6Perf_SyncFix.ini` | `e35d327bcc5ba3c3a4040ad3d8d211146bec50f31600e6c4e6506104c7e5930a` |

[`Civ6PerformancePlugins/`](Civ6PerformancePlugins) in this folder holds the mod's own text files (modinfo, the `Config.sql` that installs the
loader, the marker file, the readme, both plugin inis, `SHA256SUMS.txt`); no binaries, and not a second copy of the
Compatible edition's Lua/SQL. Both inis are also unchanged from 0.1.1; their header names the mod as it was called then,
"Civ6 Performance - Optional Plugins 0.1.1".

**What the two plugins do** (neither changes game results):
- SkipHumanGreatWorks: every turn the game also runs the "great work collection analysis" for human players
  (`AI::CultureAi_GreatWorks::Execute`, the AI's great-work placement search; 94-160 s per turn on the author's late-game HD
  save) and never applies its result to a human. For humans the plugin only calls `CalculateGreatWorkValues` and sets the
  job's done flag (the same step the base game does at the end of that analysis) and skips the search itself; AI players are
  unchanged. The GreatWorkOptimizer of Civ6DllMods did this first.
- FastPlotChangedRequirement (city scan): when a plot changes owner or improvement, "city has improved resource" requirements
  apply the game's own test to the changed plot only instead of scanning the whole map; the requirement updates happen with
  the same count, order and arguments as in the base game.
- Sync table fix (Civ6Perf_SyncFix, Global plugin, which is why "enable global plugins" must be ticked in the gear panel too):
  registering or unregistering a modifier no longer compares along a chain tens of thousands long; a full table check at the
  start of every burst switches the fast path off on any difference.

If another plugin already hooks the same address, that part steps back and logs it.

**Use one of the two items; do not enable both.** Prefer the Full edition; if it causes compatibility problems (for example
a crash, or another mod stops working), use the Compatible edition instead. Both modinfo files declare `<Blocks>` for the
other one, but in a test both could still be enabled. The full edition's Lua/SQL components also carry
`criteria="Civ6PerformanceFull_CompatibleEditionNotInUse"` (`<ModInUse inverse="1">7598d7cd-22e8-4756-9794-d38aee9c9743</ModInUse>`), meant to keep them from running while the
Compatible edition is in use; whether this fallback works with both enabled has not been tested in game.

History: 0.1.x shipped these two plugins. 0.2.0 bundled the Civ6DllMods base plugin (1.0.0.4) instead, because the same three
functions are in it (GreatWorkOptimizer was done first by Civ6DllMods; CityPlotScan and SyncArchiveIndex were ported there by
this repository's author). 0.2.1 removed the base plugin as a hotfix; 0.2.2 brought back only the great-work skip with our own
plugin; 0.2.3 puts the two 0.1.1 plugins back unchanged.
