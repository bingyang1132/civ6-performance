# 文明6性能优化（兼容版） / Civ6 Performance (Compatible)

[中文](#中文) | [English](#english)

## 中文

这个仓库是文明6性能优化mod的源码。从 0.2.0 起分成两个创意工坊条目，**只需要一个**，也可以同时启用。MIT 许可（完整版随附的 Civ6DllLoader
文件除外，见下）：

| 条目 | 版本 | 需要 | 作用 |
|---|---|---|---|
| **文明6性能优化（兼容版）**（仓库根目录 `Civ6Performance/`） | 0.5.0 | 无，只用 SQL 和 Lua | 大量模组下开局和读档更快、读档页点选不卡；配合和而不同时过回合更快；换政策卡时只重新计算有变化的卡，城市横幅只刷新一次；装有地图钉模组 Detailed Map Tacks 时，读档后和每次轮到玩家时不再长时间卡住（0.5.0 新增）。游戏结果不变，可以和替换游戏核心的 DLL 模组同时使用 |
| **文明6性能优化（完整版）**（`full/`） | 0.5.0 | 无需另装：自带 [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) 1.5.5 | 兼容版的全部内容 + 本仓库自己的六个插件：跳过替人类白算的巨作搜索、城市扫图、同步表修复，后期回合的 GameCore 时间和读档时间大幅缩短；打开读档页、存档页和模组页不再卡顿，主菜单点击更快；后期换政策卡、切换政体不再卡住；过回合时产出和宜居度计算更快，读档和开局生成地形前少等约 2 秒（0.5.0 新增）。游戏结果不变。[Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) 基础插件暂时移除（见下） |

**每项优化的实测效果**（作者的电脑，和而不同全套 + 百余个模组，后期存档第 80 回合左右；开新局和读档页两项是小地图新局）

| 部分 | 优化的部分 | 原来 | 现在 |
|---|---|---:|---:|
| 两个版本都有 | 开新局：模组组件应用（加载索引，新） | 25.2 s | **10.9 s** |
| | 读档：模组组件应用（加载索引，新） | 28.1 s | **10.7 s** |
| | 读档页点选一个存档（新） | 1.3–1.5 s | **0.12–0.39 s** |
| | 人类回合开始的和而不同 Lua（Lua 修复，新） | 15.1 s | **5.7 s** |
| | 换政策后刷新城市横幅（21 座城，0.4.0 新增） | 约 1.6 s | **约 0.05 s** |
| | 地图钉模组 Detailed Map Tacks，读档后和每次轮到玩家时（0.5.0 新增） | 约 10 s | **0.12–0.19 s** |
| 完整版另有 | 每回合替人类跑的巨作搜索（跳过，Civ6DllMods 已做过） | 94–160 s | **0 s** |
| | 后期一回合，巨作已跳过（城市扫图 + 同步表修复） | 57.8 s | **33.5 s** |
| | 读档（同步表修复） | 143 s | **79 s** |
| | 打开读档页或存档页（35–37 个存档，0.3.0 新增） | 约 1.85 s | **0.04–0.12 s** |
| | 打开“额外内容”的模组页（220 多个模组，0.3.0 新增） | 约 1.8 s | **0.24 s** |
| | 启用或停用一个模组（0.3.0 新增） | 0.45–0.5 s | **约 0.1 s** |
| | 换 1 张政策卡（0.4.0 新增） | 约 47 s | **约 0.3 s** |
| | 切换政体（0.4.0 新增） | 约 41 s | **约 3.6 s**，画面不卡 |
| | 切换政体后插满空槽（0.4.0 新增） | 约 16 s | **约 1.4 s** |
| | 生成地形前的地块扫描，读档和开局各一次（巨大地图，0.5.0 新增） | 约 2 s | **约 0.002 s** |
| **完整版合计** | **后期一回合的游戏核心时间** | **218 s** | **33.5 s** |
| | **按下“结束回合”到真正轮到你** | **202 s** | **43–49 s** |

除打开读档页（2026-12-21）、模组页两行（2026-12-22）、政策卡、政体三行（2026-12-26）、地形一行和最后一行的“现在”（2026-12-27）外，“完整版另有”和“完整版合计”是 0.1.x 版自己的插件（Civ6Perf_GameCore、Civ6Perf_SyncFix）的实测。
完整版 0.5.0 随附的这两个插件和 0.1.1 逐字节相同。最后一行的“现在”来自同一局的第 81、82 回合，“原来”来自第 80 回合前后，回合不同，只作参考。

**两个条目只需要一个，优先用完整版**；如果遇到兼容性问题（例如崩溃，或导致其他模组失效），停用完整版，只用兼容版。
**两个都启用也可以**：完整版会跳过和兼容版重复的部分，只加载自己的插件，效果和只用完整版相同。两个都用时请保持版本一致。全部实测数字、条件和基线，以及哪些修复是前人做过的、
哪些是新的，见 [实测报告 REPORT.md](REPORT.md)。

- 文明6性能优化（兼容版）：创意工坊：<https://steamcommunity.com/sharedfiles/filedetails/?id=3856548311>
- 文明6性能优化（完整版）：创意工坊：<https://steamcommunity.com/sharedfiles/filedetails/?id=3856548507>

### 第一个条目：文明6性能优化（兼容版）

#### 做了什么

1. **加载加速（数据库索引）**：游戏在一个事务里、外键检查延迟的状态下应用全部模组的数据库文件。此时每往父表
   （Modifiers、RequirementSets、Types 等）写一行，SQLite 都要扫一遍没有索引的子表。本模组在所有模组组件之前
   建 8 个普通索引，在所有组件之后删掉，**不改任何游戏数据**，游戏运行时的数据库连表结构都和不装时一样。
2. **读档/存档页**：替换 `LoadSaveMenu_Shared.lua`（主菜单和游戏内都生效）。原版每点一个存档，就对存档里的
   每个模组各调两次引擎接口（约 160 个模组时约 320 次）；现在每次游戏只调一次 `Modding.GetInstalledMods()`，
   检查和排序的结果按完全相同的输入缓存。列表、排序、红色模组名、“加载”按钮状态都和原版一样。
3. **放开读档按钮**：存档列出了已卸载的模组时，原版点“加载”没有任何反应（Lua.log 报
   `bad argument #1 to 'lIsModCompatible'`）。原版这样也许是有意拦住缺模组的存档，只是没有任何提示。现在会开始读档，
   缺内容时由游戏自己报错；缺模组的存档可能读不进或出问题，请自行判断。
4. **和而不同 Lua 修复**（`Civ6Performance_LuaFix.lua`，游戏内脚本）：和而不同的 `Utils.BinaryCompress` 每次都把
   15 个地块属性位全部写成 0，再把该为 1 的写回去。每次写属性都会让游戏重新评估挂在这个属性上的修正，所以前后都是
   1 的位也会被撤掉再重新施加。替换后的函数只写真正变化的位，**最终地块属性（总值键、每个位键，包括 nil 和 0 的
   区别）与原函数完全相同**。脚本加载时先在假地块上把原函数和新函数对比运行一遍，结果不同（例如和而不同更新了这个
   函数）就不替换。**没有和而不同时什么都不做**：Lua.log 里写一行
   `CIV6PERF_LUAFIX|v=1|ev=install|binarycompress=skipped|orig=no_hid_table`，不创建任何表。
5. **换政策卡**（`ToolTipLoader_Civ6PerfPolicy.lua`、`CityBannerManager_Civ6PerfPolicy.lua`，界面脚本，不需要和而不同）：
   在政策界面点确定时，原版让引擎把每个槽都清空，再把每张卡都放回去，只换一张也一样；每拆一张、每放一张，引擎都要重新计算。
   现在只提交有变化的槽。拆下来也不会撤销效果的卡（带一次性或永久修正的卡）照旧全部提交；切换政体后、上一次更换还没生效时，或者槽里有卡的加成没有真正生效时，也照旧提交全部。
   另外，引擎每动一张卡就发一次事件，原版每次都把所有城市横幅重画一遍（21 座城一次约 52 ms，一共 29–31 次）；现在整批结束后只画一次。
   提交的仍是游戏自己的请求，**政策和计算结果与原版相同**。切换政体时引擎自己拆下所有卡，这一段的卡顿要用完整版的插件才能解决。
6. **地图钉**（`ToolTipLoader_Civ6PerfMapTacks.lua`，界面脚本，0.5.0 新增，只在装有 [Detailed Map Tacks](https://steamcommunity.com/sharedfiles/filedetails/?id=2428969051) 时起作用）：
   这个模组在读档后和每次轮到玩家时，都要把游戏里的全部加成（后期存档约 5.8 万条）逐条查一遍，找出和图钉产出有关的几十条，画面一直停着。
   现在先用很快的查询把这几十条挑出来（实测 47 条），再由**它自己的代码**只在这些上面计算，**图钉显示的产出不变**。
   没有装它时什么都不做；它更新后如果工作方式变了，或者出错，会自动按它原来的方式运行。

读档页的部分会在 Lua.log 里写以 `[AutoCivPerf_LoadScreen]` 开头的计时行（每次打开页面、点选存档时各一两行，
不会每帧写）；Lua 修复写以 `CIV6PERF_LUAFIX` 开头的行（加载时一行，之后每回合一行计数）；
政策卡脚本加载时写一行 `CIV6PERF_POLICY|ev=install`，地图钉脚本写一行 `CIV6PERF_MAPTACKS|ev=install`，之后都只在出错时写（地图钉脚本在版本对不上时也写一行）。

#### 实测效果（作者的电脑）

条件：Windows 11，Steam 版《文明6》1.0.12.74，风云变幻规则，和而不同全套加百余个工坊模组（开局内容更新共
1,199 个模组组件），小地图；同一次启动里先不装、再装各开一局（2026-12-12）。

| | 不装 | 装 |
|---|---|---|
| 开新局：模组组件应用 | 25.2 s | **10.9 s** |
| 开新局：CONFIGURE_CONTENT 阶段 | 31.3 s | 17.2 s |
| 其中最慢的文件 `DL_Requirements.sql` | 8.79 s | 0.15 s |
| 点“开始游戏”到出现“开始”按钮 | 67 s | 51 s |
| 读档时的模组组件应用 | 28.1 s（之前另一次启动，同一套模组） | 10.7 s、11.6 s |
| 读档页点选一个存档（存档里约 160 个模组） | 1.3–1.5 s | 0.12–0.39 s，多数低于 0.1 s |
| 游戏内打开“保存游戏”页 | 1.26 s | 0.20 s |

和而不同 Lua 修复（作者的后期存档，2026-12-13）：

| 人类回合开始的 Lua 时间（PlayerTurnStarted） | 修复前 | 修复后 |
|---|---|---|
| 第 80 回合 | 15.1 s | **5.7 s** |
| 第 81 回合 | 4.8 s | 1.8 s |

回合结束（OnGameTurnEnded）2.9 s → 1.3 s。第 80 回合地块属性写入 2,197 次 → 490 次，位翻转（修正撤销/施加）732 次 → 288 次。

换政策卡（同一个存档，2026-12-25）：整批事件后刷新城市横幅 1.5–1.7 s → 0.052–0.055 s。引擎重新计算的时间随实际变化的卡数减少，
只装兼容版时没有单独测过。

地图钉（同一局，第 81、82 回合，2026-12-27；57,634–59,002 条加成里需要 47 条）：每次轮到玩家时 9.8–10.5 s → **0.12、0.17 s**，
读档后 9.9 s → **0.15–0.19 s**。只有装了 Detailed Map Tacks 才有这项开销，加成越多越明显。

- 两局导出的玩法数据库逐表逐行比较：579 张表、192,297 行，**0 差异，表结构 0 差异**（游戏自己的 SQLite 下）。
- 打开读档页时引擎读取存档列表的时间没有变化（在引擎里，Lua 改不了；存档越多越久，36 个约 1.85 s）。完整版从 0.3.0 起用插件解决了这一段。
- **原版（不装大型模组）几乎没有可见的提速**：原版开局的数据库文件本来只要约 1 s。离线重放风云变幻原版的内容更新：
  约 2.3–2.9 s → 1.3–1.8 s，最终数据库 0 差异。
- 数字只来自这一台电脑和这一套模组；你的电脑、你的模组组合下的效果会不同。

#### 结果不变的验证范围

- **索引**可能改变没有 `ORDER BY` 的 `INSERT … SELECT` 的扫描顺序，从而改变新行的顺序（游戏里的 Index 就是行序）。
  这 8 个索引是逐个测过、确认不改变行序后才选的。**“最终数据库逐行（含行序）一致”只对两种模组组合验证过**：
  和而不同全套（游戏内导出库比较 + 离线重放）和风云变幻原版（离线重放，并与游戏导出的原版库逐行比较一致）。
  其他模组组合没有验证；理论上某个模组的 SQL 如果恰好用到这几列做无序插入，行序可能不同。遇到问题请反馈。
- **换政策卡**的脚本在游戏自己的 Lua 虚拟机里做过离线对比：2,000 组随机更换，执行原版的完整清单和执行缩短后的清单，最后插着的卡相同。
  又在游戏外用游戏自己的 GameCore 执行同样的操作，槽里的卡、约 5.8 万条加成的状态和每座城的六项产出与原版全部相同。
- **地图钉**的脚本在游戏外用游戏自己的 GameCore 做过对比：读同一个存档，原样运行 Detailed Map Tacks 的代码，有无本脚本各一遍，覆盖读档后、
  过一回合后和换卡后；它的缓存表、60 个图钉的产出文字，以及抽样地块配全部区域类型的产出和能否放置，全部相同。
- **Lua 修复**在游戏自己的 Lua 虚拟机里离线对比了原函数和新函数：观测到的取值对、相邻小变化和随机取值对，最终
  地块属性全部相同；没有和而不同时只写一行日志、不创建任何表。实机测试中，开着 Lua 修复的测试组记录的玩家统计数据和不装时的对照组逐项相同。

#### 没有和而不同时

| 部分 | 行为 |
|---|---|
| 加载加速 | 照常工作。8 个索引所在的 6 张表（Modifiers、RequirementSetRequirements、TraitModifiers、DynamicModifiers、UnitAbilityModifiers、DistrictModifiers）都由本体的 `Base/Assets/Gameplay/Data/Schema/01_GameplaySchema.sql` 建立；风云变幻原版内容更新的离线重放：装与不装 0 差异。原版本身提速很小（见上）。 |
| 读档/存档页 | 照常工作，与和而不同无关（替换的是本体的界面文件）。 |
| 换政策卡 | 照常工作，与和而不同无关。 |
| 地图钉 | 照常工作，与和而不同无关；没有装 Detailed Map Tacks 时什么都不做。 |
| Lua 修复 | 什么都不做：一行 `binarycompress=skipped` 日志，不替换任何函数，不创建任何表。 |

#### 安装

- **创意工坊**：订阅后在“额外内容”里启用。
- **压缩包**：从 [Releases](https://github.com/bingyang1132/civ6-performance/releases) 下载 `Civ6Performance-0.5.0.zip`，把里面的 `Civ6Performance` 文件夹解压到
  `文档\My Games\Sid Meier's Civilization VI\Mods\`，然后在“额外内容”里启用。

启用或停用后要**完全退出游戏再启动**，读档页的改动才生效（主菜单的界面文件只在启动时加载）；加载加速、Lua 修复、换政策卡和地图钉的部分对
下一次开局/读档就生效。

#### 兼容性

- 游戏版本 1.0.12.74，只在风云变幻规则下测过。
- 其他替换 `LoadSaveMenu_Shared.lua` 的模组会和本模组冲突（加载顺序靠后的生效，本模组是 20000）。作者电脑上的 150 个
  工坊模组里没有这样的模组。
- 工坊“模组同步全能王”（SyncPresetMods，3793501159）替换的是 `LoadGameMenu.lua`，与本模组兼容（已离线测试）。
- Cheat Map Editor（1651487987）、Cheat Switch Civilization（1670906686）在自己的界面里 include 这个文件，只读取其中的全局变量，兼容。
- CQUI 等没有安装在作者电脑上的界面模组没有检查过。
- 换政策卡的部分不替换任何界面文件，而是由游戏自己的 `CityBannerManager` 和 `ToolTipHelper` 按文件名前缀载入，所以和替换政府界面的模组（包括和而不同）
  可以同时使用。
- 地图钉的部分同样由 `ToolTipHelper` 按文件名前缀载入，不替换、不修改 Detailed Map Tacks 的文件。
- Lua 修复的加载顺序是 300010，在和而不同的游戏脚本之后。
- 可以和完整版同时启用（完整版带着同样的文件，会自动跳过，见上）。

#### 多人游戏与卸载

- 没有在多人游戏里测试过。索引在内容更新结束时删掉；读档页的部分只是界面文件；Lua 修复得到的地块属性与原函数相同；
  换政策卡提交的仍是游戏自己的请求，每台电脑执行同一份清单；地图钉的部分只影响界面显示。
  所有玩家最好使用同样的模组。
- `AffectsSavedGames=0`：存档不记录本模组，装着它存的档卸载后照样能读。随时可以在“额外内容”里停用或删除文件夹。

### 第二个条目：文明6性能优化（完整版）

**完整版 0.5.0 = 兼容版的全部 Lua/SQL（逐字节相同）+ 本仓库自己的六个插件 Civ6Perf_GameCore、Civ6Perf_SyncFix
（0.1.1 的文件，逐字节相同）、Civ6Perf_SaveList、Civ6Perf_ModQuery（0.3.0 新增）、Civ6Perf_Yields（0.4.0 新增，0.5.0 更新到 0.2.0）和 Civ6Perf_Terrain（0.5.0 新增）+ 加载器 [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) 1.5.5**（支持 DX11 和 DX12），订阅即用，不用另外安装。
组成和生成方式见 [full/README.md](full/README.md)。

**Civ6DllMods 基础插件暂时移除。** 0.2.0 随附了 [Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) 基础插件 1.0.0.4。有玩家反馈人物颜色异常、边境线异常和
联机进封建时代崩溃，原因在基础插件的两个模块（UnlockModelLimit：DX11 缓冲区没有释放，句柄耗尽；GreatWorkOptimizer：跳过与否不确定，
联机不同步）。0.2.1 紧急移除了基础插件，修复已提交给作者（<https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7>）。0.2.2 用自己的插件补回巨作一项；0.2.3
把 0.1.1 的两个插件原样放回来，三项提速都回来了。作者发布修复版后再考虑加回基础插件。

**默认：自动安装。** 订阅并启用本条目，开一局（新游戏或读档都行）。还没装加载器时，第一次会自动装好并提示重启游戏；
重启一次即可，以后加载器自动更新。主菜单右上角齿轮面板里的“启用全局插件”和“启用游戏核心插件”两项要勾上。
已经装过加载器的，什么都不会变。

**随附的两个加载器文件**（加载器作者同意随附，原样未改，来自官方发布包 `Civ6DllLoader-1.5.5.zip`）：

| 文件（模组文件夹 `Binaries\Win64\` 里） | 作用 | sha256 |
|---|---|---|
| `GameCore_XP2_Shell_FinalRelease.dll` | 薄壳：只在还没装加载器时被游戏加载一次，把加载器复制到游戏 exe 所在文件夹（改名为 `winmm.dll`）并提示重启 | `3a582c18352e37835cbf19ecfc7bb35fe85b8d611b3b8163d007b18e258d6391` |
| `Civ6DllLoader.runtime.dll` | 加载器本体 | `828591a4fe4a2b5a9443fdc66bc8f163caf30395973d80f59f2674692afc438d` |

让游戏加载薄壳的是 `Data\Civ6PerformancePlugins_Config.sql`（加载器规定的做法：把风云变幻的 GameCore 指向本模组的薄壳）。
装好以后加载器总是让游戏加载原版 GameCore，薄壳不再被加载。本仓库的 MIT 许可不适用于这两个文件；来源、版本和 sha256
也写在模组文件夹的 `THIRD_PARTY_Civ6DllLoader.txt` 里。不随附 `HookAPI.h`、`rva_to_symbol.exe` 等其他文件。

**自动安装没成功时**（正常情况：开局加载时弹出“Civ6 DLL Loader 已安装，点击确定立即重启游戏”，重启后主菜单右上角出现齿轮按钮）：

**有条件的话，强烈建议使用能读写本机文件的 AI agent（比如 DeepSeek 等，花不到一块钱）：把本页面链接发给它，让它按下面的清单排查，或者直接让它手动安装。这样能解决 99% 以上的问题。**

按顺序排查：

1. 游戏开着时订阅或启用的：完全退出游戏，重新启动，再开一局（启用模组后要重启一次游戏才生效）。
2. 规则要是风云变幻。
3. 停用其他替换游戏核心的模组（不基于 Civ6DllLoader 的 DLL 模组）：它们占了同一个位置，薄壳就不会被加载。
4. 加载器目前只支持 Steam 版。
5. 游戏装在 C 盘时，游戏目录可能没有写入权限，可以把游戏迁移到 C 盘之外（Steam 库里右键文明6 →“属性”→“已安装文件”→“移动安装文件夹”）。
6. 看 `Logs\Civ6DllLoader_Shell.log`：没有这个文件，说明薄壳没被加载（看第 1–3 条）；有 `failed` 或 `Loader missing`，说明写文件失败，同一行写着原因（`err=5` 是没有写入权限，看第 5 条）。自动安装失败时游戏照常运行，只是插件没生效。
7. 装好了但插件没生效：本条目要保持启用，齿轮面板里“启用全局插件”和“启用游戏核心插件”两项都要勾上。

**手动安装加载器**（以上都不行时用；只需一次）：

1. 在本条目的文件夹里找到 `Binaries\Win64\Civ6DllLoader.runtime.dll`（创意工坊：Steam 库文件夹里的
   `steamapps\workshop\content\289070\3856548507\`；压缩包：`Mods\Civ6PerformancePlugins\`）。
2. 复制到游戏 exe 所在的文件夹（Steam 版：`<游戏目录>\Base\Binaries\Win64Steam\`，Steam 库里右键文明6 →“管理”→“浏览本地文件”
   可以打开游戏目录），并改名为 `winmm.dll`。
3. 那里如果有旧版加载器的 `version.dll`，删掉（或改名成 `version_Old.dll`），否则会同时进两份加载器。
4. 启动游戏，主菜单右上角出现齿轮按钮就装好了。

**卸载加载器**：先停用本条目（启用着的话，下一局薄壳会把加载器装回来），再点主菜单齿轮面板底部的“卸载加载器”，或直接删掉那个 `winmm.dll`。

#### 本仓库自己的六个插件

| 文件（模组文件夹 `Binaries\Win64\Plugins\` 里） | 文件版本 | sha256 |
|---|---|---|
| `GameCore\Civ6Perf_GameCore.dll`（游戏核心插件，每局加载） | 0.1.0 | `f8ddb7b13b21574280d852b5f7740d3460e3c3e3e473a66dad9857f2862790fd` |
| `GameCore\Civ6Perf_GameCore.ini`（设置） | | `a6ccea1dccc255a453366e878de6c7970d28d32211cd25a7c333c642e716b51d` |
| `Global\Civ6Perf_SyncFix.dll`（全局插件，游戏启动时加载） | 0.1.0 | `42d46af6fedf246e64edc4ce736a0a67e28f4a8511dd8903adf0642d6dcdbedc` |
| `Global\Civ6Perf_SyncFix.ini`（设置） | | `e35d327bcc5ba3c3a4040ad3d8d211146bec50f31600e6c4e6506104c7e5930a` |
| `Global\Civ6Perf_SaveList.dll`（全局插件，0.3.0 新增） | 0.1.0 | `2f410125729660d715061f886373c791e16191b15d60d97e7d83598b341e48c6` |
| `Global\Civ6Perf_SaveList.ini`（设置） | | `da9c851a5cb4eef2c3fd2426a1ec1d74ec49d4bd90b9105702f870990781f009` |
| `Global\Civ6Perf_ModQuery.dll`（全局插件，0.3.0 新增） | 0.1.0 | `1e687bd27aefdaff99e1508044731690df5c7a82ac88d15093e73c2948f86be4` |
| `Global\Civ6Perf_ModQuery.ini`（设置） | | `6d51803dfd6aa28b6c4060591b39d0350f272d65ecae00037e0598163c6624bf` |
| `GameCore\Civ6Perf_Yields.dll`（游戏核心插件，0.4.0 新增，0.5.0 更新） | 0.2.0 | `e7c1131a355379f967af907aa89916f6b9ccb7696063aced1527e127db832c99` |
| `GameCore\Civ6Perf_Yields.ini`（设置） | | `ed97f0cbaa3f1b01d4172a95df1698849ffc33cf0fbd78976304ed47b6b7a59a` |
| `Global\Civ6Perf_Terrain.dll`（全局插件，0.5.0 新增） | 0.1.0 | `85fd7bc5be98d62fb9a455a5b084bd8a6429e879169190f270032e74cc824f67` |
| `Global\Civ6Perf_Terrain.ini`（设置） | | `ab9e7affa06a1be6997e44cee27f7b575ae3dabde96ebdfd5ed111d906a51a39` |

前四个文件和 0.1.1 随附的逐字节相同（两个 ini 的文件头还写着当时的模组名“文明6性能优化-可选插件 0.1.1”）。源码、离线测试和
构建脚本在 [archive/plugins/](archive/plugins/README.md)（`/Brepro`，可逐字节复现这两个 DLL）；其余四个的在 [full/SaveList/](full/SaveList)、[full/ModQuery/](full/ModQuery)、[full/Yields/](full/Yields) 和 [full/Terrain/](full/Terrain)（同样可复现）。功能如下，**都不改变游戏结果**，不改画面和渲染：

| 功能 | 作用 | 来历 |
|---|---|---|
| `SkipHumanGreatWorks`（Civ6Perf_GameCore） | 每回合游戏会替人类玩家也跑一遍“巨作收藏分析”（作者的后期存档第 80 回合实测单次 93.9 s），算出的方案对人类从不执行；插件对人类只调用 `CalculateGreatWorkValues` 并设置这项任务的完成标记（原版在这项分析结尾做的同一步），跳过搜索本身，AI 不受影响 | Civ6DllMods 的 GreatWorkOptimizer 先做的 |
| `FastPlotChangedRequirement`（Civ6Perf_GameCore，城市扫图） | 任何一格的归属或改良变化时，“城市拥有已改良的某资源”条件不再把全图逐格扫一遍，只用游戏自己的同一个判断检查变化的那一格；条件更新的次数、顺序和参数与原版相同 | 本仓库作者写的（后来移植进了 Civ6DllMods 基础插件的 CityPlotScan） |
| 同步表修复（Civ6Perf_SyncFix，全局插件） | 修改器登记/注销时不再沿几万长的链表逐个比较；读档、回合处理、退出到主菜单更快；每批开始时整表核对，不一致就关掉快速路径 | 本仓库作者写的（后来移植进了 Civ6DllMods 基础插件的 SyncArchiveIndex） |
| 存档列表（Civ6Perf_SaveList，全局插件） | 打开读档页或存档页时，引擎要读每个存档的头部，原来每次只读几个字节，一个存档 7,700 多次；现在成块读取（64 KB），仍由引擎自己的代码解析，内容不变。云存档不受影响 | 本仓库作者写的 |
| 主菜单和模组页（Civ6Perf_ModQuery，全局插件） | 主菜单点击和模组页要向模组数据库查询上千次，原来每次查询都单独加锁、解锁；现在一次点击只加一次锁。查找模组属于哪个工坊条目时，跳过路径里两边相同的字符。查到的内容不变 | 本仓库作者写的 |
| 产出计算（Civ6Perf_Yields） | 换政策卡或切换政体时，每个加成作用到一座城，原版都把这座城和玩家的界面数据整份重算一遍（一次约 1,500 遍），现在同一座城每张卡只算一次（约 67 遍）。引擎计算产出时还会生成产出提示的每一行，按顺序插入列表。原版每插入一行都把后面的每一行反复深复制，现在只移动位置；查找建筑产出加成时，原版几乎每一项都重新取一次玩家的建筑表，现在整个列表只取一次。结果与原版相同 | 本仓库作者写的 |
| 资源产出和宜居度（Civ6Perf_Yields，0.5.0 新增两项） | `FastResourceYields`：统计一座城改良了几种资源时，原版为每种资源把城市的地块各走一遍，现在只走一遍；只在有“按改良资源种类给产出”的加成时才有用。`FastEntertainmentAmenities`：计算娱乐带来的宜居度时，先问城市有没有那座建筑，有才查建筑资料。结果与原版相同 | 本仓库作者写的 |
| 地形（Civ6Perf_Terrain，全局插件，0.5.0 新增） | 读档和开局生成地形前，引擎要列出每一小块地形附近有哪些地块，做法是每一小块都把全图扫描一遍（106×66 的地图约 3,700 万次判断）；现在只看附近的地块，判断用的算式相同，选出的地块和顺序不变 | 本仓库作者写的 |

因为有全局插件，主菜单齿轮面板里的“启用全局插件”和“启用游戏核心插件”两项都要勾上。每一项都可以在对应的 ini 里关闭。
另一个插件已经挂在同一地址时，对应的那一项让出并写日志。日志：`Logs\Civ6Perf_GameCore.log`（每回合一行）、`Logs\Civ6Perf_SyncFix.log`、
`Logs\Civ6Perf_SaveList.log`（每次打开列表一行）、`Logs\Civ6Perf_ModQuery.log`（较慢或查询较多的点击每次一行）、`Logs\Civ6Perf_Yields.log`、`Logs\Civ6Perf_Terrain.log` 和 `Civ6DllLoader_Loader.log`；自动安装记在 `Logs\Civ6DllLoader_Shell.log`。

#### 实测效果（作者的电脑，0.1.x 自己的插件）

以下是 0.1.x 版自己的两个插件的实测（条件同上：和而不同全套，作者的后期存档，第 80 回合左右；2026-12-13、2026-12-14）。
0.5.0 随附的这两个插件和 0.1.1 逐字节相同。其余四个插件的实测见 [REPORT.md](REPORT.md) 第 4、5 节。

| 一个后期回合（第 81 回合）的 GameCore 时间 | 秒 |
|---|---|
| 不装（也没有 Civ6DllMods） | 218.0 |
| 跳过人类巨作搜索（Civ6DllMods 已做过）和兼容版的 Lua 修复（新）同开；两项没有分开测过 | 57.8 |
| 再加城市扫图和同步表修复（新） | **33.5** |

中间一步的两项各自的直接测量（没有只开其中一项的测试）：

| 项 | 直接测量 | 条件 |
|---|---|---|
| 跳过人类巨作搜索（Civ6DllMods 已做过） | 替人类跑一次搜索 93.9 s | 第 80 回合，两项都没开的那组测试；另一次测试里同一段等待 132.0 s（第 80 回合）、160.2 s（第 81 回合），推断大部分是这项搜索 |
| 兼容版的 Lua 修复（新） | 人类回合开始的 Lua 15.1 → 5.7 s（第 80 回合）、4.8 → 1.8 s（第 81 回合） | PlayerTurnStarted |

两项加起来不到中间一步的 160.2 s：巨作搜索每回合耗时不同，差额不分给任何一项。详见 [REPORT.md](REPORT.md)。

| 读档（开始读档到加载完成） | 秒 |
|---|---|
| 只装兼容版 | 143 |
| 再加同步表修复（其中 UNSERIALIZE 阶段 69.3 s → 13.2 s） | **79** |

数字只来自这一台电脑和这一个存档；模组少、地图小时提速会小得多。

#### 怎么验证结果没变

- 0.1.x 的校验模式：城市扫图比较了 500,000 次快速判断，同步表修复比较了约 74,000 次登记/注销，**0 次不一致**；
  每批整表核对都通过。
- 测试存档第 79–82 回合：各轮测试（不同插件组合）中同一回合、同一玩家的统计数据（`Player_Stats.csv`）逐项相同；不开插件的对照组覆盖第 79–80 回合。
- 两个插件的源码、离线测试和地址核对脚本在 [archive/plugins/](archive/plugins/README.md)（和 0.1.1 发布的 DLL 逐字节可复现）；
  0.5.0 随附的这两个 DLL 就是 0.1.1 的文件。
- Civ6Perf_SaveList：用引擎自己的解析代码离线比较约 6.2 万次读取，有无插件逐字节相同（DX11 和 DX12）；实机（DX12，2026-12-21）在主菜单和
  游戏内打开读档页、存档页，读档、存档、再读新存档，没有发现问题。DX11 没有做过实机测试。
- Civ6Perf_ModQuery：离线（DX11 和 DX12，模组数据库的副本）比较全部查询结果和 40 万组随机路径比较，有无插件相同，写入和回滚正常；实机（DX12，2026-12-22）
  在主菜单打开模组页、停用再启用模组、打开读档页，没有发现问题。DX11 没有做过实机测试。
- Civ6Perf_Yields：离线把原版函数和插件函数逐次比较，25 项测试全部通过；又在游戏外用游戏自己的 GameCore 运行一个 104 座城的存档
  （清空政策、切换政体两次、一整个 AI 回合），约 3,900 万次查找和 46 万次插入和原版比较，0 次不一致。实机（DX12，2026-12-26）换政策卡、切换政体、
  插满空槽，每一步之后顶栏的六项产出都和不装时相同。0.5.0 新增的两项：离线把两个存档（后期、早期）的全部调用逐次比较，后期存档过一回合后的
  完整状态与原版逐字节相同；实机（DX12，2026-12-27）抽查 15,000 + 41,518 次，0 次不一致。DX11 没有做过实机测试。
- Civ6Perf_Terrain：离线（DX11 和 DX12，各 1,000 张随机地图、3,000 次调用）由游戏自己的代码创建、读取和释放列表，有无插件逐字节相同；实机（DX12，2026-12-27）
  用测试版在三次读档时和原版的结果比较，三次选出的地块和顺序都相同；正式版又读档、过一回合、退回主菜单各一次，都正常。DX11 没有做过实机测试。
- 这些是作者做过的验证，不是保证。

#### 安装

1. **创意工坊**：订阅后在“额外内容”里启用。**压缩包**：从 [Releases](https://github.com/bingyang1132/civ6-performance/releases) 下载
   `Civ6PerformancePlugins-0.5.0.zip`，把 `Civ6PerformancePlugins` 文件夹解压到 `文档\My Games\Sid Meier's Civilization VI\Mods\`，再启用。解压后应是 `Mods\Civ6PerformancePlugins\Civ6PerformancePlugins.modinfo`。如果多了一层文件夹（例如 `Mods\Civ6PerformancePlugins-版本号\Civ6PerformancePlugins\`），加载器找不到插件：模组能启用，但不生效。
2. 开一局。还没装加载器时会自动装好并提示重启，重启一次即可（自动安装没成功时按本节开头的排查清单处理）。
3. 已经装过加载器的：**完全退出游戏再启动**（启用模组后要重启一次游戏才生效）。

#### 兼容性、多人游戏、卸载

- **可以和兼容版同时启用**，但只需要完整版，见本页开头。
- **只支持当前游戏版本**（Steam 1.0.12.74，风云变幻规则）。版本不符时插件不生效，日志写明原因。
- **多人游戏没有测试过**；所有玩家必须使用同样的插件和同样的设置。
- **不能和替换游戏核心的 DLL 模组同时使用**（需要同开的请用兼容版）：c6se 等模组通过改 `GameCores` 表让游戏加载它们自己的整份 GameCore。加载器装好后，只要有游戏核心插件启用，开局时就直接加载原版 GameCore，这类模组不会被加载（`Civ6DllLoader_Loader.log`：`LoadDLL: N GameCore plugin candidate(s), taking over`）。
- **例外**：基于 c6se 的 DLL 模组可以配合 [c6se 插件桥接](https://steamcommunity.com/sharedfiles/filedetails/?id=3858593430)（[GitHub](https://github.com/bingyang1132/civ6-c6se-plugin-bridge)）和本条目同局使用。
- **和 Civ6DllLoader 框架下的其他插件兼容**：两个插件挂同一个地址时只有一个生效，日志里写明。
- `AffectsSavedGames=0`：存档不依赖本模组，随时可以停用或删除，之后重启游戏。0.5.0 不改变游戏结果。

### 仓库结构

| 路径 | 内容 |
|---|---|
| `Civ6Performance/` | 第一个条目的模组文件夹（与创意工坊、压缩包相同） |
| `full/` | 第二个条目（完整版）：组成说明、Civ6Perf_SaveList、Civ6Perf_ModQuery、Civ6Perf_Yields 和 Civ6Perf_Terrain 的源码（`full/SaveList/`、`full/ModQuery/`、`full/Yields/`、`full/Terrain/`）和模组自己的文本文件（modinfo、说明、六个插件的 ini、`Config.sql` 等；不含二进制文件和兼容版的 Lua/SQL） |
| `archive/plugins/` | 完整版随附的另外两个插件（Civ6Perf_GameCore、Civ6Perf_SyncFix）的源码和离线测试，见 [archive/plugins/README.md](archive/plugins/README.md) |
| `devtools/` | 测量和验证工具（不是正常游戏用的），见 [devtools/README.md](devtools/README.md) |
| `REPORT.md` | 实测报告：全部数字、条件和基线，哪些修复是前人做过的、哪些是新的 |
| `CHANGELOG.md` | 两个条目的更新日志 |

这两个插件 0.1.x 用过，0.2.0 起由 Civ6DllMods 基础插件里的同等功能取代（城市扫图和同步表修复已移植进 Civ6DllMods），所以源码从 `plugins/` 移到了 `archive/plugins/`。
基础插件暂时移除后，0.2.3 起又随附这两个插件（0.1.1 的文件，原样）；源码仍在 `archive/plugins/`，路径不变。

### 开发工具（`devtools/`）

测量和验证用，**不是正常游戏用的**。Python 脚本（Python 3.12）只读游戏文件和日志：

| 文件 | 用途 |
|---|---|
| `content_replay.py`（需要 `modlog_components.py`、`sql_replay_timing.py`） | 按 Modding.log 里一次内容更新的组件和文件顺序，离线重放玩法数据库更新（外键开启并延迟，和游戏一样），可以在最前面加 SQL（`--pre-sql`）、在某个组件后插 SQL（`--inject`） |
| `db_diff.py` | 两个 SQLite 库逐表逐行（默认按 rowid 顺序）比较，含表结构 |
| `load_phases.py` | LoadGameViewState.log + Modding.log：每次开局/读档的各阶段耗时 |
| `newgame_load_check.py` | 实机 A/B 测试后的检查：每次内容更新的耗时、本模组组件是否应用、组件顺序是否不变 |
| `turn_times.py` | 过回合耗时（TurnTimer 日志、Profile.csv、GameCoreProfile 等） |
| `AutoCivPerf_TurnTimer/` | 只做测量的模组：把回合和每个玩家回合的时间戳写进 Lua.log，不改玩法 |
| `AutoCivPerf_Profiler/` | GameCore 剖析插件（需要 Civ6DllLoader 1.5.5）：源码 + 宿主模组，统计游戏函数的调用次数和耗时 |
| `build_loadscreen_mod.py` | 从你游戏里的原版 `LoadSaveMenu_Shared.lua` 生成本模组的替换文件；`--check` 检查是否最新 |
| `loadscreen_harness/` | 在游戏自己的 Lua 虚拟机（HavokScript_FinalRelease.dll，从游戏目录加载，不启动游戏）里对比原版和替换文件的界面输出 |

游戏目录用 `--game` 参数或环境变量 `CIV6_GAME_DIR` 指定。例如：

```powershell
python devtools\build_loadscreen_mod.py --game "C:\...\Sid Meier's Civilization VI" --check
python devtools\loadscreen_harness\run_harness.py --game "C:\...\Sid Meier's Civilization VI"
python devtools\content_replay.py --log <Logs 文件夹> --block 1 --mods <Mods.sqlite 副本> --base <原始玩法库> --out a.sqlite
python devtools\db_diff.py a.sqlite b.sqlite
```

`content_replay.py` 的起点库是游戏启动后没开局时 `Cache\DebugGameplay.sqlite` 的副本（就是每次开局回滚到的状态），
风云变幻局还要用 `--embedded-from` 指定一份风云变幻局的导出库（提供规则 DLL 内嵌的数据）；不要直接对游戏目录里的文件操作。

### 致谢

感谢 利牙菠萝 的赞助。

感谢 Claude 的协助。此致谢仅针对这份工作本身，不代表对任何公司的认可。

感谢 [Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) 和它的贡献者：基础插件是大家的共同成果
（0.2.0 随附，暂时移除），跳过人类巨作搜索这一项最早由它的 GreatWorkOptimizer 实现。感谢 [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) 的作者同意
完整版随附加载器。

### 许可

MIT，见 [LICENSE](LICENSE)。`Civ6Performance/UI/FrontEnd/LoadSaveMenu_Shared.lua` 由游戏原文件改写而来（原文件版权归 Firaxis Games），
只能用于《文明6》模组。完整版随附的 `GameCore_XP2_Shell_FinalRelease.dll` 和 `Civ6DllLoader.runtime.dll` 是 Civ6DllLoader 1.5.5
的原版文件，经其作者同意随附；这两个文件不在 MIT 许可范围内（见 `full/Civ6PerformancePlugins/THIRD_PARTY_Civ6DllLoader.txt`）。更新日志见 [CHANGELOG.md](CHANGELOG.md)。

---

## English

This repository holds the Civilization VI performance mod. Since 0.2.0 it comes as two Steam Workshop items: **use one of
them**. MIT licensed (except the Civ6DllLoader files bundled with the full edition, see below):

| Item | Version | Needs | What it does |
|---|---|---|---|
| **Civ6 Performance (Compatible)** (`Civ6Performance/` at the root) | 0.5.0 | nothing; pure SQL and Lua | faster new-game and save loading with large mod sets, no lag in the Load/Save screens, faster turns with Harmony in Diversity; when policy cards change, only the changed cards are recomputed and the city banners are redrawn once; with the Detailed Map Tacks mod, no more long freeze after loading a save and at the start of each of your turns (new in 0.5.0). Game results unchanged; works together with DLL mods that replace the GameCore |
| **Civ6 Performance (Full)** (`full/`) | 0.5.0 | nothing extra: [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) 1.5.5 included | everything in the Compatible edition + this repository's own six plugins: skip of the great-work search the game runs for the human for nothing, city scan, sync table fix (much shorter late-game GameCore turn time and save loading); no more freeze when the Load, Save or Mods page opens, faster main menu clicks; no more late-game freeze when you change policy cards or switch government; faster yield and amenity calculation during turns, and about 2 s less before terrain is generated for a loaded save or a new game (new in 0.5.0). Game results unchanged. The [Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) base plugin is temporarily removed (see below) |

**Measured gain of each fix** (the author's PC, full Harmony in Diversity + about a hundred mods, late-game save around turn 80;
the new-game and Load-screen rows are from a small-map new game)

| Part | What was optimized | Before | Now |
|---|---|---:|---:|
| Both editions | New game: applying mod components (load indexes, new) | 25.2 s | **10.9 s** |
| | Loading a save: applying mod components (load indexes, new) | 28.1 s | **10.7 s** |
| | Clicking a save in the Load screen (new) | 1.3–1.5 s | **0.12–0.39 s** |
| | Harmony in Diversity Lua at the human turn start (Lua fix, new) | 15.1 s | **5.7 s** |
| | City banner redraw after a policy change (21 cities, new in 0.4.0) | about 1.6 s | **about 0.05 s** |
| | Detailed Map Tacks mod, after loading and at each of your turns (new in 0.5.0) | about 10 s | **0.12–0.19 s** |
| Full edition only | Great-work search the game runs for the human every turn (skipped; done before by Civ6DllMods) | 94–160 s | **0 s** |
| | One late-game turn, great works already skipped (city scan + sync table fix) | 57.8 s | **33.5 s** |
| | Loading a save (sync table fix) | 143 s | **79 s** |
| | Opening the Load or Save page (35–37 saves, new in 0.3.0) | about 1.85 s | **0.04–0.12 s** |
| | Opening the Mods page in Additional Content (220+ mods, new in 0.3.0) | about 1.8 s | **0.24 s** |
| | Enabling or disabling a mod (new in 0.3.0) | 0.45–0.5 s | **about 0.1 s** |
| | Changing one policy card (new in 0.4.0) | about 47 s | **about 0.3 s** |
| | Switching government (new in 0.4.0) | about 41 s | **about 3.6 s**, no freeze |
| | Filling the empty slots after that (new in 0.4.0) | about 16 s | **about 1.4 s** |
| | Plot scan before terrain generation, once per load or new game (huge map, new in 0.5.0) | about 2 s | **about 0.002 s** |
| **Full edition, all together** | **GameCore time of one late-game turn** | **218 s** | **33.5 s** |
| | **End Turn until it is really your turn** | **202 s** | **43–49 s** |

Except for the rows about the Load page (2026-12-21), the Mods page (2026-12-22), policies and government (2026-12-26), terrain and the "now" of the last row (2026-12-27), the "full edition" rows were measured with this project's own 0.1.x
plugins (Civ6Perf_GameCore, Civ6Perf_SyncFix); the full edition 0.5.0 ships these two byte-identical to 0.1.1.
In the last row, "now" is turns 81 and 82 of the same game and "before" is around turn 80: different turns, for reference only.

**You only need one of the two items; prefer the Full edition.** If it causes compatibility problems (for example a crash, or
another mod stops working), disable it and use the Compatible edition alone.
**Enabling both is fine**: the full edition skips the part it shares with the Compatible edition and loads only its own
plugins, with the same effect as the full edition alone. Keep both at the same version. All measurements with their
conditions and baselines, and which fixes were done before and which are new: [measurement report REPORT.md](REPORT.md).

- Civ6 Performance (Compatible): Steam Workshop: <https://steamcommunity.com/sharedfiles/filedetails/?id=3856548311>
- Civ6 Performance (Full): Steam Workshop: <https://steamcommunity.com/sharedfiles/filedetails/?id=3856548507>

### Item 1: Civ6 Performance (Compatible)

#### What it does

1. **Faster loading (database indexes)**: the game applies every mod database file in one transaction with deferred foreign
   keys. Then each row written to a parent table (Modifiers, RequirementSets, Types, ...) makes SQLite scan child tables that
   have no index. This mod creates 8 plain indexes before all other mod components and drops them after the last one.
   **No game data is changed**; the database the game runs with has the same schema as without the mod.
2. **Load/Save screens**: replaces `LoadSaveMenu_Shared.lua` (front end and in game). The original makes two engine calls per
   mod of a save on every click (about 320 calls with 160 mods); now names come from one `Modding.GetInstalledMods()` call per
   session, and requirement checks and the name sort are cached by their exact input. List, sort, red mod names and the Load
   button state are unchanged.
3. **Load button no longer blocked**: when a save lists an uninstalled mod, the original Load button does nothing (Lua.log:
   `bad argument #1 to 'lIsModCompatible'`). The game may mean to stop such saves, but it gives no message. Now the load
   starts and the game reports missing content itself; a save that misses a mod may fail to load or misbehave, so use your judgment.
4. **Harmony in Diversity Lua fix** (`Civ6Performance_LuaFix.lua`, gameplay script): Harmony in Diversity's `Utils.BinaryCompress`
   writes all 15 plot-property bits to 0 and then the set bits back to 1. Every property write makes the game re-evaluate the
   modifiers on that property, so a bit that is 1 before and after still has its modifiers removed and re-applied. The
   replacement writes only the bits that change; **final plot properties (total key, every bit key, nil vs 0 included) are
   exactly the same as with the original**. At load the original and the replacement are first run side by side on a fake
   plot; if they differ (e.g. Harmony in Diversity changed the function), nothing is replaced. **Without Harmony in Diversity
   it does nothing**: one Lua.log line `CIV6PERF_LUAFIX|v=1|ev=install|binarycompress=skipped|orig=no_hid_table`, no table is
   created.
5. **Changing policy cards** (`ToolTipLoader_Civ6PerfPolicy.lua`, `CityBannerManager_Civ6PerfPolicy.lua`, UI scripts; Harmony in
   Diversity not needed): when you confirm in the policy screen, the original makes the engine clear every slot and put every card
   back, even if only one card changed, and every removal and insertion is recomputed. Now only the slots that changed are sent.
   Cards whose effect stays after removal (one-time or permanent modifiers) are always sent, as before; so is the full list after a
   government change, while an earlier change has not taken effect yet, or when a card in a slot has a bonus that is not in effect. The engine also sends one event per card, and the original
   redraws all city banners each time (about 52 ms with 21 cities, 29-31 times); now they are redrawn once after the batch. What is
   sent is still the game's own request: **policies and computed results are the same as in the original game**. When you switch
   government the engine itself takes all cards out; that freeze needs the plugin of the full edition.
6. **Map tacks** (`ToolTipLoader_Civ6PerfMapTacks.lua`, UI script, new in 0.5.0, only with the [Detailed Map Tacks](https://steamcommunity.com/sharedfiles/filedetails/?id=2428969051) mod):
   after loading a save and at the start of each of your turns, that mod goes through every modifier in the game (about 58,000 in a
   late-game save) to find the few dozen that matter for the yields on the tacks, and the picture stands still. Now quick queries pick
   these out first (47 in the measured save) and **the mod's own code** runs on them alone: **the yields on the tacks stay the same**.
   Without that mod it does nothing; if an update changes how the mod works, or on an error, the mod runs the way its author wrote it.

The load-screen part writes timing lines starting with `[AutoCivPerf_LoadScreen]` to Lua.log (one or two per opening or click,
never per frame); the Lua fix writes lines starting with `CIV6PERF_LUAFIX` (one at load, then one counter line per turn);
at load the policy card script writes one line `CIV6PERF_POLICY|ev=install` and the map tack script one line `CIV6PERF_MAPTACKS|ev=install`;
after that they write only on an error (the map tack script also writes one line when the version of that mod does not match).

#### Measured (the author's PC)

Conditions: Windows 11, Steam Civ VI 1.0.12.74, Gathering Storm rules, full Harmony in Diversity plus about a hundred Workshop
mods (1,199 mod components in the content update), small map; one game without and one with the mod in the same session
(2026-12-12).

| | without | with |
|---|---|---|
| New game: applying mod components | 25.2 s | **10.9 s** |
| New game: CONFIGURE_CONTENT | 31.3 s | 17.2 s |
| slowest file `DL_Requirements.sql` | 8.79 s | 0.15 s |
| Start Game click to "Begin" button | 67 s | 51 s |
| Loading a save: applying mod components | 28.1 s (an earlier session, same mod set) | 10.7 s, 11.6 s |
| Clicking a save in the Load screen (about 160 mods in the save) | 1.3–1.5 s | 0.12–0.39 s, mostly under 0.1 s |
| Opening the in-game Save screen | 1.26 s | 0.20 s |

Harmony in Diversity Lua fix (the author's late-game save, 2026-12-13):

| Lua time at the human turn start (PlayerTurnStarted) | before | after |
|---|---|---|
| turn 80 | 15.1 s | **5.7 s** |
| turn 81 | 4.8 s | 1.8 s |

Turn end (OnGameTurnEnded) 2.9 s -> 1.3 s. Turn 80: plot-property writes 2,197 -> 490, bit flips (modifier removals/applications) 732 -> 288.

Changing policy cards (same save, 2026-12-25): city banner redraws after the batch of events 1.5-1.7 s -> 0.052-0.055 s. The
engine's own recomputation shrinks with the number of cards that really change; it was not measured with the Compatible edition alone.

Map tacks (same game, turns 81 and 82, 2026-12-27; 47 of 57,634–59,002 modifiers needed): each turn start 9.8–10.5 s ->
**0.12 and 0.17 s**, after loading 9.9 s -> **0.15–0.19 s**. Only players of Detailed Map Tacks have this cost; it grows with the
number of modifiers.

- Exported gameplay databases of the two games compared table by table, row by row: 579 tables, 192,297 rows,
  **0 differences, 0 schema differences** (with the game's own SQLite).
- The engine's read of the save list when the Load screen opens is unchanged (engine side, not reachable from Lua; it grows
  with the number of saves, about 1.85 s for 36). The full edition fixes it with a plugin since 0.3.0.
- **The unmodded game gains almost nothing**: its database files take about 1 s anyway. Offline replay of the vanilla
  Gathering Storm content update: about 2.3–2.9 s -> 1.3–1.8 s, final database identical.
- Numbers are from this one PC and this one mod set; yours will differ.

#### Scope of the "same results" verification

- An **index** can change the scan order of an `INSERT ... SELECT` without `ORDER BY`, and with it the order of new rows (the
  game's Index is the row order). The 8 indexes were chosen one by one and kept only if the row order stayed the same.
  **"Final database identical row for row, order included" was verified for two mod sets only**: full Harmony in Diversity
  (in-game exported databases + offline replay) and vanilla Gathering Storm (offline replay, also identical to the database
  the game exported). Other mod sets were not verified; in theory a mod whose SQL does unordered inserts driven by these
  columns could get a different row order. Please report problems.
- The **policy card** script was compared offline inside the game's own Lua VM: 2,000 random changes, executed once with the
  original full list and once with the shortened one, end with the same cards. The same actions were
  also run in the game's own GameCore outside the game: the cards, the state of about 58,000 modifiers and the six yields of every
  city are the same as with the original.
- The **map tack** script was compared in the game's own GameCore outside the game: the unchanged code of Detailed Map Tacks ran on
  the same save with and without it, after loading, after one more turn and after a card change. The mod's cache tables, the yield
  text of 60 tacks, and the yields and placement of every district type on sampled plots were all the same.
- The **Lua fix** was compared offline with the original inside the game's own Lua VM: observed value pairs, small changes
  and random pairs all give identical final plot properties; without Harmony in Diversity it writes one log line and creates
  no table. In game, the player statistics recorded by the test groups with the fix were identical to the control group without it.

#### Without Harmony in Diversity

| Part | Behaviour |
|---|---|
| Faster loading | Works as usual. The 6 tables of the 8 indexes (Modifiers, RequirementSetRequirements, TraitModifiers, DynamicModifiers, UnitAbilityModifiers, DistrictModifiers) are created by the base game's `Base/Assets/Gameplay/Data/Schema/01_GameplaySchema.sql`; offline replay of the vanilla Gathering Storm content update with and without the mod: 0 differences. The gain on the unmodded game is small (see above). |
| Load/Save screens | Works as usual; unrelated to Harmony in Diversity (it replaces a base-game UI file). |
| Policy cards | Works as usual; unrelated to Harmony in Diversity. |
| Map tacks | Works as usual; unrelated to Harmony in Diversity. Does nothing without Detailed Map Tacks. |
| Lua fix | Does nothing: one `binarycompress=skipped` log line, no function replaced, no table created. |

#### Install

- **Steam Workshop**: subscribe, then enable it in Additional Content.
- **Zip**: download `Civ6Performance-0.5.0.zip` from [Releases](https://github.com/bingyang1132/civ6-performance/releases), extract the `Civ6Performance` folder into
  `Documents\My Games\Sid Meier's Civilization VI\Mods\` and enable it in Additional Content.

After enabling or disabling, **quit the game completely and start it again** for the Load/Save screen part (front-end UI
files are loaded at startup). The loading part, the Lua fix, the policy card part and the map tack part work from the next new game or save load.

#### Compatibility

- Game version 1.0.12.74, tested with Gathering Storm rules only.
- Another mod that replaces `LoadSaveMenu_Shared.lua` conflicts (the one loaded later wins; this mod uses LoadOrder 20000).
  None of the 150 Workshop mods on the author's PC does.
- SyncPresetMods (Workshop 3793501159) replaces `LoadGameMenu.lua` and is compatible (tested offline).
- Cheat Map Editor (1651487987) and Cheat Switch Civilization (1670906686) include this file in their own UI only to read its
  globals: compatible.
- UI mods not installed on the author's PC (e.g. CQUI) were not checked.
- The policy card part replaces no UI file: the game's own `CityBannerManager` and `ToolTipHelper` load it by its file name prefix,
  so it works together with mods that replace the government screen (Harmony in Diversity included).
- The map tack part is loaded by `ToolTipHelper` the same way; no file of Detailed Map Tacks is replaced or changed.
- The Lua fix uses LoadOrder 300010, after Harmony in Diversity's gameplay scripts.
- It can be enabled together with the full edition (which carries the same files and skips them, see above).

#### Multiplayer and uninstall

- Not tested in multiplayer. The indexes are dropped at the end of the content update, the load-screen part is UI only,
  the Lua fix gives the same plot properties as the original, the map tack part only affects what the interface shows, and a policy change is still the game's own request, so every
  machine executes the same list. All players should still use the same mods.
- `AffectsSavedGames=0`: saves do not record this mod, so saves made with it load fine after removing it. Disable it or
  delete the folder at any time.

### Item 2: Civ6 Performance (Full)

**Full edition 0.5.0 = all Lua/SQL of the Compatible edition (byte-identical) + this repository's own six plugins
Civ6Perf_GameCore and Civ6Perf_SyncFix (the 0.1.1 files, byte-identical), Civ6Perf_SaveList and Civ6Perf_ModQuery (new in 0.3.0), Civ6Perf_Yields (new in 0.4.0, updated to 0.2.0 in 0.5.0) and Civ6Perf_Terrain (new in 0.5.0) + the loader [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) 1.5.5** (DX11
and DX12): subscribe and play, nothing else to install. How it is put together: [full/README.md](full/README.md).

**The Civ6DllMods base plugin is temporarily removed.** 0.2.0 bundled the [Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) base plugin 1.0.0.4.
Players reported wrong character colours, broken borders and a multiplayer crash on entering the Medieval Era, caused by two
of its modules (UnlockModelLimit: DX11 buffers never released, handle exhaustion; GreatWorkOptimizer: nondeterministic skip,
multiplayer desync). 0.2.1 removed the base plugin as a hotfix, and a fix was sent to its authors (<https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7>).
0.2.2 brought back the great-work skip with our own plugin; 0.2.3 put the two 0.1.1 plugins back unchanged, so all
three speed-ups are back. Adding the base plugin back will be considered once its authors publish the fixed release.

**Default: automatic install.** Subscribe, enable this item and start a game (new or loaded). If the loader is not installed
yet, the first game installs it and asks you to restart the game; restart once and that's it, the loader updates itself from
then on. In the gear panel at the top right of the main menu, "enable global plugins" and "enable GameCore plugins" must be
ticked. If the loader is already installed, nothing changes.

**The two bundled loader files** (included with the loader author's permission, unchanged, from the official release package
`Civ6DllLoader-1.5.5.zip`):

| File (in `Binaries\Win64\` of the mod folder) | What it does | sha256 |
|---|---|---|
| `GameCore_XP2_Shell_FinalRelease.dll` | shell: loaded by the game only while the loader is not installed; copies the loader into the folder of the game's exe (as `winmm.dll`) and asks for a restart | `3a582c18352e37835cbf19ecfc7bb35fe85b8d611b3b8163d007b18e258d6391` |
| `Civ6DllLoader.runtime.dll` | the loader itself | `828591a4fe4a2b5a9443fdc66bc8f163caf30395973d80f59f2674692afc438d` |

`Data\Civ6PerformancePlugins_Config.sql` makes the game load the shell (the loader's documented method: point the Gathering
Storm GameCore at this mod's shell). Once installed, the loader always makes the game load its own GameCore and the shell is
not loaded again. This repository's MIT license does not cover these two files; source, version and sha256 are also in
`THIRD_PARTY_Civ6DllLoader.txt` in the mod folder. `HookAPI.h`, `rva_to_symbol.exe` and the other files of the package are not included.

**If the automatic install did not work** (normally, while the game loads, a window says "Civ6 DLL Loader installed. Click OK
to restart the game now.", and after the restart a gear button appears at the top right of the main menu):

**If you can, we strongly recommend an AI agent that can read and write files on your PC (for example one using DeepSeek; it
costs only a few cents): give it the link to this page and let it work through the checklist below, or let it do the manual
install. This solves more than 99% of problems.**

Check in this order:

1. Subscribed or enabled while the game was running: quit the game completely, start it again, then start a game (a newly
   enabled mod takes effect only after one game restart).
2. The ruleset must be Gathering Storm.
3. Disable other mods that replace the GameCore (DLL mods that do not use Civ6DllLoader): they take the
   same slot, so the shell is never loaded.
4. The loader currently supports the Steam version only.
5. If the game is on drive C, its folder may not be writable; move the game off drive C (Steam library → right-click Civilization VI →
   Properties → Installed Files → Move install folder).
6. Read `Logs\Civ6DllLoader_Shell.log`: if it does not exist, the shell was never loaded (see 1–3); if it says `failed` or
   `Loader missing`, writing the file failed and the same line gives the reason (`err=5` means no write permission, see 5). When the
   automatic install fails the game runs as usual, only the plugins are not active.
7. Installed, but the plugins do nothing: keep this item enabled, and tick both "enable global plugins" and "enable GameCore
   plugins" in the gear panel.

**Install the loader by hand** (if none of the above helps; once only):

1. Find `Binaries\Win64\Civ6DllLoader.runtime.dll` in this item's folder (Workshop: `steamapps\workshop\content\289070\3856548507\`
   in your Steam library folder; zip: `Mods\Civ6PerformancePlugins\`).
2. Copy it into the folder of the game's exe (Steam: `<game folder>\Base\Binaries\Win64Steam\`; right-click Civilization VI in
   the Steam library → Manage → Browse local files opens the game folder) and rename it to `winmm.dll`.
3. If that folder has a `version.dll` from an old loader version, delete it (or rename it to `version_Old.dll`); otherwise two loaders start.
4. Start the game; a gear button at the top right of the main menu means it is installed.

**To remove the loader**: first disable this item (while it is enabled, the shell installs the loader again in the next game),
then click "uninstall loader" at the bottom of the main-menu gear panel, or just delete that `winmm.dll`.

#### This repository's own six plugins

| File (in `Binaries\Win64\Plugins\` of the mod folder) | File version | sha256 |
|---|---|---|
| `GameCore\Civ6Perf_GameCore.dll` (GameCore plugin, loaded per game) | 0.1.0 | `f8ddb7b13b21574280d852b5f7740d3460e3c3e3e473a66dad9857f2862790fd` |
| `GameCore\Civ6Perf_GameCore.ini` (settings) | | `a6ccea1dccc255a453366e878de6c7970d28d32211cd25a7c333c642e716b51d` |
| `Global\Civ6Perf_SyncFix.dll` (Global plugin, loaded at game start) | 0.1.0 | `42d46af6fedf246e64edc4ce736a0a67e28f4a8511dd8903adf0642d6dcdbedc` |
| `Global\Civ6Perf_SyncFix.ini` (settings) | | `e35d327bcc5ba3c3a4040ad3d8d211146bec50f31600e6c4e6506104c7e5930a` |
| `Global\Civ6Perf_SaveList.dll` (Global plugin, new in 0.3.0) | 0.1.0 | `2f410125729660d715061f886373c791e16191b15d60d97e7d83598b341e48c6` |
| `Global\Civ6Perf_SaveList.ini` (settings) | | `da9c851a5cb4eef2c3fd2426a1ec1d74ec49d4bd90b9105702f870990781f009` |
| `Global\Civ6Perf_ModQuery.dll` (Global plugin, new in 0.3.0) | 0.1.0 | `1e687bd27aefdaff99e1508044731690df5c7a82ac88d15093e73c2948f86be4` |
| `Global\Civ6Perf_ModQuery.ini` (settings) | | `6d51803dfd6aa28b6c4060591b39d0350f272d65ecae00037e0598163c6624bf` |
| `GameCore\Civ6Perf_Yields.dll` (GameCore plugin, new in 0.4.0, updated in 0.5.0) | 0.2.0 | `e7c1131a355379f967af907aa89916f6b9ccb7696063aced1527e127db832c99` |
| `GameCore\Civ6Perf_Yields.ini` (settings) | | `ed97f0cbaa3f1b01d4172a95df1698849ffc33cf0fbd78976304ed47b6b7a59a` |
| `Global\Civ6Perf_Terrain.dll` (Global plugin, new in 0.5.0) | 0.1.0 | `85fd7bc5be98d62fb9a455a5b084bd8a6429e879169190f270032e74cc824f67` |
| `Global\Civ6Perf_Terrain.ini` (settings) | | `ab9e7affa06a1be6997e44cee27f7b575ae3dabde96ebdfd5ed111d906a51a39` |

The first four files are byte-identical to the ones shipped with 0.1.1 (the header of both inis still names the mod as it was called
then, "Civ6 Performance - Optional Plugins 0.1.1"). Source, offline tests and build scripts: [archive/plugins/](archive/plugins/README.md)
(`/Brepro`, rebuilds both DLLs byte for byte); for the other four: [full/SaveList/](full/SaveList), [full/ModQuery/](full/ModQuery), [full/Yields/](full/Yields) and [full/Terrain/](full/Terrain) (reproducible too). These are the functions; **none of them changes game results**, graphics or rendering:

| Function | What it does | Origin |
|---|---|---|
| `SkipHumanGreatWorks` (Civ6Perf_GameCore) | every turn the game also runs the "great work collection analysis" for human players (one run measured 93.9 s on turn 80 of the author's late-game save) and never applies its result to them; for humans the plugin only calls `CalculateGreatWorkValues` and sets the job's done flag (the same step the base game does at the end of that analysis) and skips the search itself; AI players are unchanged | done first by the GreatWorkOptimizer of Civ6DllMods |
| `FastPlotChangedRequirement` (Civ6Perf_GameCore, city scan) | when a plot changes owner or improvement, "city has improved resource" requirements no longer scan the whole map; the game's own test is applied to the changed plot only, with the same count, order and arguments of requirement updates as in the base game | written by this repository's author (later ported into CityPlotScan of the Civ6DllMods base plugin) |
| sync table fix (Civ6Perf_SyncFix, Global plugin) | registering or unregistering a modifier no longer compares along a chain tens of thousands long; faster save loading, turn processing and quitting to the main menu; a full table check at the start of every burst switches the fast path off on any difference | written by this repository's author (later ported into SyncArchiveIndex of the Civ6DllMods base plugin) |
| save list (Civ6Perf_SaveList, Global plugin) | opening the Load or Save page makes the engine read the header of every save, a few bytes at a time, more than 7,700 reads per save; now it is read in 64 KB blocks and still parsed by the engine's own code, with the same result. Cloud saves are not affected | written by this repository's author |
| main menu and Mods page (Civ6Perf_ModQuery, Global plugin) | main menu clicks and the Mods page ask the mod database more than a thousand times, and every query used to lock and unlock the file by itself; now one click takes one lock. When the Workshop item of a mod is looked up, characters that are identical in both paths are skipped. The answers are the same | written by this repository's author |
| yield calculation (Civ6Perf_Yields) | when policy cards or the government change, the original recomputes all interface data of a city and of the player for every single bonus applied to that city (about 1,500 times); now once per city and card (about 67 times). While computing yields the engine also builds every line of the yield tooltips, inserted in order. For every line inserted the original deep-copies all the lines behind it several times; now they are only moved. Looking up a building's yield bonus, the original fetches the player's building table again for almost every entry; now once for the whole list. The results are the same | written by this repository's author |
| resource yields and amenities (Civ6Perf_Yields, two parts new in 0.5.0) | `FastResourceYields`: to count how many resource types a city has improved, the original walks the city's plots once per resource type; now once in all. It only matters with a bonus that gives yields per improved resource type. `FastEntertainmentAmenities`: for amenities from entertainment, the city is asked whether it has a building before the building's data is looked up. The results are the same | written by this repository's author |
| terrain (Civ6Perf_Terrain, Global plugin, new in 0.5.0) | before terrain is generated for a loaded save or a new game, the engine lists the plots near every small piece of terrain, and scans the whole map for each piece (about 37 million tests on a 106×66 map); now only the plots nearby are looked at, with the same formulas, giving the same plots in the same order | written by this repository's author |

Because four of them are Global plugins, both "enable global plugins" and "enable GameCore plugins" must be ticked in the
main-menu gear panel. Each part can be switched off in its ini. If another plugin already hooks the same address, that part
steps back and logs it. Logs: `Logs\Civ6Perf_GameCore.log` (one line per turn), `Logs\Civ6Perf_SyncFix.log`,
`Logs\Civ6Perf_SaveList.log` (one line per opened list), `Logs\Civ6Perf_ModQuery.log` (one line per slow or query-heavy click), `Logs\Civ6Perf_Yields.log`,
`Logs\Civ6Perf_Terrain.log` and `Civ6DllLoader_Loader.log`; the automatic install is logged in `Logs\Civ6DllLoader_Shell.log`.

#### Measured (the author's PC, this project's own 0.1.x plugins)

Measured with the two plugins of 0.1.x (same conditions as above: full Harmony in Diversity, the author's late-game save around
turn 80; 2026-12-13 and 2026-12-14). 0.5.0 ships these two byte-identical to 0.1.1. The other four plugins: [REPORT.md](REPORT.md), sections 4 and 5.

| GameCore time of one late-game turn (turn 81) | s |
|---|---|
| without (and without Civ6DllMods) | 218.0 |
| skip of the human great-work search (done before by Civ6DllMods) and the Lua fix of the Compatible edition (new), both on; never measured apart | 57.8 |
| + the city scan and sync table fixes (new) | **33.5** |

Direct measurements of the two parts of the middle step (no run had only one of them on):

| Part | Direct measurement | Condition |
|---|---|---|
| Skip of the human great-work search (done before by Civ6DllMods) | one search for the human: 93.9 s | turn 80, the run with both off; in another test the same wait was 132.0 s (turn 80) and 160.2 s (turn 81), inferred to be mostly this search |
| Lua fix of the Compatible edition (new) | Lua at the human turn start 15.1 -> 5.7 s (turn 80), 4.8 -> 1.8 s (turn 81) | PlayerTurnStarted |

The two do not add up to the 160.2 s of the middle step: the great-work search costs a different amount each turn, and the
remainder is not assigned to either. Details: [REPORT.md](REPORT.md).

| Save load (start of loading to loaded) | s |
|---|---|
| Compatible edition only | 143 |
| + sync table fix (UNSERIALIZE phase 69.3 s -> 13.2 s) | **79** |

Numbers are from one PC and one save; with fewer mods or a smaller map the gain is much smaller.

#### How the results were checked

- Verify modes of 0.1.x: the city scan compared 500,000 fast checks and the sync table fix about 74,000 register/unregister
  operations, **0 mismatches**; the whole-table audit passed on every burst.
- Turns 79–82 of the test save: the player statistics (`Player_Stats.csv`) of the same turn and player were identical across
  the test runs (different plugin sets); the control run without plugins covers turns 79–80.
- Source, offline tests and address-check scripts of the two plugins are in [archive/plugins/](archive/plugins/README.md) (they
  rebuild the DLLs released in 0.1.1 byte for byte); these two DLLs of 0.5.0 are those 0.1.1 files.
- Civ6Perf_SaveList: about 62,000 reads of the engine's own parser compared offline with and without the plugin, byte-identical
  (DX11 and DX12); in game (DX12, 2026-12-21) the Load and Save pages were opened in the main menu and in game, a save was
  loaded, a new one written and loaded again, with no problem found. DX11 has not been tested in game.
- Civ6Perf_ModQuery: all query results and 400,000 random path comparisons were compared offline with and without the plugin
  (DX11 and DX12, a copy of the mod database), all equal, writes and rollbacks work; in game (DX12, 2026-12-22) the Mods page was
  opened, a mod disabled and enabled again and the Load page opened, with no problem found. DX11 has not been tested in game.
- Civ6Perf_Yields: the original and the plugin's functions were compared offline call by call, all 25 tests pass; the game's own
  GameCore was also run outside the game on a save with 104 cities (all policies removed, two government changes, one whole AI
  turn): about 39 million look-ups and 460,000 insertions compared with the original, 0 mismatches. In game (DX12, 2026-12-26)
  cards were changed, the government switched and the empty slots filled; after each step the six yields in the top bar were the
  same as without the mod. The two parts new in 0.5.0: offline, every call on two saves (late and early game) compared with
  the original, and the complete state of the late-game save after one more turn is byte-identical to the original; in game (DX12,
  2026-12-27) 15,000 + 41,518 calls compared, 0 mismatches. DX11 has not been tested in game.
- Civ6Perf_Terrain: offline (DX11 and DX12, 1,000 random maps and 3,000 calls each) the game's own code created, read and freed the lists, byte-identical
  with and without the plugin; in game (DX12, 2026-12-27) a test build was compared with the original during three save loads, with the
  same plots in the same order all three times; the release build then loaded a save, played one turn and returned to the main menu
  without problems. DX11 has not been tested in game.
- This is what the author checked, not a guarantee.

#### Install

1. **Steam Workshop**: subscribe and enable it in Additional Content. **Zip**: download `Civ6PerformancePlugins-0.5.0.zip`
   from [Releases](https://github.com/bingyang1132/civ6-performance/releases), extract the `Civ6PerformancePlugins` folder into
   `Documents\My Games\Sid Meier's Civilization VI\Mods\` and enable it. The result must be `Mods\Civ6PerformancePlugins\Civ6PerformancePlugins.modinfo`. With an extra folder level (for example `Mods\Civ6PerformancePlugins-<version>\Civ6PerformancePlugins\`) the loader does not find the plugin: the mod can be enabled but has no effect.
2. Start a game. If the loader is not installed yet, it installs itself and asks for a restart; restart once (if the
   automatic install does not work, follow the checklist at the start of this section).
3. Loader already installed: **quit the game completely and start it again** (a newly enabled mod takes effect only after a restart).

#### Compatibility, multiplayer, uninstall

- **Can be enabled together with the Compatible edition**, but the full edition alone is enough; see the top of this page.
- **Current game build only** (Steam 1.0.12.74, Gathering Storm rules). On another version the plugins stay inactive and the
  log says why.
- **Multiplayer is untested**; every player must run the same plugins with the same settings.
- **Cannot be used together with DLL mods that replace the GameCore** (use the Compatible edition for that): c6se mods and similar change the `GameCores` table so that the game loads their own whole GameCore. Once the loader is installed and any GameCore plugin is enabled, the original GameCore is loaded when a game starts, so those mods are not loaded (`Civ6DllLoader_Loader.log`: `LoadDLL: N GameCore plugin candidate(s), taking over`).
- **Exception**: c6se-based DLL mods can be used in the same game with the [c6se Plugin Bridge](https://steamcommunity.com/sharedfiles/filedetails/?id=3858593430) ([GitHub](https://github.com/bingyang1132/civ6-c6se-plugin-bridge)).
- **Compatible with other Civ6DllLoader plugins**: if two plugins hook the same address only one takes effect, and the log says so.
- `AffectsSavedGames=0`: saves do not depend on this mod; disable or delete it at any time, then restart the game.
  0.5.0 does not change game results.

### Repository layout

| Path | Contents |
|---|---|
| `Civ6Performance/` | the mod folder of item 1 (same as on the Workshop and in the zip) |
| `full/` | item 2 (full edition): how it is put together, the source of Civ6Perf_SaveList, Civ6Perf_ModQuery, Civ6Perf_Yields and Civ6Perf_Terrain (`full/SaveList/`, `full/ModQuery/`, `full/Yields/`, `full/Terrain/`), and the mod's own text files (modinfo, readme, the six plugin inis, `Config.sql`, ...; no binaries, no second copy of the Compatible edition's Lua/SQL) |
| `archive/plugins/` | source and offline tests of the other two plugins the full edition ships (Civ6Perf_GameCore, Civ6Perf_SyncFix), see [archive/plugins/README.md](archive/plugins/README.md) |
| `devtools/` | measuring and verification tools (not for normal play), see [devtools/README.md](devtools/README.md) |
| `REPORT.md` | measurement report: all numbers with conditions and baselines; which fixes were done before and which are new |
| `CHANGELOG.md` | changelog of both items |

These two plugins were used in 0.1.x; from 0.2.0 on the equivalent functions of the Civ6DllMods base plugin replace them (the
city scan and the sync table fix were ported into Civ6DllMods), so their source moved from `plugins/` to `archive/plugins/`.
With the base plugin temporarily removed, the full edition ships these two plugins again since 0.2.3 (the 0.1.1 files, unchanged); their
source stays in `archive/plugins/`.

### Developer tools (`devtools/`)

Measuring and verification tools, **not for normal play**. Python scripts (Python 3.12) are read-only on game files and logs.
In short: `content_replay.py` replays the gameplay-database part of one content update from Modding.log offline (deferred
foreign keys like the game; `--pre-sql`, `--inject`), `db_diff.py` compares two databases row by row in rowid order,
`load_phases.py` and `newgame_load_check.py` read load timings from the logs, `turn_times.py` and the measurement-only mod
`AutoCivPerf_TurnTimer` measure end-turn times, `AutoCivPerf_Profiler/` is a GameCore profiler plugin (needs Civ6DllLoader
1.5.5; source + host mod), `build_loadscreen_mod.py` regenerates the replacement Lua from your own game file (`--check`
verifies the shipped file), and `loadscreen_harness/` compares the original and the replacement inside the game's own Lua VM
(HavokScript_FinalRelease.dll loaded from the game folder; the game is not started).
Give the game folder with `--game` or the `CIV6_GAME_DIR` environment variable.

### Thanks

Thanks to 利牙菠萝 for sponsoring this work.

Thanks to Claude for its help. This credit is for the work itself and is not an endorsement of any company.

Thanks to [Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) and its
contributors: the base plugin is their joint work (bundled with 0.2.0, temporarily removed), and
skipping the human great-work search was first done by its GreatWorkOptimizer. Thanks to the author of [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) for allowing the full edition to
include the loader.

### License

MIT, see [LICENSE](LICENSE). `Civ6Performance/UI/FrontEnd/LoadSaveMenu_Shared.lua` is a modified copy of a game file (the original is
copyright Firaxis Games) and is meant for use as a Civilization VI mod only. `GameCore_XP2_Shell_FinalRelease.dll` and
`Civ6DllLoader.runtime.dll` bundled with the full edition are the original Civ6DllLoader 1.5.5 files, included with their
author's permission; these two files are not covered by the MIT license (see `full/Civ6PerformancePlugins/THIRD_PARTY_Civ6DllLoader.txt`).
Changelog: [CHANGELOG.md](CHANGELOG.md).
