# 文明6性能优化 / Civ6 Performance

[中文](#中文) | [English](#english)

## 中文

这个仓库是文明6性能优化mod的源码，包含两个创意工坊条目。MIT 许可（第二个条目随附的两个 Civ6DllLoader 文件除外，见下）：

| 条目 | 版本 | 需要 | 作用 |
|---|---|---|---|
| **文明6性能优化**（仓库根目录 `Civ6Performance/`） | 0.1.1 | 无，只用 SQL 和 Lua | 大量模组下开局和读档更快、读档页点选不卡；配合和而不同时过回合更快 |
| **文明6性能优化-可选插件**（`plugins/`） | 0.1.1 | 无需另装：自带 [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) 1.5.5 | 原生插件：后期回合的 GameCore 时间和读档时间大幅缩短 |

**每项优化的实测效果**（作者的电脑，和而不同全套 + 百余个模组，后期存档第 80 回合左右；开新局和读档页两项是小地图新局）

| 条目 | 优化的部分 | 原来 | 现在 |
|---|---|---:|---:|
| 文明6性能优化 | 开新局：模组组件应用（加载索引，新） | 25.2 s | **10.9 s** |
| | 读档：模组组件应用（加载索引，新） | 28.1 s | **10.7 s** |
| | 读档页点选一个存档（新） | 1.3–1.5 s | **0.12–0.39 s** |
| | 人类回合开始的和而不同 Lua（Lua 修复，新） | 15.1 s | **5.7 s** |
| 文明6性能优化-可选插件 | 每回合替人类跑的巨作搜索（跳过，Civ6DllMods 已做过） | 94–160 s | **0 s** |
| | 后期一回合，巨作已跳过（城市扫图 + 同步表修复） | 57.8 s | **33.5 s** |
| | 读档（同步表修复） | 143 s | **79 s** |
| **两个条目一起** | **后期一回合的游戏核心时间** | **218 s** | **33.5 s** |
| | **按下“结束回合”到真正轮到你** | **202 s** | **56 s** |

两个条目互相独立，可以只装一个，也可以一起用。全部实测数字、条件和基线，以及哪些修复是前人做过的、哪些是新的，见
[实测报告 REPORT.md](REPORT.md)。

- 文明6性能优化：创意工坊：<https://steamcommunity.com/sharedfiles/filedetails/?id=3856548311>
- 文明6性能优化-可选插件：创意工坊：<https://steamcommunity.com/sharedfiles/filedetails/?id=3856548507>

### 第一个条目：文明6性能优化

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

读档页的部分会在 Lua.log 里写以 `[AutoCivPerf_LoadScreen]` 开头的计时行（每次打开页面、点选存档时各一两行，
不会每帧写）；Lua 修复写以 `CIV6PERF_LUAFIX` 开头的行（加载时一行，之后每回合一行计数）。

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

- 两局导出的玩法数据库逐表逐行比较：579 张表、192,297 行，**0 差异，表结构 0 差异**（游戏自己的 SQLite 下）。
- 打开读档页时引擎读取存档列表的约 1 s 没有变化（在引擎里，Lua 改不了）。
- **原版（不装大型模组）几乎没有可见的提速**：原版开局的数据库文件本来只要约 1 s。离线重放风云变幻原版的内容更新：
  约 2.3–2.9 s → 1.3–1.8 s，最终数据库 0 差异。
- 数字只来自这一台电脑和这一套模组；你的电脑、你的模组组合下的效果会不同。

#### 结果不变的验证范围

- **索引**可能改变没有 `ORDER BY` 的 `INSERT … SELECT` 的扫描顺序，从而改变新行的顺序（游戏里的 Index 就是行序）。
  这 8 个索引是逐个测过、确认不改变行序后才选的。**“最终数据库逐行（含行序）一致”只对两种模组组合验证过**：
  和而不同全套（游戏内导出库比较 + 离线重放）和风云变幻原版（离线重放，并与游戏导出的原版库逐行比较一致）。
  其他模组组合没有验证；理论上某个模组的 SQL 如果恰好用到这几列做无序插入，行序可能不同。遇到问题请反馈。
- **Lua 修复**在游戏自己的 Lua 虚拟机里离线对比了原函数和新函数：观测到的取值对、相邻小变化和随机取值对，最终
  地块属性全部相同；没有和而不同时只写一行日志、不创建任何表。实机测试中，开着 Lua 修复的测试组记录的玩家统计数据和不装时的对照组逐项相同。

#### 没有和而不同时

| 部分 | 行为 |
|---|---|
| 加载加速 | 照常工作。8 个索引所在的 6 张表（Modifiers、RequirementSetRequirements、TraitModifiers、DynamicModifiers、UnitAbilityModifiers、DistrictModifiers）都由本体的 `Base/Assets/Gameplay/Data/Schema/01_GameplaySchema.sql` 建立；风云变幻原版内容更新的离线重放：装与不装 0 差异。原版本身提速很小（见上）。 |
| 读档/存档页 | 照常工作，与和而不同无关（替换的是本体的界面文件）。 |
| Lua 修复 | 什么都不做：一行 `binarycompress=skipped` 日志，不替换任何函数，不创建任何表。 |

#### 安装

- **创意工坊**：订阅后在“额外内容”里启用。
- **压缩包**：从 [Releases](https://github.com/bingyang1132/civ6-performance/releases) 下载 `Civ6Performance-0.1.1.zip`，把里面的 `Civ6Performance` 文件夹解压到
  `文档\My Games\Sid Meier's Civilization VI\Mods\`，然后在“额外内容”里启用。

启用或停用后要**完全退出游戏再启动**，读档页的改动才生效（主菜单的界面文件只在启动时加载）；加载加速和 Lua 修复对
下一次开局/读档就生效。

#### 兼容性

- 游戏版本 1.0.12.74，只在风云变幻规则下测过。
- 其他替换 `LoadSaveMenu_Shared.lua` 的模组会和本模组冲突（加载顺序靠后的生效，本模组是 20000）。作者电脑上的 150 个
  工坊模组里没有这样的模组。
- 工坊“模组同步全能王”（SyncPresetMods，3793501159）替换的是 `LoadGameMenu.lua`，与本模组兼容（已离线测试）。
- Cheat Map Editor（1651487987）、Cheat Switch Civilization（1670906686）在自己的界面里 include 这个文件，只读取其中的全局变量，兼容。
- CQUI 等没有安装在作者电脑上的界面模组没有检查过。
- Lua 修复的加载顺序是 300010，在和而不同的游戏脚本之后。

#### 多人游戏与卸载

- 没有在多人游戏里测试过。索引在内容更新结束时删掉；读档页的部分只是界面文件；Lua 修复得到的地块属性与原函数相同。
  所有玩家最好使用同样的模组。
- `AffectsSavedGames=0`：存档不记录本模组，装着它存的档卸载后照样能读。随时可以在“额外内容”里停用或删除文件夹。

### 第二个条目：文明6性能优化-可选插件

**自带加载器 [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) 1.5.5**（支持 DX11 和 DX12），订阅即用，不用另外安装。

**默认：自动安装。** 订阅并启用本条目，开一局（新游戏或读档都行）。还没装加载器时，第一次会自动装好并提示重启游戏；
重启一次即可，以后加载器自动更新。主菜单右上角齿轮面板里的“启用全局插件”和“启用游戏核心插件”两项要勾上。
已经装过加载器的，什么都不会变。

**随附的两个文件**（加载器作者同意随附，原样未改，来自官方发布包 `Civ6DllLoader-1.5.5.zip`）：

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

#### 做了什么

| 插件 / 开关 | 默认 | 作用 |
|---|---|---|
| `Civ6Perf_GameCore.dll`（GameCore 插件，每局加载）: `SkipHumanGreatWorks` | 开 | 每回合游戏会替人类玩家也跑一遍“巨作收藏分析”（AI 摆放巨作的搜索；作者的后期存档上第 80 回合实测单次 93.9 s，另一次测试里同一段等待 132–160 s），算出的方案对人类从不执行。现在对人类只计算巨作价值（原版在这项分析结尾做的同一步），跳过搜索。AI 不受影响。**这一项 Civ6DllMods 已经做过**，见下。 |
| 同上: `FastPlotChangedRequirement` | 开 | 任何一格的归属或改良变化时，每个“城市拥有已改良的某资源”条件（REQUIREMENT_CITY_HAS_RESOURCE_TYPE_IMPROVED）都把全图逐格扫一遍，只为判断变化的那一格是不是自己城市的。现在只用游戏自己的同一个判断检查那一格；条件更新的次数、顺序和参数与原版逐一相同。 |
| 同上: `VerifyPlotChanged` | 0 | 校验模式：前 N 次同时运行原来的全图扫描并比较，不一致写日志。 |
| `Civ6Perf_SyncFix.dll`（全局插件，游戏启动时加载）: `Enable` | 1 | 同步表修复：修改器登记/注销时，游戏要沿一条几万长的链表逐个比较。现在用侧索引直接找到，表本身的内容和顺序与原版相同。读档、回合处理和退出到主菜单都更快。 |
| 同上: `Verify` / `Audit` | 0 / 1 | `Verify=N`：前 N 次用原版方式核对；`Audit=1`：每批开始时整表核对一次（几毫秒）。不一致就关闭快速路径，之后全部走原函数。 |

开关在模组文件夹 `Binaries\Win64\Plugins\` 下的 `Civ6Perf_GameCore.ini` 和 `Civ6Perf_SyncFix.ini` 里，每一项都可以单独关闭。
日志：`Logs\Civ6Perf_GameCore.log`（每回合一行计数）、`Logs\Civ6Perf_SyncFix.log`、`Civ6DllLoader_Loader.log`；自动安装记在 `Logs\Civ6DllLoader_Shell.log`。

#### 与 Civ6DllMods 的关系

**跳过人类巨作搜索是前人做过的**：[Civ6DllMods](https://github.com/sociometry/Civ6DllMods) 的 Civ6BasePlugin_GameCore（GreatWorkOptimizer
模块）早已对人类玩家跳过这项搜索。`SkipHumanGreatWorks` 做的是**同一件事**，挂钩同一个地址（`AI::CultureAi_GreatWorks::Execute`），
是为没装 Civ6DllMods 的玩家重复它。Civ6DllLoader 每个地址只允许一个插件挂钩：它先占了地址时，本项自动让出并在日志里写明，
本插件的其他部分照常工作。本条目新做的是另外两部分（城市扫图修复、同步表修复），第一个条目新做的是加载索引、读档/存档页和
和而不同 Lua 修复。**已经在用 Civ6DllMods 的玩家照样明显提速**：城市扫图和同步表两项在巨作已跳过的基础上又把后期回合
省了 42%（57.8 → 33.5 s），加上 Lua 修复估计再少 40% 以上；读档减半（143 → 72 s）全部来自本项目（这种组合没有实测，见 [REPORT.md](REPORT.md)）。

#### 实测效果（作者的电脑）

条件同上（和而不同全套，作者的后期存档，第 80 回合左右；2026-12-13、2026-12-14）。

| 一个后期回合（第 81 回合）的 GameCore 时间 | 秒 |
|---|---|
| 不装（也没有 Civ6DllMods） | 218.0 |
| 跳过人类巨作搜索（Civ6DllMods 已做过）和第一个条目的 Lua 修复（新）同开；两项没有分开测过 | 57.8 |
| 再加 FastPlotChangedRequirement 和同步表修复（新） | **33.5** |

中间一步的两项各自的直接测量（没有只开其中一项的测试）：

| 项 | 直接测量 | 条件 |
|---|---|---|
| 跳过人类巨作搜索（Civ6DllMods 已做过） | 替人类跑一次搜索 93.9 s | 第 80 回合，两项都没开的那组测试；另一次测试里同一段等待 132.0 s（第 80 回合）、160.2 s（第 81 回合），推断大部分是这项搜索 |
| 第一个条目的 Lua 修复（新） | 人类回合开始的 Lua 15.1 → 5.7 s（第 80 回合）、4.8 → 1.8 s（第 81 回合） | PlayerTurnStarted |

两项加起来不到中间一步的 160.2 s：巨作搜索每回合耗时不同，差额不分给任何一项。详见 [REPORT.md](REPORT.md)。

| 读档（开始读档到加载完成） | 秒 |
|---|---|
| 不装本条目（已装第一个条目） | 143 |
| 同步表修复（其中 UNSERIALIZE 阶段 69.3 s → 13.2 s） | **79** |

数字只来自这一台电脑和这一个存档；模组少、地图小时提速会小得多。

#### 怎么验证结果没变

- 校验模式：`VerifyPlotChanged` 比较了 500,000 次快速判断，同步表修复的 `Verify` 比较了约 74,000 次登记/注销，**0 次不一致**；
  `Audit` 每批都通过。
- 测试存档第 79–82 回合：各轮测试（不同插件组合）中同一回合、同一玩家的统计数据（`Player_Stats.csv`）逐项相同；不开插件的对照组覆盖第 79–80 回合。
- 离线：两个插件各有离线测试（`plugins/test.ps1`），地址核对脚本逐字节核对游戏文件（`plugins/*/tools/`）。
- 这些是作者做过的验证，不是保证。遇到异常请关掉对应开关并反馈。

#### 安装

1. **创意工坊**：订阅后在“额外内容”里启用。**压缩包**：从 [Releases](https://github.com/bingyang1132/civ6-performance/releases) 下载
   `Civ6PerformancePlugins-0.1.1.zip`，把 `Civ6PerformancePlugins` 文件夹解压到 `文档\My Games\Sid Meier's Civilization VI\Mods\`，再启用。
2. 开一局。还没装加载器时会自动装好并提示重启，重启一次即可（自动安装没成功时按本节开头的排查清单处理）。
3. 已经装过加载器的：**完全退出游戏再启动**（全局插件在游戏启动时加载）。

#### 兼容性、多人游戏、卸载

- **只支持当前游戏版本**（Steam 1.0.12.74，风云变幻规则）。插件挂钩前逐字节核对要用到的每个地址；版本不符时拒绝生效，
  日志写明原因。
- **多人游戏没有测试过**：所有玩家必须使用同样的插件和同样的设置。
- **不能和替换游戏核心的 DLL 模组同时使用**：c6se 等模组通过改 `GameCores` 表让游戏加载它们自己的整份 GameCore。加载器装好后，只要有游戏核心插件启用，开局时就直接加载原版 GameCore，这类模组不会被加载（`Civ6DllLoader_Loader.log`：`LoadDLL: N GameCore plugin candidate(s), taking over`）。
- **例外**：[四环上人口](https://steamcommunity.com/sharedfiles/filedetails/?id=3220078106)这类基于 c6se 的 DLL 模组可以配合 [c6se 插件桥接](https://steamcommunity.com/sharedfiles/filedetails/?id=3858593430)（[GitHub](https://github.com/bingyang1132/civ6-c6se-plugin-bridge)）和本条目同局使用。
- **和 Civ6DllLoader 框架下的其他插件兼容**：替换游戏核心的 DLL 模组各自加载自己的整份 GameCore，彼此不能同开；Civ6DllLoader 加载原版 GameCore，再把各个插件一起装进去，解决了这个问题。两个插件挂同一个地址时只有一个生效，本插件会在日志里写明。想要四环或政策卡掉卡修复，可以用 Civ6DllLoader 框架下的兼容版 [城市范围扩展（兼容版）](https://steamcommunity.com/sharedfiles/filedetails/?id=3857527441)（源码：<https://github.com/bingyang1132/civ6-expanded-city-range>） 和 [政策卡掉卡修复（兼容版）](https://steamcommunity.com/sharedfiles/filedetails/?id=3857527645)（源码：<https://github.com/bingyang1132/civ6-policy-expiry-fix>），能和本条目同时启用。
- `AffectsSavedGames=0`：存档不依赖本模组。随时可以停用或删除，之后重启游戏。
- 源码、构建和离线测试见 [plugins/README.md](plugins/README.md)。

### 仓库结构

| 路径 | 内容 |
|---|---|
| `Civ6Performance/` | 第一个条目的模组文件夹（与创意工坊、压缩包相同） |
| `plugins/` | 第二个条目：模组文件夹 `Civ6PerformancePlugins/`、两个插件的源码、离线测试、地址核对脚本 |
| `devtools/` | 测量和验证工具（不是正常游戏用的），见 [devtools/README.md](devtools/README.md) |
| `REPORT.md` | 实测报告：全部数字、条件和基线，哪些修复是前人做过的、哪些是新的 |
| `CHANGELOG.md` | 两个条目的更新日志 |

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

感谢 利牙菠萝 的赞助。本项目在 Claude 的帮助下完成。跳过人类巨作搜索这一项最早由
[Civ6DllMods](https://github.com/sociometry/Civ6DllMods) 的 GreatWorkOptimizer 实现，感谢其作者。感谢
[Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) 的作者同意第二个条目随附加载器。

### 许可

MIT，见 [LICENSE](LICENSE)。`Civ6Performance/UI/FrontEnd/LoadSaveMenu_Shared.lua` 由游戏原文件改写而来（原文件版权归 Firaxis Games），
只能用于《文明6》模组。`plugins/Civ6PerformancePlugins/Binaries/Win64/` 里的 `GameCore_XP2_Shell_FinalRelease.dll` 和
`Civ6DllLoader.runtime.dll` 是 Civ6DllLoader 1.5.5 的原版文件，经其作者同意随附，不在 MIT 许可范围内（见
`plugins/Civ6PerformancePlugins/THIRD_PARTY_Civ6DllLoader.txt`）。更新日志见 [CHANGELOG.md](CHANGELOG.md)。

---

## English

This repository holds two Civilization VI performance improvement mods (two Steam Workshop items), MIT licensed (except the two Civ6DllLoader files bundled with item 2, see below):

| Item | Version | Needs | What it does |
|---|---|---|---|
| **Civ6 Performance** (`Civ6Performance/` at the root) | 0.1.1 | nothing; pure SQL and Lua | faster new-game and save loading with large mod sets, no lag in the Load/Save screens, faster turns with Harmony in Diversity |
| **Civ6 Performance - Optional Plugins** (`plugins/`) | 0.1.1 | nothing extra: [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) 1.5.5 included | native plugins: much shorter late-game GameCore turn time and save loading |

**Measured gain of each fix** (the author's PC, full Harmony in Diversity + about a hundred mods, late-game save around turn 80;
the new-game and Load-screen rows are from a small-map new game)

| Item | What was optimized | Before | Now |
|---|---|---:|---:|
| Civ6 Performance | New game: applying mod components (load indexes, new) | 25.2 s | **10.9 s** |
| | Loading a save: applying mod components (load indexes, new) | 28.1 s | **10.7 s** |
| | Clicking a save in the Load screen (new) | 1.3–1.5 s | **0.12–0.39 s** |
| | Harmony in Diversity Lua at the human turn start (Lua fix, new) | 15.1 s | **5.7 s** |
| Civ6 Performance - Optional Plugins | Great-work search the game runs for the human every turn (skipped; done before by Civ6DllMods) | 94–160 s | **0 s** |
| | One late-game turn, great works already skipped (city scan + sync table fix) | 57.8 s | **33.5 s** |
| | Loading a save (sync table fix) | 143 s | **79 s** |
| **Both items** | **GameCore time of one late-game turn** | **218 s** | **33.5 s** |
| | **End Turn until it is really your turn** | **202 s** | **56 s** |

The two items are independent: use either one or both. All measurements with their conditions and baselines, and which fixes were
done before and which are new: [measurement report REPORT.md](REPORT.md).

- Civ6 Performance: Steam Workshop: <https://steamcommunity.com/sharedfiles/filedetails/?id=3856548311>
- Civ6 Performance - Optional Plugins: Steam Workshop: <https://steamcommunity.com/sharedfiles/filedetails/?id=3856548507>

### Item 1: Civ6 Performance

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

The load-screen part writes timing lines starting with `[AutoCivPerf_LoadScreen]` to Lua.log (one or two per opening or click,
never per frame); the Lua fix writes lines starting with `CIV6PERF_LUAFIX` (one at load, then one counter line per turn).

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

- Exported gameplay databases of the two games compared table by table, row by row: 579 tables, 192,297 rows,
  **0 differences, 0 schema differences** (with the game's own SQLite).
- The engine's ~1 s read of the save list when the Load screen opens is unchanged (engine side, not reachable from Lua).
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
- The **Lua fix** was compared offline with the original inside the game's own Lua VM: observed value pairs, small changes
  and random pairs all give identical final plot properties; without Harmony in Diversity it writes one log line and creates
  no table. In game, the player statistics recorded by the test groups with the fix were identical to the control group without it.

#### Without Harmony in Diversity

| Part | Behaviour |
|---|---|
| Faster loading | Works as usual. The 6 tables of the 8 indexes (Modifiers, RequirementSetRequirements, TraitModifiers, DynamicModifiers, UnitAbilityModifiers, DistrictModifiers) are created by the base game's `Base/Assets/Gameplay/Data/Schema/01_GameplaySchema.sql`; offline replay of the vanilla Gathering Storm content update with and without the mod: 0 differences. The gain on the unmodded game is small (see above). |
| Load/Save screens | Works as usual; unrelated to Harmony in Diversity (it replaces a base-game UI file). |
| Lua fix | Does nothing: one `binarycompress=skipped` log line, no function replaced, no table created. |

#### Install

- **Steam Workshop**: subscribe, then enable it in Additional Content.
- **Zip**: download `Civ6Performance-0.1.1.zip` from [Releases](https://github.com/bingyang1132/civ6-performance/releases), extract the `Civ6Performance` folder into
  `Documents\My Games\Sid Meier's Civilization VI\Mods\` and enable it in Additional Content.

After enabling or disabling, **quit the game completely and start it again** for the Load/Save screen part (front-end UI
files are loaded at startup). The loading part and the Lua fix work from the next new game or save load.

#### Compatibility

- Game version 1.0.12.74, tested with Gathering Storm rules only.
- Another mod that replaces `LoadSaveMenu_Shared.lua` conflicts (the one loaded later wins; this mod uses LoadOrder 20000).
  None of the 150 Workshop mods on the author's PC does.
- SyncPresetMods (Workshop 3793501159) replaces `LoadGameMenu.lua` and is compatible (tested offline).
- Cheat Map Editor (1651487987) and Cheat Switch Civilization (1670906686) include this file in their own UI only to read its
  globals: compatible.
- UI mods not installed on the author's PC (e.g. CQUI) were not checked.
- The Lua fix uses LoadOrder 300010, after Harmony in Diversity's gameplay scripts.

#### Multiplayer and uninstall

- Not tested in multiplayer. The indexes are dropped at the end of the content update, the load-screen part is UI only, and
  the Lua fix gives the same plot properties as the original. All players should still use the same mods.
- `AffectsSavedGames=0`: saves do not record this mod, so saves made with it load fine after removing it. Disable it or
  delete the folder at any time.

### Item 2: Civ6 Performance - Optional Plugins

**The loader, [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) 1.5.5, is included** (DX11 and DX12): subscribe and play,
nothing else to install.

**Default: automatic install.** Subscribe, enable this item and start a game (new or loaded). If the loader is not installed
yet, the first game installs it and asks you to restart the game; restart once and that's it, the loader updates itself from
then on. In the gear panel at the top right of the main menu, "enable global plugins" and "enable GameCore plugins" must be
ticked. If the loader is already installed, nothing changes.

**The two bundled files** (included with the loader author's permission, unchanged, from the official release package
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

#### What it does

| Plugin / setting | Default | What it does |
|---|---|---|
| `Civ6Perf_GameCore.dll` (GameCore plugin, loaded per game): `SkipHumanGreatWorks` | on | Every turn the game also runs the "great work collection analysis" (the AI's great-work placement search; one run measured 93.9 s on turn 80 of the author's late-game save, and the same wait was 132–160 s in another test) for human players and never applies its result to them. Now only the great-work values are computed for humans (the same step vanilla does at the end of that job) and the search is skipped. AI players are unchanged. **Civ6DllMods already did this**, see below. |
| same: `FastPlotChangedRequirement` | on | Whenever a plot changes owner or improvement, every "city has improved resource" requirement (REQUIREMENT_CITY_HAS_RESOURCE_TYPE_IMPROVED) scans the whole map only to find out whether that one plot belongs to its city. Now the game's own test is applied to that plot only; requirement updates happen with the same count, order and arguments as in vanilla. |
| same: `VerifyPlotChanged` | 0 | verify mode: the first N calls also run the original whole-map scan and compare; differences are logged. |
| `Civ6Perf_SyncFix.dll` (Global plugin, loaded at game start): `Enable` | 1 | Sync table fix: registering or unregistering a modifier made the game compare along a chain tens of thousands long. Now a side index finds the entry directly; the table's content and order are the same as in vanilla. Save loading, turn processing and quitting to the main menu get faster. |
| same: `Verify` / `Audit` | 0 / 1 | `Verify=N`: the first N operations are checked the vanilla way; `Audit=1`: the whole table is compared at the start of every burst (milliseconds). A difference switches the fast path off for the session. |

The settings are in `Civ6Perf_GameCore.ini` and `Civ6Perf_SyncFix.ini` under `Binaries\Win64\Plugins\` in the mod folder; each
feature can be switched off on its own. Logs: `Logs\Civ6Perf_GameCore.log` (one counter line per turn),
`Logs\Civ6Perf_SyncFix.log`, `Civ6DllLoader_Loader.log`; the automatic install is logged in `Logs\Civ6DllLoader_Shell.log`.

#### Relation to Civ6DllMods

**Skipping the human great-work search was done before**: Civ6BasePlugin_GameCore (GreatWorkOptimizer module) of
[Civ6DllMods](https://github.com/sociometry/Civ6DllMods) already skips it for human players. `SkipHumanGreatWorks` does **the same
thing** at the same address (`AI::CultureAi_GreatWorks::Execute`) and repeats it for players who don't run Civ6DllMods.
Civ6DllLoader allows one plugin hook per address: if that plugin holds it first, this feature yields and logs it, and the rest
of this item works as usual. New in this item are the other two parts (city scan fix, sync table fix); new in item 1 are the
loading indexes, the Load/Save screens and the Harmony in Diversity Lua fix. **Players who already run Civ6DllMods still gain a lot**:
with great works already skipped, the city scan and sync table fixes cut the late turn by another 42% (57.8 -> 33.5 s), with the Lua
fix an estimated 40%+ in all; save loading is halved (143 -> 72 s), all from this project (combination not measured, see [REPORT.md](REPORT.md)).

#### Measured (the author's PC)

Same conditions as above (full Harmony in Diversity, the author's late-game save around turn 80; 2026-12-13 and 2026-12-14).

| GameCore time of one late-game turn (turn 81) | s |
|---|---|
| without (and without Civ6DllMods) | 218.0 |
| skip of the human great-work search (done before by Civ6DllMods) and the Lua fix of item 1 (new), both on; never measured apart | 57.8 |
| + FastPlotChangedRequirement and the sync table fix (new) | **33.5** |

Direct measurements of the two parts of the middle step (no run had only one of them on):

| Part | Direct measurement | Condition |
|---|---|---|
| Skip of the human great-work search (done before by Civ6DllMods) | one search for the human: 93.9 s | turn 80, the run with both off; in another test the same wait was 132.0 s (turn 80) and 160.2 s (turn 81), inferred to be mostly this search |
| Lua fix of item 1 (new) | Lua at the human turn start 15.1 -> 5.7 s (turn 80), 4.8 -> 1.8 s (turn 81) | PlayerTurnStarted |

The two do not add up to the 160.2 s of the middle step: the great-work search costs a different amount each turn, and the
remainder is not assigned to either. Details: [REPORT.md](REPORT.md).

| Save load (start of loading to loaded) | s |
|---|---|
| without this item (item 1 installed) | 143 |
| sync table fix (UNSERIALIZE phase 69.3 s -> 13.2 s) | **79** |

Numbers are from one PC and one save; with fewer mods or a smaller map the gain is much smaller.

#### How the results were checked

- Verify modes: `VerifyPlotChanged` compared 500,000 fast checks and the sync table fix's `Verify` about 74,000
  register/unregister operations, **0 mismatches**; `Audit` passed on every burst.
- Turns 79–82 of the test save: the player statistics (`Player_Stats.csv`) of the same turn and player were identical across
  the test runs (different plugin sets); the control run without plugins covers turns 79–80.
- Offline: both plugins have offline tests (`plugins/test.ps1`), and the address-check scripts compare the game files byte by
  byte (`plugins/*/tools/`).
- This is what the author checked, not a guarantee. If something looks wrong, switch the feature off and report it.

#### Install

1. **Steam Workshop**: subscribe and enable it in Additional Content. **Zip**: download `Civ6PerformancePlugins-0.1.1.zip`
   from [Releases](https://github.com/bingyang1132/civ6-performance/releases), extract the `Civ6PerformancePlugins` folder into
   `Documents\My Games\Sid Meier's Civilization VI\Mods\` and enable it.
2. Start a game. If the loader is not installed yet, it installs itself and asks for a restart; restart once (if the
   automatic install does not work, follow the checklist at the start of this section).
3. Loader already installed: **quit the game completely and start it again** (the Global plugin is loaded at game start).

#### Compatibility, multiplayer, uninstall

- **Current game build only** (Steam 1.0.12.74, Gathering Storm rules). Before hooking, the plugins check the bytes at every
  address they use; on a mismatch they refuse to activate and the log says why.
- **Multiplayer is untested**: every player must run the same plugins with the same settings.
- **Cannot be used together with DLL mods that replace the GameCore**: c6se mods and similar change the `GameCores` table so that the game loads their own whole GameCore. Once the loader is installed and any GameCore plugin is enabled, the original GameCore is loaded when a game starts, so those mods are not loaded (`Civ6DllLoader_Loader.log`: `LoadDLL: N GameCore plugin candidate(s), taking over`).
- **Exception**: c6se-based DLL mods such as [Workable 4th Ring](https://steamcommunity.com/sharedfiles/filedetails/?id=3220078106) can be used in the same game with the [c6se Plugin Bridge](https://steamcommunity.com/sharedfiles/filedetails/?id=3858593430) ([GitHub](https://github.com/bingyang1132/civ6-c6se-plugin-bridge)).
- **Compatible with other Civ6DllLoader plugins**: DLL mods that replace the GameCore each load their own whole GameCore and cannot be used together; Civ6DllLoader loads the original GameCore and installs all plugins into it, which solves this. If two plugins hook the same address only one takes effect, and this plugin says so in its log. For four rings or the policy-card expiry fix, use the compatible versions for the Civ6DllLoader framework, [Expanded City Range (Compatible)](https://steamcommunity.com/sharedfiles/filedetails/?id=3857527441) (source: <https://github.com/bingyang1132/civ6-expanded-city-range>) and [Policy Card Expiry Fix (Compatible)](https://steamcommunity.com/sharedfiles/filedetails/?id=3857527645) (source: <https://github.com/bingyang1132/civ6-policy-expiry-fix>); they can be enabled together with this item.
- `AffectsSavedGames=0`: saves do not depend on this mod. Disable or delete it at any time, then restart the game.
- Source, build and offline tests: [plugins/README.md](plugins/README.md).

### Repository layout

| Path | Contents |
|---|---|
| `Civ6Performance/` | the mod folder of item 1 (same as on the Workshop and in the zip) |
| `plugins/` | item 2: the mod folder `Civ6PerformancePlugins/`, source of both plugins, offline tests, address-check scripts |
| `devtools/` | measuring and verification tools (not for normal play), see [devtools/README.md](devtools/README.md) |
| `REPORT.md` | measurement report: all numbers with conditions and baselines; which fixes were done before and which are new |
| `CHANGELOG.md` | changelog of both items |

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

Thanks to 利牙菠萝 for sponsoring this work. Made with the help of Claude. Skipping the human great-work
search was first done by the GreatWorkOptimizer of [Civ6DllMods](https://github.com/sociometry/Civ6DllMods); thanks to its author.
Thanks to the author of [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) for allowing item 2 to include the loader.

### License

MIT, see [LICENSE](LICENSE). `Civ6Performance/UI/FrontEnd/LoadSaveMenu_Shared.lua` is a modified copy of a game file (the original is
copyright Firaxis Games) and is meant for use as a Civilization VI mod only. `GameCore_XP2_Shell_FinalRelease.dll` and
`Civ6DllLoader.runtime.dll` in `plugins/Civ6PerformancePlugins/Binaries/Win64/` are the original Civ6DllLoader 1.5.5 files, included
with their author's permission and not covered by the MIT license (see `plugins/Civ6PerformancePlugins/THIRD_PARTY_Civ6DllLoader.txt`).
Changelog: [CHANGELOG.md](CHANGELOG.md).
