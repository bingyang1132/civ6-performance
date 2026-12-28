# 实测报告 / Measurement report：文明6性能优化（兼容版） 0.5.0 + 文明6性能优化（完整版） 0.5.0

[中文](#中文) | [English](#english)

> 除第 5 节“打开读档页和存档页”（2026-12-21，Civ6Perf_SaveList）、“主菜单和模组页”（2026-12-22，Civ6Perf_ModQuery）、“换政策卡和切换政体”（2026-12-26，Civ6Perf_Yields 和政策卡界面脚本）及其后三段，以及第 4 节的“再测一次”（2026-12-27）外，这些数字是 0.1.x（本项目自己的两个插件）的实测。
> 完整版 0.5.0 随附的这两个插件和 0.1.1 逐字节相同，不带 Civ6DllMods 基础插件，见 [README.md](README.md)。
> Except for "Opening the Load and Save pages" (2026-12-21, Civ6Perf_SaveList), "Main menu and Mods page" (2026-12-22,
> Civ6Perf_ModQuery), "Changing policy cards and switching government" (2026-12-26, Civ6Perf_Yields and the policy card scripts) and the three parts after it in section 5,
> and "Measured again" in section 4 (2026-12-27), these numbers were measured with
> 0.1.x (this project's own two plugins). The full edition 0.5.0 ships these two byte-identical to 0.1.1 and does not bundle the Civ6DllMods base plugin, see [README.md](README.md).

## 中文

在作者的一局和而不同 + 百余个工坊模组的后期存档上：一个后期回合的游戏核心时间 **218.0 s → 33.5 s**，读档 **143 s → 72 s**，
按下“结束回合”到真正轮到你 **202 s → 56 s**（0.5.0 再测，第 81、82 回合 43–49 s）；各轮测试中同一回合、同一玩家的统计数据逐项相同。下面每个数字都写了条件和基线。
仓库说明见 [README.md](README.md)。

**共同条件**：作者的电脑，Windows 11，Steam 版《文明6》1.0.12.74，风云变幻规则，和而不同全套 + 百余个工坊模组。后期存档：
106×66（6,996 格）的地图，第 79–82 回合，人类 21 座城，存档缺 10 个模组但能玩。每个数字是 1 次或几次测量，没有误差范围。
“开新局”和“读档页”两项是另一组测试（小地图新局，2026-12-12）。

### 1. 三个结果

| 指标 | 修复前 | 修复后 | 条件 |
|---|---|---|---|
| 一个后期回合的游戏核心时间（第 81 回合） | 218.0 s | **33.5 s**（约 −84.6%） | 游戏自带剖析表 GameCoreProfile 的 Time，含人类回合开始的处理。基线：两个条目都没装，也没有 Civ6DllMods |
| 读档（开始读档到 PostLoad 结束） | 143 s | **72 s** | 各自是本次启动的第一次读档。基线：第 79 回合档，已装第一个条目、没有插件；修复后：第 80 回合档，两个发布版 |
| 按下“结束回合”到真正轮到你 | 202 s | **56 s** | 第 80 回合结束到第 81 回合激活（PlayerTurnActivated），日志时间戳，精度 1 秒，各 1 次。基线：什么都不装；修复后：两个发布版 |

### 2. 后期一回合：218.0 → 57.8 → 33.5 s

第 81 回合的 GameCoreProfile Time，每行来自一次测试。

| 测试 | 开了什么 | 合计 | 人类玩家 | AI 和城邦 |
|---|---|---|---|---|
| 第二次测试 | 什么都不装 | 218.0 s | 196.8 s | 21.2 s |
| 第三次测试 B 组 | + 跳过人类巨作搜索（**Civ6DllMods 已做过**）+ 和而不同 Lua 修复（**新**），两项同开 | 57.8 s（−160.2 s） | 30.2 s | 27.6 s |
| 第四次测试第二轮 | + 城市扫图修复（**新**）+ 同步表修复（**新**） | **33.5 s**（−24.3 s） | 19.5 s | 14.0 s |

AI 和城邦部分第二步是 21.2 → 27.6 s：这一步没有改 AI，差别来自两次测试之间，原因没有查明。

#### 第一步是两件事，没有分开测过

没有只开其中一项的测试，所以 −160.2 s 不能按测试拆开。两项各自的直接测量：

| 项 | 直接测量 | 条件 |
|---|---|---|
| 第一步合计 | 218.0 → 57.8 s，−160.2 s | 第 81 回合，第二次测试 → 第三次测试 B 组，两项同开 |
| 跳过人类巨作搜索（Civ6DllMods 已做过） | 替人类跑一次搜索 **93.9 s** | `CultureAi_GreatWorks::Execute`（人类，1 次），第 80 回合，第三次测试 A 组（都没开），是人类回合开始时最长的那次等待 |
| 同上，另一组测量 | 同一段等待 132.0 s（第 80 回合）、160.2 s（第 81 回合） | 第二次测试的 WaitForJobs，推断大部分是这项搜索（第三次测试 A 组里同一段等待就是这项搜索） |
| 和而不同 Lua 修复（新） | 人类回合开始的 Lua：第 81 回合 4.8 → **1.8 s**（−3.0 s）；第 80 回合 15.1 → **5.7 s**（−9.4 s） | PlayerTurnStarted；第 81 回合是第二次测试 → 第三次测试 B 组，第 80 回合修复前是第三次测试 A 组 |
| 同上 | 回合结束的 Lua（OnGameTurnEnded）2.9 → 1.3 s；第 80 回合地块属性写入 2,197 → 490 次 | 第三次测试 |
| 未拆分的差额 | 约 63 s（160.2 − 93.9 − 3.0，只是算术差） | 两个测量来自不同回合，不分给任何一项 |

两项直接测量加起来不到 160.2 s：巨作搜索每回合耗时不同（直接测到 93.9 s，另一次测试里同一段等待 132–160 s），
所以差额不分给任何一项。

#### 已装 Civ6DllMods 的玩家（没有实测）

Civ6DllMods 已经对人类跳过巨作搜索，所以起点本来就没有这段时间。从那里起，本项目还能带来的是：和而不同 Lua 修复、
城市扫图修复、同步表修复，以及开局、读档页的修复。

估算（这种组合没有实测）：城市扫图和同步表两项在巨作已跳过的 57.8 s 上又省了 24.3 s（**−42%**），这两项与巨作无关，
装了 Civ6DllMods 也应同样生效；再加上 Lua 修复（第 80 回合人类回合开始 −9.4 s），后期每回合的计算时间可以再少 **40% 以上**。
读档 143 → 72 s（**减半**）全部来自本项目，与巨作无关。Civ6DllMods 对 AI 巨作也有缓存，具体数字会有出入。

### 3. 哪些是前人做过的，哪些是新的

| 修复 | 所在条目 | 来源 | 代表数字（条件见上下文） |
|---|---|---|---|
| 跳过人类巨作搜索（SkipHumanGreatWorks） | 文明6性能优化（完整版） | **前人做过**：[Civ6DllMods](https://github.com/sociometry/Civ6DllMods) 的 GreatWorkOptimizer 早已对人类玩家跳过这项搜索。本插件做同一件事、挂钩同一个地址，为没装 Civ6DllMods 的玩家重复它；两者都装时本项自动让出 | 替人类跑一次搜索 93.9 s（第 80 回合） |
| 和而不同 BinaryCompress 的 Lua 修复 | 文明6性能优化（兼容版） | **新**（据作者所知以前没有人做过） | 人类回合开始的 Lua 15.1 → 5.7 s（第 80 回合） |
| 开局时的临时数据库索引 | 文明6性能优化（兼容版） | **新** | 开新局的模组组件应用 25.2 → 10.9 s |
| 读档/存档页（含“加载”按钮没反应的修复） | 文明6性能优化（兼容版） | **新** | 点选一个存档 1.3–1.5 s → 0.12–0.39 s |
| 城市扫图修复（FastPlotChangedRequirement） | 文明6性能优化（完整版） | **新** | 与同步表修复一起：第 81 回合 57.8 → 33.5 s |
| 同步表修复 | 文明6性能优化（完整版） | **新** | 读档的 UNSERIALIZE 阶段 69.3 → 12.0 s |
| 存档列表成块读取（Civ6Perf_SaveList，0.3.0） | 文明6性能优化（完整版） | **新**（据作者所知以前没有人做过） | 打开读档页的卡顿约 1.85 s → 0.04–0.12 s（35–37 个存档） |
| 模组数据库查询和工坊条目查找（Civ6Perf_ModQuery，0.3.0） | 文明6性能优化（完整版） | **新**（据作者所知以前没有人做过） | 打开模组页约 1.8 s → 0.24 s（220 多个模组） |
| 换政策卡只提交有变化的槽，城市横幅只刷新一次（0.4.0） | 两个条目都有（文明6性能优化（兼容版） 从 0.4.0 起） | **新** | 刷新城市横幅 1.5–1.7 s → 约 0.05 s（21 座城） |
| 产出计算（Civ6Perf_Yields，0.4.0） | 文明6性能优化（完整版） | **新** | 与上一项一起：切换政体约 41 s → 约 3.6 s |
| 地图钉模组 Detailed Map Tacks 的加成先筛选再计算（0.5.0） | 两个条目都有 | **新**，计算用的仍是该模组自己的代码 | 读档后和每次轮到玩家时约 10 s → 0.12–0.19 s |
| 按改良资源种类的产出、娱乐宜居度（Civ6Perf_Yields 0.2.0，0.5.0） | 文明6性能优化（完整版） | **新** | 游戏外单线程跑同一回合约 31.6 s → 19.4 s |
| 生成地形前的地块扫描（Civ6Perf_Terrain，0.5.0） | 文明6性能优化（完整版） | **新** | 每次读档或开局 1.8–2.3 s → 约 1.5 ms |

这些插件都需要 [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) 1.5.5；第一个条目不需要加载器。

### 4. 按下“结束回合”到真正轮到你

第 80 回合结束 → 第 81 回合激活（PlayerTurnActivated），日志时间戳，精度 1 秒，每行 1 次。

| 开了什么 | 秒 | 测试 |
|---|---|---|
| 什么都不装 | 202 s | 第二次测试 |
| 全部修复（开发版） | 66 s | 第四次测试 |
| 全部修复（发布版） | **56 s** | 第五次测试 |

这比游戏核心时间长，因为还包括画面、界面和自动存档；切的回合也不同（第 80 回合的 AI 加上第 81 回合人类的开始）。

**再测一次（0.5.0，2026-12-27）**：DX12，同一局，完整版 0.4.0 加上 0.5.0 新增的部分（地形一项当时只比较，不加速），录像软件开着，每个回合 1 次。
回合和条件都与上表不同，只作参考：

| 回合 | 结束回合到真正轮到你 | 其中人类回合开始的处理 |
|---|---|---|
| 第 81 回合结束 | 42.9 s | 7.0 s |
| 第 82 回合结束（战略视图） | 49.3 s | 7.6 s |
| 以前的第 80 回合结束（0.4.0 之前的版本，4 次） | 58.9–61.8 s | 16.4–18.4 s |

人类回合开始少掉的约 10 s，和第 5 节“地图钉”量到的时间相当。

三种计时各说明什么：

- **游戏核心时间（GameCoreProfile 的 Time）**：一回合里规则计算、AI 和玩法 Lua 的总耗时，包括人类回合开始的处理，不包括画面和自动存档。
- **结束回合 → 轮到你（PlayerTurnActivated）**：最接近玩家的感受。
- **界面“回合开始”（LocalPlayerTurnBegin）**：在这个存档上它出现在巨作搜索之前，不代表真正轮到你。第五次测试里它到真正激活隔了 17 s，
  第二次测试里同一段是 164 s；按它算，第五次测试是 39 s（开发版 47 s），偏短。

### 5. 开局、读档、读档页

| 指标 | 修复前 | 修复后 | 条件 |
|---|---|---|---|
| 开新局：点“开始游戏”到出现“开始”按钮 | 67 s | 51 s | 小地图新局，只需第一个条目；同一次启动里先不装、再装各开一局 |
| 开新局：模组组件应用（1,199 个组件） | 25.2 s | 10.9 s | 同上 |
| 开新局：CONFIGURE_CONTENT 阶段 | 31.3 s | 17.2 s | 同上 |
| 开新局：最慢的文件 `DL_Requirements.sql` | 8.79 s | 0.15 s | 同上 |
| 读档：开始到 PostLoad | 143 s | 79 s（开发版）/ **72 s**（发布版） | 基线已装第一个条目；第 79 / 80 回合档；本次启动第一次读档 |
| 读档：其中 UNSERIALIZE | 69.3 s | 13.2 s（开发版）/ **12.0 s**（发布版） | 同上；同步表修复 |
| 读档时的模组组件应用 | 28.1 s | 10.7 s、11.6 s | 第一个条目；基线是另一次启动，同一套模组 |
| 读档页点选一个存档 | 1.3–1.5 s | 0.12–0.39 s，多数低于 0.1 s | 存档里约 160 个模组；主菜单和游戏内都生效 |
| 游戏内打开“保存游戏”页 | 1.26 s | 0.20 s | 打开页面的那一帧 |

**打开读档页和存档页（完整版 0.3.0 起，插件 Civ6Perf_SaveList，2026-12-21）**：DX12，列表里 35–37 个存档，每次打开时引擎读存档列表的那一段
（Profile.csv 的 `SerialEvent::QuerySaveGames`，这段时间画面停住）：

| | 没有插件 | 有插件 |
|---|---|---|
| 打开一次（含“自动存档”列表） | 约 1.85 s，一次启动里头一次 2.8–3.1 s | **0.04–0.12 s**（主菜单 7 次、游戏内 4 次） |
| 其中读存档头部 | 每个存档约 43 ms（离线单独测） | 每个存档 0.5–1.4 ms |
| 主菜单“继续游戏”找最近的存档 | 60–80 ms | 9–18 ms |

原因：引擎的文件流没有缓冲，存档头部的每个 2 或 4 字节字段都是一次 `ReadFile`，一个存档 7,700 多次，全在主线程上。插件改成一次读 64 KB。
兼容版不带插件，这一段不变。

**主菜单和模组页（完整版 0.3.0 起，插件 Civ6Perf_ModQuery，2026-12-22）**：DX12，220 多个模组，和而不同的模组页（基于 Enhanced Mod Manager）。
数字是主线程处理这次点击或这次界面更新的时间，这段时间画面停住；有插件一列来自代码相同、另带采样记录的测试版。各项只测了一两次到几次：

| | 没有插件 | 有插件 |
|---|---|---|
| 打开模组页（点击 + 首次显示） | 1.20 + 0.62 s | **0.16 + 0.08 s** |
| 同一次启动里再次打开模组页（点击） | 没有测 | **0.10 s** |
| 启用或停用一个模组 | 0.45–0.5 s | **0.09–0.10 s** |
| 主菜单里打开下一级菜单 | 约 0.12 s | **多数约 0.01 s**，最慢 0.04 s |
| 读档页首次显示（存档列表以外的部分） | 0.24–0.46 s | 低于 0.02 s（不到日志的记录线） |
| 改过模组后离开模组页 | 2.8–4.6 s | 2.5–2.6 s |

首次显示的时间每次启动差别较大（没有插件时 0.36–1.2 s）。原因有两个：界面每次只查一个值，每次查询都单独给 Mods.sqlite 加锁、解锁
（离线：1,340 次查询 68–113 ms，插件 0.8–2.4 ms）；为每个模组找工坊条目时逐字符比较路径，每次点击约 80 ms（离线：210 个模组 138–295 ms，
插件 0.9–3.4 ms）。最后一行是游戏在重新载入所有模组的配置，插件没有改这一步。兼容版不带插件，这些都不变。

**换政策卡和切换政体（完整版 0.4.0 起，2026-12-26）**：DX12，第 81 回合、21 座城的和而不同存档，插件 Civ6Perf_Yields 和两个政策卡界面脚本一起开。
“原来”和“现在”是两次启动，同一个存档、同样的三步操作，“原来”是停用本模组；每边一次。时间从录像上量：点确认后界面关闭，到顶栏的产出更新：

| | 原来 | 现在 |
|---|---|---|
| 换 1 张政策卡 | 47.4 s | **0.3 s** |
| 切换政体 | 41 s | **3.6 s** |
| 切换政体后插满空槽 | 16.5 s | **1.4 s** |
| 三步里主线程等待引擎的总时间（Profile.csv） | 80 s | **0.7 s** |

三步之后顶栏的科技、文化、信仰、金币、食物、生产力，两边逐项相同。“现在”的录像里没有超过 0.7 s 的画面静止，“原来”最长一次 13 s。

原因：换一张卡，界面也让引擎拆下、放回所有的卡；引擎每动一张卡，界面就把所有城市横幅重画一遍；卡上的每个加成作用到一座城，引擎都把这座城和
玩家的界面数据整份重算一遍，一次切换政体约 1,516 遍，占 97% 的时间。前两个由界面脚本解决，两个版本都有；第三个由插件解决（合并成约 67 遍），
只有完整版有。刷新城市横幅单独测过（2026-12-25，第 80 回合）：1.5–1.7 s（29–31 遍）→ 0.052–0.055 s（1 遍）；只装兼容版时只单独测过这一项。

**地图钉（两个版本 0.5.0 起，2026-12-27）**：装有 [Detailed Map Tacks](https://steamcommunity.com/sharedfiles/filedetails/?id=2428969051) 时，它在读档后和每次轮到玩家时
重新计算图钉的产出，这段时间画面停住。同一局和而不同存档，第 81、82 回合，DX12（Profile.csv 里 `dmt_yieldcalculator` 一项）：

| | 原来 | 现在 |
|---|---|---|
| 每次轮到玩家时 | 9.8–10.5 s | **0.12 s、0.17 s** |
| 读档后 | 9.9 s | **0.15–0.19 s**（3 次） |

原因：它把全部 57,634–59,002 条加成逐条交给引擎判断条件，而和图钉产出有关的只有 47 条。判断条件的那个引擎接口一次要 0.4–0.7 ms；
现在先用另外几个不到 2 µs 的查询把 47 条挑出来，再由它自己的代码计算。加成少的早期存档差别不大（离线，第 38 回合：0.64 s → 0.40 s）。

**生成地形前的扫描（完整版 0.5.0 起，插件 Civ6Perf_Terrain，2026-12-27）**：读档和开局时，引擎为每一小块地形列出附近的地块，
每一小块都扫描整张地图。106×66 的地图，DX12，三次读档：

| | 原来 | 现在 |
|---|---|---|
| 列出附近地块 | 1.8–2.3 s | **约 1.5 ms** |

三次都由测试版和原版的结果逐项比较，完全相同。这只是读档的一小步，生成地形的其他步骤没有变；地图小时省得少。

**按改良资源种类的产出、娱乐宜居度（完整版 0.5.0 起，Civ6Perf_Yields 0.2.0）**：在游戏外用游戏自己的 GameCore，单线程跑同一个第 80 回合，
约 31.6 s → 19.4 s。游戏里这些计算大多并行，省得少一些，没有单独测过。第一项只在有“按改良资源种类给产出”的加成时才有用。

**退出到主菜单**：修复前整段退出（Profile.csv 的 HandleGameStateSwap）第一次 44.5 s，同一次启动里后几次 26.3–29.5 s。
修复后，退出时同步表整表注销 66,898 次只用 1.0 s（第五次测试插件日志；第四次测试 1.2–1.4 s）。插件按每步耗时估算原版这一步要
30–69 s，但这比原版实测的整段退出最短 26.3 s 还长，估算偏高，这里不用。修复后的整段退出时间没有写进测量报告，这里不列。

### 6. 为什么这么慢

1. **算了 94 秒，答案被扔掉（Civ6DllMods 已做过）**。游戏每回合也替人类玩家跑一遍“巨作收藏分析”，这是 AI 决定巨作摆在哪的搜索。
   在这个存档上单次 93.9 s（第三次测试直接测到；第二次测试里同一段等待 132–160 s，推断大部分是它），算出的方案对人类从不执行。
   AI 玩家的同一项分析每回合 36 次，合计只有 7.5–10 ms。插件对人类只算巨作价值（原版在这项分析结尾做的同一步），跳过搜索；
   AI 不受影响。这一项是 Civ6DllMods 的 GreatWorkOptimizer 先做的，本插件为没装 Civ6DllMods 的玩家重复它。
2. **改一格，扫全图（新）**。任何一格的归属或改良变化时，每个“城市拥有已改良的某资源”条件都把全图 6,996 格扫一遍，只为判断
   变化的那一格是不是自己城市的。和而不同有大量这类条件（每个对象合计 929 个），实测每次地块事件约 0.5 s。现在只对那一格做游戏自己的
   同一个判断，条件更新的次数、顺序和参数与原版相同。修复后每回合 19.5 万–43.5 万次这类处理，合计 40–100 ms。
3. **几万个加成挤在一个哈希桶（新）**。游戏用一张哈希表登记要联机同步的对象，选桶只看 id 的低 32 位，而所有加成（modifier）的 id
   低 32 位都一样，于是全落进同一个桶。登记一个新加成要沿链比较 3 遍，注销 2 遍，合起来是 O(N²)。插件另建索引直接找到位置，
   表本身的内容和顺序与原版相同。读档的 UNSERIALIZE 69.3 → 12.0 s；离线基准 15 万个同桶加成，原版模型登记 275 s + 注销 122 s，
   插件 0.21 s + 0.20 s。
4. **和而不同的 BinaryCompress（新，不需要加载器）**。每次都把 15 个地块属性位全部写成 0 再写回，前后都是 1 的位也会撤掉再施加
   对应修正。现在只写变化的位。第 80 回合地块属性写入 2,197 → 490 次，位翻转 732 → 288 次。

### 7. 怎么确认结果没变

这些是作者做过的验证，不是保证。

| 范围 | 做了什么 | 结果 |
|---|---|---|
| 500,000 次 | 城市扫图修复：快速判断与原版全图扫描逐次比较（校验模式），没有一次退回原版 | 0 不一致 |
| 约 74,000 次 | 同步表修复：登记、注销与原版遍历逐次比较；每批开始整表核对一次 | 0 不一致，全部通过 |
| 第 79–82 回合 | 各轮测试（不同插件组合）中同一回合、同一玩家的统计数据（Player_Stats.csv）。不开插件的对照组覆盖第 79–80 回合，之后是插件组之间互相比较；从 80 回合档读档继续，和从 79 回合档一路玩下来也相同 | 逐项相同 |
| 579 张表、192,297 行 | 第一个条目的数据库索引：两局导出的玩法数据库逐表逐行比较（和而不同全套） | 0 差异 |
| 每次加载 | Lua 修复先在假地块上和原函数对比，结果不同（例如和而不同改了这个函数）就不替换 | 自检通过 |
| 约 3,900 万次查找、46 万次插入 | 产出计算（Civ6Perf_Yields）：在游戏外用游戏自己的 GameCore 运行一个 104 座城的存档（清空政策、切换政体两次、一整个 AI 回合），逐次和原版比较；另有 25 项离线测试 | 0 不一致，全部通过 |
| 15,000 + 41,518 次 | Civ6Perf_Yields 0.2.0 新增的两项：实机抽查，和原版逐次比较（2026-12-27）；离线另把两个存档的全部调用比较了一遍，后期存档过一回合后的完整状态与原版逐字节相同 | 0 不一致 |
| 1,000 张随机地图、3,000 次 × DX11、DX12 | Civ6Perf_Terrain：离线由游戏自己的代码创建、读取和释放列表，和原版逐字节比较；另在实机的 3 次读档中用测试版和原版比较（DX12，2026-12-27） | 相同 |
| 60 个图钉、全部区域类型 | 地图钉：在游戏外用游戏自己的 GameCore 原样运行 Detailed Map Tacks，有无本脚本各一遍，比较缓存表、图钉文字和抽样地块的产出、能否放置（读档后、过一回合后、换卡后） | 相同 |
| 约 5.8 万条加成、每座城六项产出 | 换政策卡和切换政体：在游戏外用游戏自己的 GameCore 把同样的操作（确认、换卡、切换政体、随机更换、换卡后再过一回合）用原版和本模组各执行一遍，每步之后比较 | 相同 |
| 2,000 组随机更换 | 换政策卡：在游戏自己的 Lua 虚拟机里离线执行原版的完整清单和缩短后的清单，比较最后插着的卡 | 相同 |

### 8. 限制

- **一台电脑、一个存档。**每个数字 1 次或几次测量，没有误差范围；不同测试之间有波动（例如原版第 80 回合两次分别是 190.4 s 和 202.0 s）。
- **多人游戏没有测试过。**所有玩家必须用同样的插件和设置。
- **模组少、地图小，提速会小得多。**早期存档（第 54 回合）读档的 UNSERIALIZE 只有 8–12 s；后期回合的大头要靠和而不同这类大模组才会出现。
- **只支持当前游戏版本**（Steam 1.0.12.74，风云变幻规则）。插件挂钩前逐字节核对每个地址，版本不符就不生效。
- **与 Civ6DllMods 重叠。**跳过人类巨作搜索是 Civ6DllMods 先做的；已经在用它的玩家早已没有这段时间（见第 2 节，没有实测）。

### 9. 做视频的建议

- **分屏 + 对齐日志的秒表**：左原版、右修复版，同一存档同一回合按下结束回合；计时器按 Lua.log 的时间戳对齐，原版 202 秒、修复版 56 秒。
- **巨作和 Lua 分开讲**：跳过人类巨作搜索要注明“Civ6DllMods 的 GreatWorkOptimizer 先做的”，配它自己的数字（单次 93.9 s，另一次测试
  132–160 s）；和而不同 Lua 修复是新的，配它自己的数字（人类回合开始的 Lua 15.1 → 5.7 s）。不要把第一步的 160 s 说成任何一项单独省下的。
- **扫图光标**：让光标逐格扫过 6,996 格；修复版只闪一下变化的那一格。
- **柱子缩水**：218 → 57.8 → 33.5 依次变短，第一步标出两件事和各自的出处，第二步标“新”。

---

## English

On the author's late-game save with Harmony in Diversity plus about a hundred Workshop mods: GameCore time of one late-game turn
**218.0 s -> 33.5 s**, save load **143 s -> 72 s**, and from pressing End Turn to your turn really starting **202 s -> 56 s**
(0.5.0, measured again on turns 81 and 82: 43–49 s); the
player statistics of the same turn and player were identical across the test runs. Every number below states its condition and
baseline. Repository overview: [README.md](README.md).

**Common conditions**: the author's PC, Windows 11, Steam Civ VI 1.0.12.74, Gathering Storm rules, full Harmony in Diversity plus
about a hundred Workshop mods. Late-game save: a 106×66 map (6,996 plots), turns 79–82, the human has 21 cities, the save lacks 10
mods but plays. Each number is one or a few measurements, with no error bars. "New game" and "Load screen" come from another test
(a new game on a small map, 2026-12-12).

### 1. Three results

| Metric | Before | After | Condition |
|---|---|---|---|
| GameCore time of one late-game turn (turn 81) | 218.0 s | **33.5 s** (about −84.6%) | `Time` of the game's own GameCoreProfile table, including the human turn start. Baseline: neither item, no Civ6DllMods |
| Save load (start of loading to end of PostLoad) | 143 s | **72 s** | First load of each session. Baseline: turn-79 save, item 1 installed, no plugins; after: turn-80 save, both release builds |
| Pressing End Turn to your turn really starting | 202 s | **56 s** | End of turn 80 to activation of turn 81 (PlayerTurnActivated), log timestamps with 1 s resolution, one run each. Baseline: nothing installed; after: both release builds |

### 2. One late-game turn: 218.0 -> 57.8 -> 33.5 s

GameCoreProfile `Time` of turn 81; each row is one test run.

| Test | What was on | Total | Human player | AI and city-states |
|---|---|---|---|---|
| Test 2 | nothing | 218.0 s | 196.8 s | 21.2 s |
| Test 3, group B | + skip the human great-work search (**done before by Civ6DllMods**) + Harmony in Diversity Lua fix (**new**), both on together | 57.8 s (−160.2 s) | 30.2 s | 27.6 s |
| Test 4, second run | + city scan fix (**new**) + sync table fix (**new**) | **33.5 s** (−24.3 s) | 19.5 s | 14.0 s |

The AI and city-state part went 21.2 -> 27.6 s in the second row: nothing about the AI was changed in that step; the difference
comes from between the two test runs and its cause was not found.

#### The first step is two fixes, never measured apart

No run had only one of the two on, so the −160.2 s cannot be split by test. The direct measurement of each:

| Item | Direct measurement | Condition |
|---|---|---|
| First step, combined | 218.0 -> 57.8 s, −160.2 s | turn 81, test 2 -> test 3 group B, both on |
| Skip the human great-work search (done before by Civ6DllMods) | one search for the human: **93.9 s** | `CultureAi_GreatWorks::Execute` (human, 1 call), turn 80, test 3 group A (both off); the longest wait at the human turn start |
| same, another measurement | the same wait: 132.0 s (turn 80), 160.2 s (turn 81) | WaitForJobs in test 2, inferred to be mostly this search (in test 3 group A the same wait was this job) |
| Harmony in Diversity Lua fix (new) | Lua at the human turn start: turn 81 4.8 -> **1.8 s** (−3.0 s); turn 80 15.1 -> **5.7 s** (−9.4 s) | PlayerTurnStarted; turn 81 is test 2 -> test 3 group B, turn 80 "before" is test 3 group A |
| same | Lua at turn end (OnGameTurnEnded) 2.9 -> 1.3 s; turn 80 plot-property writes 2,197 -> 490 | test 3 |
| Not attributed | about 63 s (160.2 − 93.9 − 3.0, arithmetic only) | the two measurements come from different turns; the remainder is not given to either fix |

The two direct measurements do not add up to 160.2 s: the great-work search costs a different amount each turn (93.9 s measured
directly; the same wait was 132–160 s in another test), so the remainder is not assigned to either fix.

#### Players who already run Civ6DllMods (not measured)

Civ6DllMods already skips the great-work search for humans, so their starting point never had that cost. From there this project
still adds the Harmony in Diversity Lua fix, the city scan fix, the sync table fix, and the loading and Load/Save screen fixes.

Estimate (that combination was not measured): with great works already skipped, the city scan and sync table fixes took 57.8 s
down by another 24.3 s (**-42%**). Neither touches great works, so they should work the same with Civ6DllMods; with the Lua fix
(-9.4 s at the turn-80 human turn start) on top, late-game turn processing drops by **over 40%**. Save loading 143 -> 72 s
(**halved**) is all this project's and unrelated to great works. Civ6DllMods also caches AI great-work results, so exact numbers will differ.

### 3. What was done before, and what is new

| Fix | Item | Origin | Headline number (conditions above) |
|---|---|---|---|
| Skip the human great-work search (SkipHumanGreatWorks) | Civ6 Performance (Full) | **Done before**: the GreatWorkOptimizer of [Civ6DllMods](https://github.com/sociometry/Civ6DllMods) already skips this search for human players. This plugin does the same thing at the same hook address and repeats it for players who don't run Civ6DllMods; with both installed it yields | one search for the human: 93.9 s (turn 80) |
| Harmony in Diversity BinaryCompress Lua fix | Civ6 Performance (Compatible) | **New** (to the author's knowledge nobody had done it) | Lua at the human turn start 15.1 -> 5.7 s (turn 80) |
| Temporary database indexes while loading | Civ6 Performance (Compatible) | **New** | applying mod components for a new game 25.2 -> 10.9 s |
| Load/Save screens (including the Load button fix) | Civ6 Performance (Compatible) | **New** | clicking a save 1.3–1.5 s -> 0.12–0.39 s |
| City scan fix (FastPlotChangedRequirement) | Civ6 Performance (Full) | **New** | together with the sync table fix: turn 81 57.8 -> 33.5 s |
| Sync table fix | Civ6 Performance (Full) | **New** | UNSERIALIZE phase of a save load 69.3 -> 12.0 s |
| Save list read in blocks (Civ6Perf_SaveList, 0.3.0) | Civ6 Performance (Full) | **New** (not done before as far as the author knows) | freeze when the Load page opens: about 1.85 s -> 0.04-0.12 s (35-37 saves) |
| Mod database queries and Workshop item lookup (Civ6Perf_ModQuery, 0.3.0) | Civ6 Performance (Full) | **New** (not done before as far as the author knows) | opening the Mods page: about 1.8 s -> 0.24 s (220+ mods) |
| Policy changes send only the slots that changed, city banners redrawn once (0.4.0) | both items (Civ6 Performance (Compatible) since 0.4.0) | **New** | city banner redraws 1.5-1.7 s -> about 0.05 s (21 cities) |
| Yield calculation (Civ6Perf_Yields, 0.4.0) | Civ6 Performance (Full) | **New** | together with the row above: switching government about 41 s -> about 3.6 s |
| Modifiers for the Detailed Map Tacks mod picked out before its calculation (0.5.0) | both items | **New**; the calculation is still that mod's own code | after loading and at each of your turns: about 10 s -> 0.12–0.19 s |
| Yields per improved resource type, amenities from entertainment (Civ6Perf_Yields 0.2.0, 0.5.0) | Civ6 Performance (Full) | **New** | the same turn outside the game on one thread: about 31.6 s -> 19.4 s |
| Plot scan before terrain generation (Civ6Perf_Terrain, 0.5.0) | Civ6 Performance (Full) | **New** | per load or new game: 1.8–2.3 s -> about 1.5 ms |

The plugins need [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) 1.5.5; item 1 needs no loader.

### 4. Pressing End Turn to your turn really starting

End of turn 80 -> activation of turn 81 (PlayerTurnActivated), log timestamps with 1 s resolution, one run per row.

| What was on | Seconds | Test |
|---|---|---|
| nothing | 202 s | test 2 |
| all fixes (development build) | 66 s | test 4 |
| all fixes (release build) | **56 s** | test 5 |

This is longer than the GameCore time because it also includes rendering, UI and the autosave, and it cuts the turns differently
(the AI of turn 80 plus the human start of turn 81).

**Measured again (0.5.0, 2026-12-27)**: DX12, the same game, full edition 0.4.0 plus the parts new in 0.5.0 (the terrain part
was only comparing at the time, with no speed-up), with a screen recorder running, once per turn. Turns and conditions differ from the
table above, so this is for reference only:

| Turn | End Turn until your turn really starts | of which the human turn start |
|---|---|---|
| end of turn 81 | 42.9 s | 7.0 s |
| end of turn 82 (strategic view) | 49.3 s | 7.6 s |
| earlier, end of turn 80 (versions before 0.4.0, 4 runs) | 58.9–61.8 s | 16.4–18.4 s |

The roughly 10 s gone from the human turn start match what "Map tacks" in section 5 measured.

What the three timings mean:

- **GameCore time (`Time` in GameCoreProfile)**: rules, AI and gameplay Lua of one turn, including the human turn start; no rendering, no autosave.
- **End Turn -> your turn (PlayerTurnActivated)**: closest to what the player feels.
- **UI "turn begins" (LocalPlayerTurnBegin)**: on this save it arrives before the great-work search, so it does not mean your turn has
  started. In test 5 it came 17 s before the real activation; in test 2 the same gap was 164 s. Timed by it, test 5 gives 39 s
  (development build 47 s), which is too short.

### 5. New game, save load, Load screen

| Metric | Before | After | Condition |
|---|---|---|---|
| New game: Start Game click to "Begin" button | 67 s | 51 s | new game on a small map, item 1 only; one game without and one with it in the same session |
| New game: applying mod components (1,199 components) | 25.2 s | 10.9 s | same |
| New game: CONFIGURE_CONTENT phase | 31.3 s | 17.2 s | same |
| New game: slowest file `DL_Requirements.sql` | 8.79 s | 0.15 s | same |
| Save load: start to PostLoad | 143 s | 79 s (development) / **72 s** (release) | baseline with item 1 installed; turn-79 / turn-80 save; first load of the session |
| Save load: UNSERIALIZE | 69.3 s | 13.2 s (development) / **12.0 s** (release) | same; sync table fix |
| Save load: applying mod components | 28.1 s | 10.7 s, 11.6 s | item 1; baseline from an earlier session with the same mod set |
| Clicking a save in the Load screen | 1.3–1.5 s | 0.12–0.39 s, mostly under 0.1 s | about 160 mods in the save; front end and in game |
| Opening the in-game Save screen | 1.26 s | 0.20 s | the frame that opens the screen |

**Opening the Load and Save pages (full edition since 0.3.0, plugin Civ6Perf_SaveList, 2026-12-21)**: DX12, 35-37 saves in the
list; the engine's read of the save list per opening (`SerialEvent::QuerySaveGames` in Profile.csv; the picture stands still
during it):

| | without the plugin | with the plugin |
|---|---|---|
| one opening (autosave list included) | about 1.85 s; 2.8-3.1 s for the first one of a session | **0.04-0.12 s** (7 in the main menu, 4 in game) |
| of which reading the save headers | about 43 ms per save (measured alone, offline) | 0.5-1.4 ms per save |
| main menu "Continue" looking up the latest save | 60-80 ms | 9-18 ms |

Cause: the engine's file stream has no buffer, so every 2- or 4-byte field of a save header is one `ReadFile`, more than 7,700
per save, all on the main thread. The plugin reads 64 KB at a time. The Compatible edition has no plugin and is unchanged here.

**Main menu and Mods page (full edition since 0.3.0, plugin Civ6Perf_ModQuery, 2026-12-22)**: DX12, 220+ mods, the Mods page of
Harmony in Diversity (based on Enhanced Mod Manager). The numbers are the time the main thread spends on the click or on the
interface update; the picture stands still during it. The "with" column comes from a test build with the same code plus a
sampler. Each item was measured only once to a few times:

| | without the plugin | with the plugin |
|---|---|---|
| opening the Mods page (click + first display) | 1.20 + 0.62 s | **0.16 + 0.08 s** |
| opening it again in the same session (click) | not measured | **0.10 s** |
| enabling or disabling a mod | 0.45-0.5 s | **0.09-0.10 s** |
| opening the next menu level in the main menu | about 0.12 s | **mostly about 0.01 s**, slowest 0.04 s |
| first display of the Load page (apart from the save list) | 0.24-0.46 s | under 0.02 s (below the log threshold) |
| leaving the Mods page after changing mods | 2.8-4.6 s | 2.5-2.6 s |

The first display varies a lot between sessions (0.36-1.2 s without the plugin). There are two causes: the interface asks for one
value at a time and every query locks and unlocks Mods.sqlite by itself (offline: 1,340 queries 68-113 ms, with the plugin
0.8-2.4 ms); and the Workshop item of every mod is found by comparing paths character by character, about 80 ms per click
(offline: 210 mods 138-295 ms, with the plugin 0.9-3.4 ms). The last row is the game reloading the configuration of all mods,
which the plugin does not change. The Compatible edition has no plugin and is unchanged here.

**Changing policy cards and switching government (full edition since 0.4.0, 2026-12-26)**: DX12, a turn-81 Harmony in Diversity save
with 21 cities, the plugin Civ6Perf_Yields and the two policy card scripts together. "Before" and "now" are two sessions with the
same save and the same three steps, "before" with this mod disabled; one run each. Times are read from the recordings, from the
moment the screen closes after confirming until the yields in the top bar are updated:

| | before | now |
|---|---|---|
| changing one policy card | 47.4 s | **0.3 s** |
| switching government | 41 s | **3.6 s** |
| filling the empty slots after that | 16.5 s | **1.4 s** |
| main thread waiting for the engine, all three steps (Profile.csv) | 80 s | **0.7 s** |

After each step science, culture, faith, gold, food and production in the top bar are the same in both sessions. The recording with the
mod has no still picture longer than 0.7 s; without it the longest is 13 s.

The causes: even for one card the interface makes the engine take out and put back all cards; for every card the engine touches, the
interface redraws all city banners; and for every bonus of a card applied to a city, the engine recomputes all interface data of that
city and of the player, about 1,516 times for one government change, 97% of its time. The interface scripts solve the first two (both
editions), the plugin the third (merged to about 67 times, full edition only). The banner redraw was measured by itself (2026-12-25, turn
80): 1.5-1.7 s (29-31 times) -> 0.052-0.055 s (once); it is the only number measured with the Compatible edition's part alone.

**Map tacks (both editions since 0.5.0, 2026-12-27)**: the [Detailed Map Tacks](https://steamcommunity.com/sharedfiles/filedetails/?id=2428969051) mod
computes the yields on the tacks again after loading and at the start of each of your turns; the picture stands still
during it. The same Harmony in Diversity game, turns 81 and 82, DX12 (`dmt_yieldcalculator` in Profile.csv):

| | before | now |
|---|---|---|
| each time your turn starts | 9.8–10.5 s | **0.12 s, 0.17 s** |
| after loading a save | 9.9 s | **0.15–0.19 s** (3 loads) |

Cause: the mod asks the engine to test the conditions of every one of the 57,634–59,002 modifiers, although only 47 matter for the
tacks. That engine call takes 0.4–0.7 ms; now a few other queries of under 2 µs each pick out the 47 first, and the mod's own
code does the calculation. In an early save with few modifiers the difference is small (offline, turn 38: 0.64 s -> 0.40 s).

**The scan before terrain generation (full edition since 0.5.0, plugin Civ6Perf_Terrain, 2026-12-27)**: when a save is
loaded or a game starts, the engine lists the plots near every small piece of terrain and scans the whole map for each piece.
A 106×66 map, DX12, three loads:

| | before | now |
|---|---|---|
| listing the plots nearby | 1.8–2.3 s | **about 1.5 ms** |

In all three a test build was compared with the original item by item: identical. This is one small step of a load; the other
steps of terrain generation are unchanged, and small maps gain less.

**Yields per improved resource type, amenities from entertainment (full edition since 0.5.0, Civ6Perf_Yields 0.2.0)**: the
same turn 80 run in the game's own GameCore outside the game on one thread: about 31.6 s -> 19.4 s. In the game most of this work
runs in parallel, so the gain is smaller; it was not measured separately. The first part only matters with a bonus that gives
yields per improved resource type.

**Quitting to the main menu**: before the fix the whole quit (HandleGameStateSwap in Profile.csv) took 44.5 s the first time and
26.3–29.5 s on later quits in the same session. After the fix, unregistering the whole sync table at quit (66,898 entries) took 1.0 s
(test 5 plugin log; 1.2–1.4 s in test 4). The plugin's per-step estimate for the vanilla version of that step is 30–69 s, but that is
longer than the shortest measured vanilla quit (26.3 s), so the estimate is too high and is not used here. The whole quit time after
the fix is not in the measurement reports and is not listed.

### 6. Why it was slow

1. **94 seconds of work, thrown away (done before by Civ6DllMods).** Every turn the game also runs the "great work collection
   analysis", the AI's search for where to put great works, for the human player. On this save one run took 93.9 s (measured
   directly in test 3; the same wait was 132–160 s in test 2, inferred to be mostly this job), and its result is never applied to
   humans. The same analysis for the AI players runs 36 times per turn and takes only 7.5–10 ms in total. The plugin computes only the
   great-work values for humans (the step vanilla does at the end of that job) and skips the search; AI players are unchanged. The
   GreatWorkOptimizer of Civ6DllMods did this first; this plugin repeats it for players who don't run Civ6DllMods.
2. **One plot changes, the whole map is scanned (new).** Whenever a plot changes owner or improvement, every "city has improved
   resource" requirement scans all 6,996 plots just to learn whether that one plot belongs to its city. Harmony in Diversity has many
   of these (929 instances per subject in total); one plot event took about 0.5 s. Now the game's own test is applied to that plot
   only; requirement updates happen with the same count, order and arguments as in vanilla. After the fix: 195,000–435,000 such events
   per turn, 40–100 ms in total.
3. **Tens of thousands of modifiers in one hash bucket (new).** The game registers objects to sync in a hash table that picks the
   bucket from the low 32 bits of the id, and every modifier id has the same low 32 bits, so all of them land in one bucket.
   Registering a new modifier walks that chain 3 times and unregistering 2 times: O(N²) in total. The plugin keeps a side index that
   finds the entry directly; the table's content and order are the same as in vanilla. Save-load UNSERIALIZE 69.3 -> 12.0 s; offline
   benchmark with 150,000 modifiers in one bucket: vanilla model 275 s register + 122 s unregister, plugin 0.21 s + 0.20 s.
4. **Harmony in Diversity's BinaryCompress (new, no loader needed).** It wrote all 15 plot-property bits to 0 and back every time,
   so bits that were 1 before and after still had their modifiers removed and re-applied. Now only the bits that change are written.
   Turn 80: plot-property writes 2,197 -> 490, bit flips 732 -> 288.

### 7. How the results were checked

This is what the author checked, not a guarantee.

| Scope | What was done | Result |
|---|---|---|
| 500,000 calls | city scan fix: fast test compared with the vanilla whole-map scan call by call (verify mode); never fell back to vanilla | 0 mismatches |
| about 74,000 operations | sync table fix: register/unregister compared with the vanilla walk one by one; whole table compared at the start of every burst | 0 mismatches, all audits passed |
| turns 79–82 | player statistics (Player_Stats.csv) of the same turn and player across the test runs (different plugin sets). The control run without plugins covers turns 79–80; later turns compare plugin runs with each other; continuing from the turn-80 save matched playing on from the turn-79 save | identical |
| 579 tables, 192,297 rows | item 1 database indexes: exported gameplay databases of two games compared table by table, row by row (full Harmony in Diversity) | 0 differences |
| every load | the Lua fix first runs the original and the replacement on a fake plot and does not replace anything if they differ (e.g. Harmony in Diversity changed the function) | self-test passed |
| about 39 million look-ups, 460,000 insertions | yield calculation (Civ6Perf_Yields): the game's own GameCore run outside the game on a save with 104 cities (all policies removed, two government changes, one whole AI turn), compared with the original call by call; plus 25 offline tests | 0 mismatches, all passed |
| 15,000 + 41,518 calls | the two parts new in Civ6Perf_Yields 0.2.0: spot check in game, compared with the original call by call (2026-12-27); offline every call on two saves was compared too, and the complete state of the late-game save after one more turn is byte-identical to the original | 0 mismatches |
| 1,000 random maps, 3,000 calls × DX11, DX12 | Civ6Perf_Terrain: offline, the game's own code created, read and freed the lists, compared with the original byte by byte; also a test build compared with the original during 3 save loads in game (DX12, 2026-12-27) | identical |
| 60 tacks, every district type | map tacks: the unchanged Detailed Map Tacks code run in the game's own GameCore outside the game with and without this script; cache tables, tack text, and yields and placement on sampled plots compared (after loading, after one more turn, after a card change) | the same |
| about 58,000 modifiers, six yields of every city | policy cards and government: the same actions (confirming, swapping, changing the government, random changes, one more turn after a change) run in the game's own GameCore outside the game with the original and with this mod, compared after every step | the same |
| 2,000 random changes | policy cards: the original full list and the shortened list executed offline in the game's own Lua VM, final cards compared | the same |

### 8. Limits

- **One PC, one save.** Each number is one or a few measurements, with no error bars; numbers vary between runs (e.g. vanilla turn 80
  was 190.4 s in one run and 202.0 s in another).
- **Multiplayer is untested.** Every player must use the same plugins and settings.
- **With fewer mods or a smaller map the gain is much smaller.** On an early save (turn 54) UNSERIALIZE took only 8–12 s; the big
  late-game costs appear with large mods such as Harmony in Diversity.
- **Current game build only** (Steam 1.0.12.74, Gathering Storm rules). The plugins check every address byte by byte before hooking
  and stay inactive on a mismatch.
- **Overlap with Civ6DllMods.** Skipping the human great-work search was done first by Civ6DllMods; players who already run it never
  had that cost (see section 2, not measured).

### 9. Notes for video makers

- **Split screen with a log-aligned stopwatch**: vanilla on the left, fixed on the right, same save and turn; align the timer to the
  Lua.log timestamps: 202 s for vanilla, 56 s for the fixed game.
- **Present great works and the Lua fix separately**: credit the great-work skip to "the GreatWorkOptimizer of Civ6DllMods, which did
  it first", with its own number (93.9 s for one search; 132–160 s in another test); present the Harmony in Diversity Lua fix as new,
  with its own number (Lua at the human turn start 15.1 -> 5.7 s). Do not present the 160 s of the first step as saved by either one alone.
- **Scanning cursor**: sweep a cursor over all 6,996 plots; the fixed version flashes only the plot that changed.
- **Shrinking bars**: 218 -> 57.8 -> 33.5; label both fixes of the first step with their origin, and the second step as new.
