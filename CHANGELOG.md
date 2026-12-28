# 更新日志 / Changelog

两个条目共用这个仓库。实测数字和条件见 [REPORT.md](REPORT.md)。 / Both items share this repository. Measurements and conditions: [REPORT.md](REPORT.md).

## 完整版 / Full 0.5.0、兼容版 / Compatible 0.5.0（2026-12-27）

- **两个版本都有**：装有地图钉模组 [Detailed Map Tacks](https://steamcommunity.com/sharedfiles/filedetails/?id=2428969051) 时，读档后和每次轮到玩家时不再长时间卡住（`ToolTipLoader_Civ6PerfMapTacks.lua`）。先从全部加成里挑出它需要的那几十条，再由它自己的代码计算，图钉显示的产出不变。第 81、82 回合的和而不同存档：每次轮到玩家时约 10 s → 0.12–0.17 s，读档后约 10 s → 0.15–0.19 s。没有装它时不起作用；它更新后如果工作方式变了，会自动按它原来的方式运行。
- **完整版**：`Civ6Perf_Yields.dll` 更新到 0.2.0，新增两项，**计算结果和原版相同**，可以在 ini 里分别关掉：统计城市改良了几种资源时，城市的地块只走一遍，不再为每种资源各走一遍；计算娱乐带来的宜居度时，先看城市有没有那座建筑，再查建筑资料。在游戏外用游戏自己的 GameCore 跑同一回合，单线程约 31.6 s → 19.4 s；游戏里这些计算大多并行，省得少一些，没有单独测过。第一项只在有“按改良资源种类给产出”的加成时才有用。
- **完整版**：新增全局插件 `Civ6Perf_Terrain.dll` 0.1.0（和 `Civ6Perf_Terrain.ini`）。读档和开局生成地形前，引擎为每一小块地形把全图地块扫描一遍；现在只看附近的地块，选出的地块和顺序不变。巨大地图上约 2 s → 约 2 ms。源码、测试和可复现的构建脚本在 [full/Terrain/](full/Terrain)。
- **两个版本可以同时启用了**：去掉了两个 modinfo 互相的 `<Blocks>` 声明。两个都启用时，完整版跳过和兼容版重复的 Lua/SQL，只加载自己的插件，效果和只用完整版相同（2026-12-25 的实机日志确认）。只需要一个，优先用完整版。
- 其余插件和加载器文件与 0.4.0 相同。联机没有测试过。更新后请完全退出游戏再启动。

- **Both editions**: with the [Detailed Map Tacks](https://steamcommunity.com/sharedfiles/filedetails/?id=2428969051) mod, no more long freeze after loading a save and at the start of each of your turns (`ToolTipLoader_Civ6PerfMapTacks.lua`). The few dozen modifiers that mod needs are picked out of all of them first, then its own code runs on those; the yields on the tacks stay the same. Harmony in Diversity save, turns 81 and 82: about 10 s -> 0.12-0.17 s at each turn start, about 10 s -> 0.15-0.19 s after loading. Does nothing without that mod; if an update changes how it works, it runs the way its author wrote it.
- **Full edition**: `Civ6Perf_Yields.dll` is now 0.2.0 with two more parts, **same computed results as in the original game**, each with its own switch in the ini: to count how many resource types a city has improved, the city's plots are walked once instead of once per resource type; for amenities from entertainment, the city is asked whether it has a building before the building's data is looked up. The same turn run in the game's own GameCore outside the game, on one thread: about 31.6 s -> 19.4 s. In the game most of this work runs in parallel, so the gain is smaller; it was not measured separately. The first part only matters with a bonus that gives yields per improved resource type.
- **Full edition**: new Global plugin `Civ6Perf_Terrain.dll` 0.1.0 (with `Civ6Perf_Terrain.ini`). Before terrain is generated for a loaded save or a new game, the engine scanned every plot of the map for every small piece of terrain; now only the plots nearby are looked at, with the same plots in the same order. About 2 s -> about 2 ms on a huge map. Source, tests and a reproducible build script: [full/Terrain/](full/Terrain).
- **Both editions can now be enabled together**: the `<Blocks>` declarations are gone from both modinfo files. With both enabled, the full edition skips the Lua/SQL it shares with the Compatible edition and loads only its own plugins, with the same effect as the full edition alone (confirmed in an in-game log, 2026-12-25). You only need one; prefer the Full edition.
- The other plugins and the loader files are the same as in 0.4.0. Multiplayer is untested. After updating, quit the game completely and restart.

## 完整版 / Full 0.4.0、兼容版 / Compatible 0.4.0（2026-12-26）

- **完整版**：后期换政策卡、切换政体不再卡住，**计算结果和原版相同**。第 81 回合、21 座城的和而不同存档，从点确认到产出更新：换 1 张政策卡约 47 s → 约 0.3 s；切换政体约 41 s → 约 3.6 s，画面不卡；切换政体后插满空槽约 16 s → 约 1.4 s。条件见 [REPORT.md](REPORT.md) 第 5 节。
- 完整版新增游戏核心插件 `Civ6Perf_Yields.dll` 0.1.0（和 `Civ6Perf_Yields.ini`）：每个加成作用到一座城，引擎都把这座城和玩家的界面数据整份重算一遍，一次切换政体约 1,500 遍，现在同一座城每张卡只算一次（约 67 遍）；引擎计算产出时，把产出提示的每一行按顺序插入列表，原来每插入一行都把后面的每一行反复深复制，现在只移动位置；查找建筑产出加成时，玩家的建筑表整个列表只取一次。源码、地址核对脚本、离线测试和可复现的构建脚本在 [full/Yields/](full/Yields)。每次加载对局时核对涉及的函数，不一致就不挂钩；三项可以在 ini 里分别关掉。DX12 实机测过。
- **两个版本都有**：换政策卡时只提交有变化的槽（`ToolTipLoader_Civ6PerfPolicy.lua`），城市横幅整批只刷新一次（`CityBannerManager_Civ6PerfPolicy.lua`；21 座城：约 1.6 s → 约 0.05 s）。切换政体时的卡顿要用完整版才能解决。
- 兼容版的模组说明更正：完整版不带 Civ6DllMods 基础插件，也不改变游戏结果。
- 其余文件和完整版 0.3.0、兼容版 0.2.0 相同；[Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) 基础插件仍暂时移除（<https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7>）。联机没有测试过，联机时所有人最好用同样的模组。更新后请完全退出游戏再启动。

- **Full edition**: changing policy cards or the government no longer freezes the late game; **computed results are the same as in the original game**. In a turn-81 Harmony in Diversity save with 21 cities, from confirming until the yields are updated: changing one card about 47 s -> about 0.3 s; switching government about 41 s -> about 3.6 s without a freeze; filling the empty slots after that about 16 s -> about 1.4 s. Conditions: [REPORT.md](REPORT.md), section 5.
- New GameCore plugin of the full edition `Civ6Perf_Yields.dll` 0.1.0 (with `Civ6Perf_Yields.ini`): for every bonus applied to a city the engine recomputed all interface data of that city and of the player, about 1,500 times for one government change; now once per city and card (about 67 times). While computing yields the engine inserts every line of the yield tooltips in order, and for every line it used to deep-copy all the lines behind it several times; now they are only moved. For a building's yield bonus the player's building table is fetched once for the whole list. Source, address check, offline test and a reproducible build script are in [full/Yields/](full/Yields). The functions involved are checked whenever a game loads and nothing is hooked on any difference; the three parts can be switched off in the ini. Tested in game on DX12.
- **Both editions**: a policy change sends only the slots that changed (`ToolTipLoader_Civ6PerfPolicy.lua`), and the city banners are redrawn once per batch (`CityBannerManager_Civ6PerfPolicy.lua`; 21 cities: about 1.6 s -> about 0.05 s). The freeze when you switch government needs the full edition.
- The Compatible edition's mod description was corrected: the full edition does not bundle the Civ6DllMods base plugin and does not change game results.
- All other files are the same as in Full 0.3.0 and Compatible 0.2.0; the [Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) base plugin is still temporarily removed (<https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7>). Multiplayer is untested; everyone in a game should use the same mods. After updating, quit the game completely and restart.

## 完整版 / Full 0.3.0（2026-12-22）

- 打开读档页和存档页不再卡住。新增全局插件 `Civ6Perf_SaveList.dll` 0.1.0（和 `Civ6Perf_SaveList.ini`）：引擎读存档列表时，每个存档的头部原来每次只读几个字节（一个存档 7,700 多次 `ReadFile`，全在主线程上），现在一次读 64 KB，仍由引擎自己的代码解析，**存档和列表内容不变，不改变游戏结果**。作者 35–37 个存档：打开一次的卡顿约 1.85 s（一次启动里头一次 2.8–3.1 s）→ 0.04–0.12 s，主菜单、游戏内、“自动存档”列表都有效。云存档不受影响。
- 打开“额外内容”的模组页、启用或停用模组、主菜单点击都更快。新增全局插件 `Civ6Perf_ModQuery.dll` 0.1.0（和 `Civ6Perf_ModQuery.ini`）：界面向模组数据库逐个取值，原来每次查询都单独加锁、解锁，现在一次点击只加一次锁；查找模组属于哪个工坊条目时，跳过路径里两边相同的字符。**查到的内容不变，不改变游戏结果**。作者 220 多个模组：打开模组页约 1.8 s → 0.24 s，启用或停用一个模组 0.45–0.5 s → 约 0.1 s。改过模组后离开模组页仍要 2.5 s 左右（游戏在重新载入所有模组的配置）。
- 源码、地址核对脚本、离线测试和可复现的构建脚本在 [full/SaveList/](full/SaveList) 和 [full/ModQuery/](full/ModQuery)。启动时核对涉及的函数（9 个和 7 个），不一致就不挂钩；在各自的 ini 里设 `Enable=0` 可以单独关掉。DX12 实机测过，DX11 只做过离线测试。
- 需要勾上主菜单齿轮面板里的“启用全局插件”（和以前一样）。更新后请完全退出游戏再启动。
- 其余文件（Civ6Perf_GameCore、Civ6Perf_SyncFix、Lua/SQL、加载器）和 0.2.3 相同；[Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) 基础插件仍暂时移除（<https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7>）。兼容版没有变化。

- Opening the Load and Save pages no longer freezes the game. New Global plugin `Civ6Perf_SaveList.dll` 0.1.0 (with `Civ6Perf_SaveList.ini`): when the engine reads the save list, it used to read every save header a few bytes at a time (more than 7,700 `ReadFile` calls per save, all on the main thread); now it is read 64 KB at a time and still parsed by the engine's own code. **Saves, the list and game results are unchanged.** With the author's 35-37 saves the freeze of one opening went from about 1.85 s (2.8-3.1 s for the first one of a session) to 0.04-0.12 s, in the main menu, in game and for the autosave list. Cloud saves are not affected.
- The Mods page in Additional Content opens faster, and so are enabling or disabling a mod and main menu clicks. New Global plugin `Civ6Perf_ModQuery.dll` 0.1.0 (with `Civ6Perf_ModQuery.ini`): the interface asks the mod database for one value at a time, and every query used to lock and unlock the file by itself; now one click takes one lock. When the Workshop item of a mod is looked up, characters that are identical in both paths are skipped. **The answers and game results are unchanged.** With the author's 220+ mods: opening the Mods page about 1.8 s -> 0.24 s, enabling or disabling a mod 0.45-0.5 s -> about 0.1 s. Leaving the Mods page after changing mods still takes about 2.5 s (the game reloads the configuration of all mods).
- Source, address check, offline test and reproducible build scripts are in [full/SaveList/](full/SaveList) and [full/ModQuery/](full/ModQuery). The functions involved (9 and 7) are checked at start and nothing is hooked on any difference; `Enable=0` in its ini switches just that plugin off. Tested in game on DX12; DX11 was tested offline only.
- "Enable global plugins" must be ticked in the main-menu gear panel (as before). After updating, quit the game completely and restart.
- All other files (Civ6Perf_GameCore, Civ6Perf_SyncFix, Lua/SQL, the loader) are the same as in 0.2.3; the [Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) base plugin is still temporarily removed (<https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7>). The Compatible edition is unchanged.

## 完整版 / Full 0.2.3（2026-12-20）

- 完整版恢复 0.1.x 本项目自己的三项插件优化：随附 0.1.1 的 `Civ6Perf_GameCore.dll`（SkipHumanGreatWorks 跳过替人类白算的巨作搜索 + FastPlotChangedRequirement 城市扫图）和 `Civ6Perf_SyncFix.dll`（同步表修复，全局插件），连同两个 ini，**四个文件和 0.1.1 逐字节相同**（没有重新编译）。后期回合和读档提速全部回来（实测见 README 和 [REPORT.md](REPORT.md)，都是这两个插件 0.1.x 时的数字），**不改变游戏结果**。源码在 [archive/plugins/](archive/plugins/README.md)，可逐字节复现这两个 DLL；0.2.2 的 `full/GameCore/` 不再需要，已删除。
- 0.2.2 的单项 Civ6Perf_GameCore 0.2.2 不再随附（同名文件，由 0.1.1 的版本取代，后者也包含巨作一项）。
- 因为又有全局插件，主菜单齿轮面板里的“启用全局插件”和“启用游戏核心插件”两项都要勾上。
- [Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) 基础插件仍暂时移除（修复已提交给作者：<https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7>），作者发布修复版后再考虑加回。Lua/SQL 和加载器（Civ6DllLoader 1.5.5）与 0.2.0/0.2.2 相同。兼容版仍是 0.2.0，没有变化。更新后请完全退出游戏再启动。

- The Full edition brings back this project's own three plugin speed-ups of 0.1.x: it ships `Civ6Perf_GameCore.dll` (SkipHumanGreatWorks, skipping the great-work search the game runs for the human for nothing, + FastPlotChangedRequirement, the city scan) and `Civ6Perf_SyncFix.dll` (sync table fix, Global plugin) of 0.1.1 with their two inis, **all four files byte-identical to 0.1.1** (not rebuilt). The late-game turn and save loading speed-ups are all back (measurements in the README and [REPORT.md](REPORT.md), all taken with these two plugins in 0.1.x), and **game results are unchanged**. Their source is in [archive/plugins/](archive/plugins/README.md) and rebuilds both DLLs byte for byte; the `full/GameCore/` folder of 0.2.2 is no longer needed and was removed.
- The single-function Civ6Perf_GameCore 0.2.2 of 0.2.2 is no longer shipped (same file name; replaced by the 0.1.1 version, which includes the great-work skip too).
- With a Global plugin again, both "enable global plugins" and "enable GameCore plugins" must be ticked in the main-menu gear panel.
- The [Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) base plugin is still temporarily removed (a fix was sent to its authors: <https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7>); adding it back will be considered once they publish the fixed release. Lua/SQL and the loader (Civ6DllLoader 1.5.5) are the same as in 0.2.0/0.2.2. The Compatible edition stays 0.2.0, unchanged. After updating, quit the game completely and restart.

## 完整版 / Full 0.2.2（2026-12-20）

- 恢复“跳过替你白算的巨作摆放”：随附本项目自己的游戏核心插件 `Civ6Perf_GameCore.dll` 0.2.2（和 `Civ6Perf_GameCore.ini`），只有一项 SkipHumanGreatWorks，和 0.1.x 相同的做法：对人类玩家只调用 `CalculateGreatWorkValues` 并设置任务完成标记，跳过巨作搜索；AI 不变，**游戏结果与原版相同**。源码、离线测试和可复现的构建脚本在 [full/GameCore/](full/README.md)。这一项是 Civ6DllMods 的 GreatWorkOptimizer 先做的。
- [Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) 基础插件仍暂时移除：0.2.0 中人物颜色异常、边境线异常和联机进封建时代崩溃来自基础插件的两个模块（UnlockModelLimit：DX11 缓冲区没有释放，句柄耗尽；GreatWorkOptimizer：跳过与否不确定，联机不同步），修复已提交给作者（<https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7>）。作者发布修复版后再加回，届时城市扫图和同步表提速一起回来。
- 现在的完整版不改变游戏结果。Lua/SQL 和加载器（Civ6DllLoader 1.5.5）与 0.2.0 相同。兼容版仍是 0.2.0，没有变化。
- 实机测试（和 0.2.2 相同组成）：单人 21 回合，没有报错；没有玩到封建时代，联机没有测试。更新后请完全退出游戏再启动。

- The skip of the great-work placement computed for you for nothing is back: the mod bundles this project's own GameCore plugin `Civ6Perf_GameCore.dll` 0.2.2 (with `Civ6Perf_GameCore.ini`), one function, SkipHumanGreatWorks, the same method as 0.1.x: for human players it only calls `CalculateGreatWorkValues` and sets the job's done flag, skipping the great-work search; AI unchanged, **game results the same as in the base game**. Source, offline test and a reproducible build script are in [full/GameCore/](full/README.md). The GreatWorkOptimizer of Civ6DllMods did this first.
- The [Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) base plugin is still temporarily removed: the wrong character colours, broken borders and multiplayer crash on entering the Medieval Era in 0.2.0 came from two of its modules (UnlockModelLimit: DX11 buffers never released, handle exhaustion; GreatWorkOptimizer: nondeterministic skip, multiplayer desync); a fix was sent to its authors (<https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7>). It comes back once they publish the fixed release, together with the city scan and sync table speed-ups.
- The Full edition currently does not change game results. Lua/SQL and the loader (Civ6DllLoader 1.5.5) are the same as in 0.2.0. The Compatible edition stays 0.2.0, unchanged.
- In-game test (same set of files as 0.2.2): 21 turns single player, no errors; the Medieval Era was not reached, multiplayer not tested. After updating, quit the game completely and restart.

## 完整版 / Full 0.2.1（紧急更新 / hotfix, 2026-12-19）

- 暂时移除 Civ6DllMods 基础插件（两个 DLL 和 `THIRD_PARTY_Civ6DllMods.txt`）：有玩家反馈启用后人物颜色异常、边境线异常，以及联机进入封建时代时崩溃。完整版这时的效果与兼容版相同（读档页、开局加载、和而不同 Lua 修复仍在）。只在创意工坊更新，没有单独的压缩包。
- The Civ6DllMods base plugin (both DLLs and `THIRD_PARTY_Civ6DllMods.txt`) was temporarily removed: players reported wrong character colours, broken borders and a multiplayer crash on entering the Medieval Era. The Full edition then had the same effect as the Compatible edition (load screen, faster mod loading, HD Lua fix). Workshop update only, no separate zip.

## 0.2.0（两个条目 / both items, 2026-12-19）

两个条目改成同一个模组的两个版本，**二选一**：

- **文明6性能优化（兼容版）**（原“文明6性能优化”，同一个创意工坊条目、同一个模组 id）：
  - 只改了名字和说明，Lua/SQL 与 0.1.1 逐字节相同，游戏里的效果不变。仍然不需要加载器，不改变游戏结果，可以和替换游戏核心的 DLL 模组同时使用。
  - modinfo 新增 `<Blocks>`，声明和完整版互斥（有的环境下仍能同时启用两个，请只启用一个）。
- **文明6性能优化（完整版）**（原“文明6性能优化-可选插件”，同一个创意工坊条目、同一个模组 id）：
  - 现在包含兼容版的全部 Lua/SQL（逐字节相同），可以单独使用，不再需要另一个条目。
  - 去掉了自己的两个插件 Civ6Perf_GameCore、Civ6Perf_SyncFix，改为随附 [Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) 1.0.0.4 的基础插件（`Civ6BasePlugin_Global.dll` 1.0.0.2、`Civ6BasePlugin_GameCore.dll` 1.0.0.4，原样、原文件名，按其作者的分发方式随附）。三项性能功能都在基础插件里：GreatWorkOptimizer（Civ6DllMods 先做的）、CityPlotScan 和 SyncArchiveIndex（由本项目的两个插件移植过去）。两个插件的源码归档在 [archive/plugins/](archive/plugins/README.md)。
  - 基础插件还修复了原版的若干缺陷，并为模组作者补充接口。**缺陷修复会改变游戏结果**，联机时所有人必须用同一版本。模组仍是 `AffectsSavedGames=0`：存档不依赖它，随时可以停用，只是同一个存档开不开它，之后的进程可能不同。
  - 加载器 Civ6DllLoader 1.5.5 照旧随附、首次开局自动安装。
- **不要同时启用两个**。优先用完整版；如果遇到兼容性问题（例如崩溃，或导致其他模组失效），改用兼容版。
- **以前两个都订阅的玩家**：更新后在“额外内容”里停用（或退订）兼容版，只留完整版；想继续用兼容版的，停用完整版。

The two items are now two editions of one mod; **use one of them**:

- **Civ6 Performance (Compatible)** (formerly "Civ6 Performance"; same Workshop item, same mod id):
  - Name and description only; the Lua/SQL files are byte-identical to 0.1.1, so the in-game effect is unchanged. Still no loader, game results unchanged, works together with DLL mods that replace the GameCore.
  - The modinfo now declares `<Blocks>` for the full edition (some setups still allow enabling both; enable only one).
- **Civ6 Performance (Full)** (formerly "Civ6 Performance - Optional Plugins"; same Workshop item, same mod id):
  - Now contains all Lua/SQL of the Compatible edition (byte-identical) and works on its own; the other item is no longer needed.
  - Our own two plugins Civ6Perf_GameCore and Civ6Perf_SyncFix are gone; instead the mod bundles the base plugin of [Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) 1.0.0.4 (`Civ6BasePlugin_Global.dll` 1.0.0.2, `Civ6BasePlugin_GameCore.dll` 1.0.0.4, unchanged, original file names, included the way its authors distribute it). The three performance functions are in the base plugin: GreatWorkOptimizer (done first by Civ6DllMods), CityPlotScan and SyncArchiveIndex (ported there from this project's two plugins). The source of the two plugins is archived in [archive/plugins/](archive/plugins/README.md).
  - The base plugin also fixes several base-game bugs and adds interfaces for mod authors. **The bug fixes change game results**, and everyone in a multiplayer game must use the same version. The mod is still `AffectsSavedGames=0`: saves do not depend on it and it can be disabled any time, but the same save may play out differently with and without it.
  - The loader Civ6DllLoader 1.5.5 is still included and installs itself in the first game.
- **Do not enable both.** Prefer the Full edition; if it causes compatibility problems (for example a crash, or another mod stops working), use the Compatible edition instead.
- **Subscribed to both before?** After the update, disable (or unsubscribe from) the Compatible edition in Additional Content and keep the full edition; to stay with the Compatible edition, disable the full edition instead.

## 文明6性能优化 / Civ6 Performance（0.1.x，现为兼容版 / now the Compatible edition）

### 0.1.1（2026-12-15）

- 只改了工坊和模组里的说明文字（可选插件现在自带加载器；去掉“预发布”）。游戏里的效果和 0.1.0 完全一样。
- Description text only (the optional plugins now include the loader; "pre-release" removed). The in-game effect is the same as 0.1.0.

### 0.1.0（预发布 / pre-release, 2026-12-14）

- 第一版，合并三个已在游戏里验证过的部分：
  - 加载加速：模组应用期间临时建 8 个数据库索引，结束时删除。作者电脑上（和而不同全套）开新局的模组组件应用 25.2 s → 10.9 s，两局导出的玩法数据库 0 差异。
  - 读档/存档页：替换 `LoadSaveMenu_Shared.lua`，点选存档 1.3–1.5 s → 低于 0.4 s；存档列出已卸载模组时允许点“加载”（原版没有反应）。
  - 和而不同 Lua 修复（新）：BinaryCompress 只写变化的地块属性位。作者的后期存档第 80 回合人类回合开始的 Lua 时间 15.1 s → 5.7 s；各轮测试的玩家统计数据逐项相同。没有和而不同时什么都不做。
- “数据不变”（含行序）只对和而不同全套和风云变幻原版两种模组组合验证过。没有在多人游戏里测试过。
- First release, combining three parts verified in game:
  - Faster loading: 8 temporary database indexes while mods are applied, dropped at the end. On the author's PC (full Harmony in Diversity) applying mod components for a new game went from 25.2 s to 10.9 s; the exported gameplay databases of the two games are identical.
  - Load/Save screens: replacement `LoadSaveMenu_Shared.lua`; clicking a save 1.3–1.5 s -> under 0.4 s; the Load button now works when a save lists an uninstalled mod (it did nothing before).
  - Harmony in Diversity Lua fix (new): BinaryCompress writes only the plot-property bits that change. Turn 80 of the author's late-game save: Lua time at the human turn start 15.1 s -> 5.7 s; player statistics of the test runs identical. Does nothing without Harmony in Diversity.
- "No data change" (row order included) was verified for two mod sets only: full Harmony in Diversity and vanilla Gathering Storm. Not tested in multiplayer.

## 文明6性能优化-可选插件 / Civ6 Performance - Optional Plugins（0.1.x，现为完整版 / now the full edition）

### 0.1.1（2026-12-15）

- 现在自带 Civ6DllLoader 1.5.5 的薄壳和 runtime（官方原文件，未改动，经加载器作者许可随附）：订阅、启用后开一局，加载器就会自动装好，不用再手动安装。
  - 为此加了一个游戏内不做任何事的组件（只导入一个文本文件），这样开局时本模组会留在生效的模组列表里，安装加载器的那条数据库语句才会执行。
  - 手动安装步骤仍保留在说明里，自动安装不成功时可以用。
  - 两个插件 DLL 与 0.1.0 相同（同一 sha256）。
- Now includes the Civ6DllLoader 1.5.5 shell and runtime (official files, unchanged, included with the loader author's permission): subscribe, enable, start a game, and the loader installs itself; no manual install needed.
  - For this the mod gained an in-game component that does nothing (it only imports a text file), so the mod stays in the game's active mod list at game start and the database statement that installs the loader runs.
  - The manual install steps are still in the description, as a fallback if the automatic install does not work.
  - The two plugin DLLs are the same as in 0.1.0 (same sha256).

### 0.1.0（预发布 / pre-release, 2026-12-14）

- 第一版，需要 Civ6DllLoader 1.5.5：SkipHumanGreatWorks、FastPlotChangedRequirement（GameCore 插件）和同步表修复（全局插件）。
  - SkipHumanGreatWorks 跳过替人类跑的巨作搜索。这一项 Civ6DllMods 的 GreatWorkOptimizer 已经做过，本插件为没装它的玩家重复；两者都装时本项让出。作者的后期存档第 80 回合实测这项搜索单次 93.9 s。
  - FastPlotChangedRequirement 和同步表修复是新的：作者的后期存档第 81 回合的 GameCore 时间 57.8 s → 33.5 s（57.8 s 是巨作跳过和第一个条目的 Lua 修复同开时测的），读档 143 s → 79 s。
  - 校验模式 500,000 次和约 74,000 次比较 0 不一致。没有在多人游戏里测试过。
- First release, requires Civ6DllLoader 1.5.5: SkipHumanGreatWorks, FastPlotChangedRequirement (GameCore plugin) and the sync table fix (Global plugin).
  - SkipHumanGreatWorks skips the great-work search the game runs for humans. The GreatWorkOptimizer of Civ6DllMods already does this; this plugin repeats it for players who don't run Civ6DllMods and yields when both are installed. One run of that search took 93.9 s on turn 80 of the author's late-game save.
  - FastPlotChangedRequirement and the sync table fix are new: GameCore time of turn 81 on the author's late-game save 57.8 s -> 33.5 s (the 57.8 s was measured with the great-work skip and the Lua fix of item 1 both on), save load 143 s -> 79 s.
  - Verify modes: 500,000 and about 74,000 comparisons, 0 mismatches. Not tested in multiplayer.
