# 更新日志 / Changelog

两个条目共用这个仓库，版本号各自独立。实测数字和条件见 [REPORT.md](REPORT.md)。 / Both items share this repository; their version numbers are independent. Measurements and conditions: [REPORT.md](REPORT.md).

## 文明6性能优化 / Civ6 Performance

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

## 文明6性能优化-可选插件 / Civ6 Performance - Optional Plugins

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
