# devtools：测量工具 / measuring tools

**这里是测量和验证用的工具，不是正常游戏用的。** 玩游戏只需要仓库根目录的 `Civ6Performance/`（第一个条目）和
`plugins/Civ6PerformancePlugins/`（第二个条目），见 [../README.md](../README.md)。

**These are measuring and verification tools, not for normal play.** To play you only need `Civ6Performance/` (item 1) and
`plugins/Civ6PerformancePlugins/` (item 2), see [../README.md](../README.md).

| 路径 / Path | 中文 | English |
|---|---|---|
| `AutoCivPerf_TurnTimer/` | 只做测量的模组：把回合和每个玩家回合的时间戳写进 Lua.log，不改玩法。测完请停用。 | measurement-only mod: writes turn and per-player timestamps to Lua.log, no gameplay change. Disable it after measuring. |
| `AutoCivPerf_Profiler/` | GameCore 剖析插件（需要 Civ6DllLoader 1.5.5）：源码（`src/`、`build.ps1`）和宿主模组（`AutoCivPerf_Profiler/`，含 DLL）。统计游戏函数的调用次数和耗时，写 `Logs\AutoCivPerf_Profile.csv`（和采样文件 `AutoCivPerf_Samples.csv`）。有额外开销，会让游戏变慢；它挂钩的地址可能和第二个条目重叠（加载器每个地址只允许一个插件），测完请停用。 | GameCore profiler plugin (needs Civ6DllLoader 1.5.5): source (`src/`, `build.ps1`) and host mod (`AutoCivPerf_Profiler/`, DLL included). Counts calls and time of game functions into `Logs\AutoCivPerf_Profile.csv` (and the sampler's `AutoCivPerf_Samples.csv`). It adds overhead and slows the game; some of its addresses may overlap with item 2 (the loader allows one plugin per address). Disable it after measuring. |
| `*.py`、`loadscreen_harness/` | 读日志、重放数据库更新、比较数据库、对比读档页界面的脚本，见根目录 README 的“开发工具”一节。只读游戏文件和日志。 | scripts that read logs, replay database updates, compare databases and compare the Load screen UI; see "Developer tools" in the root README. Read-only on game files and logs. |

剖析插件的构建 / building the profiler: `.\AutoCivPerf_Profiler\build.ps1 -Sdk <folder with HookAPI.h of Civ6DllLoader 1.5.5>`
（`HookAPI.h` 不在本仓库里 / not part of this repository）。
