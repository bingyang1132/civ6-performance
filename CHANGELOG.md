# 更新日志 / Changelog

两个条目共用这个仓库，版本号各自独立。 / Both items share this repository; their version numbers are independent.

## 文明6性能优化 / Civ6 Performance

### 0.1.0（预发布 / pre-release, 2026-12-14）

- 第一版，合并三个已在游戏里验证过的部分：
  - 加载加速：模组应用期间临时建 8 个数据库索引，结束时删除。作者电脑上（和而不同全套）开新局的模组组件应用 25.2 s → 10.9 s，两局导出的玩法数据库 0 差异。
  - 读档/存档页：替换 `LoadSaveMenu_Shared.lua`，点选存档 1.3–1.5 s → 低于 0.4 s；修复存档列出已卸载模组时“加载”按钮没有反应。
  - 和而不同 Lua 修复：BinaryCompress 只写变化的地块属性位。作者的后期存档第 80 回合人类回合开始的 Lua 时间 15.1 s → 5.7 s；各轮测试的玩家统计数据逐项相同。没有和而不同时什么都不做。
- “数据不变”（含行序）只对和而不同全套和风云变幻原版两种模组组合验证过。没有在多人游戏里测试过。
- First release, combining three parts verified in game:
  - Faster loading: 8 temporary database indexes while mods are applied, dropped at the end. On the author's PC (full Harmony in Diversity) applying mod components for a new game went from 25.2 s to 10.9 s; the exported gameplay databases of the two games are identical.
  - Load/Save screens: replacement `LoadSaveMenu_Shared.lua`; clicking a save 1.3–1.5 s -> under 0.4 s; fixes the Load button doing nothing when a save lists an uninstalled mod.
  - Harmony in Diversity Lua fix: BinaryCompress writes only the plot-property bits that change. Turn 80 of the author's late-game save: Lua time at the human turn start 15.1 s -> 5.7 s; player statistics of the test runs identical. Does nothing without Harmony in Diversity.
- "No data change" (row order included) was verified for two mod sets only: full Harmony in Diversity and vanilla Gathering Storm. Not tested in multiplayer.

## 文明6性能优化-可选插件 / Civ6 Performance - Optional Plugins

### 0.1.0（预发布 / pre-release, 2026-12-14）

- 第一版，需要 Civ6DllLoader 1.5.5：SkipHumanGreatWorks、FastPlotChangedRequirement（GameCore 插件）和同步表修复（全局插件）。作者的后期存档：一个回合的 GameCore 时间 57.8 s（巨作跳过 + Lua 修复）→ 33.5 s，读档 143 s → 79 s。校验模式 500,000 次和约 74,000 次比较 0 不一致。没有在多人游戏里测试过。
- First release, requires Civ6DllLoader 1.5.5: SkipHumanGreatWorks, FastPlotChangedRequirement (GameCore plugin) and the sync table fix (Global plugin). On the author's late-game save: GameCore time of one turn 57.8 s (great-work skip + Lua fix) -> 33.5 s, save load 143 s -> 79 s. Verify modes: 500,000 and about 74,000 comparisons, 0 mismatches. Not tested in multiplayer.
