# 文明6性能优化（完整版） / Civ6 Performance (Full)

[中文](#中文) | [English](#english)

## 中文

第二个条目“文明6性能优化（完整版）”0.5.0 的生成说明。创意工坊：<https://steamcommunity.com/sharedfiles/filedetails/?id=3856548507>
压缩包：[Releases](https://github.com/bingyang1132/civ6-performance/releases) 里的 `Civ6PerformancePlugins-0.5.0.zip`。

**0.5.0：后期过回合更快，读档和开局生成地形前少等约 2 秒。带上兼容版 0.5.0 的地图钉界面脚本（装有地图钉模组 Detailed Map Tacks 时，
读档后和每次轮到玩家时约 10 s → 不到 0.2 s）；Civ6Perf_Yields 更新到 0.2.0（新增两项）；新增全局插件 Civ6Perf_Terrain；其余四个插件和 0.4.0 逐字节相同，
不改变游戏结果；Civ6DllMods 基础插件仍暂时移除。** 0.2.0 中人物颜色异常、边境线异常和联机进封建时代崩溃来自基础插件的两个模块
（UnlockModelLimit：DX11 缓冲区没有释放，句柄耗尽；GreatWorkOptimizer：跳过与否不确定，联机不同步），已提交修复给作者
（<https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7>）。作者发布修复版后再考虑加回。

完整版由以下部分组成：

| 部分 | 来源 | 在模组里的位置 |
|---|---|---|
| 兼容版的全部 Lua/SQL | 本仓库 [`Civ6Performance/`](../Civ6Performance)，**逐字节相同、路径相同**（发布脚本从同一份源生成，检查脚本逐字节核对） | `Civ6Performance_LuaFix.lua`、`CityBannerManager_Civ6PerfPolicy.lua`、`ToolTipLoader_Civ6PerfPolicy.lua`、`ToolTipLoader_Civ6PerfMapTacks.lua`、`SQL/`、`UI/FrontEnd/LoadSaveMenu_Shared.lua` |
| 本仓库自己的两个插件：Civ6Perf_GameCore（游戏核心插件：SkipHumanGreatWorks、FastPlotChangedRequirement）和 Civ6Perf_SyncFix（全局插件：同步表修复） | 0.1.1 随附的文件，**原样**（文件版本 0.1.0）。源码、离线测试和构建脚本在 [`archive/plugins/`](../archive/plugins/README.md)（`/Brepro`，可逐字节复现这两个 DLL）；设置文件 [`Civ6Perf_GameCore.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/GameCore/Civ6Perf_GameCore.ini)、[`Civ6Perf_SyncFix.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/Global/Civ6Perf_SyncFix.ini) | `Binaries/Win64/Plugins/GameCore/Civ6Perf_GameCore.dll`、`.ini`；`Binaries/Win64/Plugins/Global/Civ6Perf_SyncFix.dll`、`.ini` |
| 本仓库自己的 Civ6Perf_SaveList 0.1.0（全局插件：存档列表） | 0.3.0 新增。源码、地址核对脚本、离线测试和构建脚本在 [`SaveList/`](SaveList)（`/Brepro`，可逐字节复现这个 DLL）；设置文件 [`Civ6Perf_SaveList.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/Global/Civ6Perf_SaveList.ini) | `Binaries/Win64/Plugins/Global/Civ6Perf_SaveList.dll`、`.ini` |
| 本仓库自己的 Civ6Perf_ModQuery 0.1.0（全局插件：主菜单和模组页） | 0.3.0 新增。源码、地址核对脚本、离线测试和构建脚本在 [`ModQuery/`](ModQuery)（`/Brepro`，可逐字节复现这个 DLL）；设置文件 [`Civ6Perf_ModQuery.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/Global/Civ6Perf_ModQuery.ini) | `Binaries/Win64/Plugins/Global/Civ6Perf_ModQuery.dll`、`.ini` |
| 本仓库自己的 Civ6Perf_Yields 0.2.0（游戏核心插件：产出计算） | 0.4.0 新增，0.5.0 更新。源码、地址核对脚本、离线测试和构建脚本在 [`Yields/`](Yields)（`/Brepro`，可逐字节复现这个 DLL）；设置文件 [`Civ6Perf_Yields.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/GameCore/Civ6Perf_Yields.ini) | `Binaries/Win64/Plugins/GameCore/Civ6Perf_Yields.dll`、`.ini` |
| 本仓库自己的 Civ6Perf_Terrain 0.1.0（全局插件：生成地形前的地块扫描） | 0.5.0 新增。源码、地址核对脚本、离线测试和构建脚本在 [`Terrain/`](Terrain)（`/Brepro`，可逐字节复现这个 DLL）；设置文件 [`Civ6Perf_Terrain.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/Global/Civ6Perf_Terrain.ini) | `Binaries/Win64/Plugins/Global/Civ6Perf_Terrain.dll`、`.ini` |
| Civ6DllLoader 1.5.5 的薄壳和加载器本体 | [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader) 官方发布包，原样，经作者同意随附（见 [`THIRD_PARTY_Civ6DllLoader.txt`](Civ6PerformancePlugins/THIRD_PARTY_Civ6DllLoader.txt)） | `Binaries/Win64/GameCore_XP2_Shell_FinalRelease.dll`、`Binaries/Win64/Civ6DllLoader.runtime.dll` |

| 插件文件 | sha256（前四个和 0.1.1 相同） |
|---|---|
| `Civ6Perf_GameCore.dll` | `f8ddb7b13b21574280d852b5f7740d3460e3c3e3e473a66dad9857f2862790fd` |
| `Civ6Perf_GameCore.ini` | `a6ccea1dccc255a453366e878de6c7970d28d32211cd25a7c333c642e716b51d` |
| `Civ6Perf_SyncFix.dll` | `42d46af6fedf246e64edc4ce736a0a67e28f4a8511dd8903adf0642d6dcdbedc` |
| `Civ6Perf_SyncFix.ini` | `e35d327bcc5ba3c3a4040ad3d8d211146bec50f31600e6c4e6506104c7e5930a` |
| `Civ6Perf_SaveList.dll` | `2f410125729660d715061f886373c791e16191b15d60d97e7d83598b341e48c6` |
| `Civ6Perf_SaveList.ini` | `da9c851a5cb4eef2c3fd2426a1ec1d74ec49d4bd90b9105702f870990781f009` |
| `Civ6Perf_ModQuery.dll` | `1e687bd27aefdaff99e1508044731690df5c7a82ac88d15093e73c2948f86be4` |
| `Civ6Perf_ModQuery.ini` | `6d51803dfd6aa28b6c4060591b39d0350f272d65ecae00037e0598163c6624bf` |
| `Civ6Perf_Yields.dll` | `e7c1131a355379f967af907aa89916f6b9ccb7696063aced1527e127db832c99` |
| `Civ6Perf_Yields.ini` | `ed97f0cbaa3f1b01d4172a95df1698849ffc33cf0fbd78976304ed47b6b7a59a` |
| `Civ6Perf_Terrain.dll` | `85fd7bc5be98d62fb9a455a5b084bd8a6429e879169190f270032e74cc824f67` |
| `Civ6Perf_Terrain.ini` | `ab9e7affa06a1be6997e44cee27f7b575ae3dabde96ebdfd5ed111d906a51a39` |

本文件夹里的 [`Civ6PerformancePlugins/`](Civ6PerformancePlugins) 是模组自己的文本文件（modinfo、自动安装加载器的 `Config.sql`、标记文件、说明、
六个插件的 ini、`SHA256SUMS.txt`），不含二进制文件，也不重复兼容版的 Lua/SQL。Civ6Perf_GameCore 和 Civ6Perf_SyncFix 的 ini 也是 0.1.1 的原样，文件头写着当时的模组名
“文明6性能优化-可选插件 0.1.1”。

**六个插件做什么**（都不改变游戏结果）：
- SkipHumanGreatWorks：游戏每回合会替人类玩家也跑一遍“巨作收藏分析”（`AI::CultureAi_GreatWorks::Execute`，AI 自动摆放巨作的搜索；
  作者的和而不同后期存档上每回合 94–160 s），算出的方案对人类从不执行。插件对人类只调用 `CalculateGreatWorkValues` 并设置这项任务的
  完成标记（原版在这项分析结尾做的同一步），跳过搜索本身；AI 玩家不变。这一项是 Civ6DllMods 的 GreatWorkOptimizer 先做的。
- FastPlotChangedRequirement（城市扫图）：任何一格的归属或改良变化时，“城市拥有已改良的某资源”条件只用游戏自己的同一个判断检查变化的那一格，
  不再把全图逐格扫一遍；条件更新的次数、顺序和参数与原版相同。
- 同步表修复（Civ6Perf_SyncFix，全局插件，所以齿轮面板里的“启用全局插件”也要勾上）：修改器登记/注销不再沿几万长的链表逐个比较；
  每批开始时整表核对，不一致就关掉快速路径。
- 存档列表（Civ6Perf_SaveList，全局插件）：打开读档页或存档页时，引擎在主线程上读每个存档的头部（作者的存档每个约 1,300 条记录）。
  它的文件流没有缓冲，每个 2 或 4 字节的字段都是一次 `ReadFile`，一个存档 7,700 多次、约 43 ms。插件只在引擎解析这一个存档头部期间，
  用一次读 64 KB 的块来回答同一个文件上的小读取；解析代码仍是引擎自己的，拿到的字节、字节数和文件位置都不变。
  涉及的 9 个函数启动时逐个核对，有任何不同就什么都不挂钩。
  离线测试：把两个游戏 exe 映射进内存（不启动），用引擎自己的解析代码读存档副本，有无插件逐次比较约 6.2 万次读取，全部相同。
  实机（DX12，35–37 个存档，2026-12-21）：打开一次的卡顿从约 1.85 s（一次启动里头一次 2.8–3.1 s）降到 0.04–0.12 s，主菜单和游戏内都测过；
  DX11 只做过离线测试。
- 主菜单和模组页（Civ6Perf_ModQuery，全局插件）：
  - 模组数据库（Mods.sqlite）：界面每次只查一个值，打开模组页要查上千次。每次查询都单独加锁、检查文件、解锁，约 50–85 µs，查询本身只要 1–2 µs。
    插件在一次输入事件、一次界面更新或一次“已启用模组”列表的生成期间，在同一个连接上保持一条只读语句不关，锁就一直拿着，中间的查询不再重复
    加锁。游戏自己的语句照常执行，写入照常立即提交，结束时释放锁。
  - 工坊条目：游戏为每个模组找出它的文件夹属于哪个订阅条目，做法是和每个条目的路径逐字符比较，每个字符都要通过 C++ locale 转成小写。
    这些路径前几十个字符都一样，220 多个模组一次点击要约 80 ms。插件跳过两边相同的字符，两边都是数字时直接比较，其余字符仍交给游戏自己的函数。
  - 涉及的 7 个函数启动时逐个核对，有任何不同就什么都不挂钩。
  - 离线测试（两个游戏 exe，模组数据库的副本）：查询结果、写入、回滚、异常退出和关闭数据库都和原版一致；40 万组随机路径比较和游戏自己的函数结果全部相同。
  - 实机（DX12，220 多个模组，2026-12-22）：打开模组页约 1.8 s → 0.24 s，启用或停用一个模组 0.45–0.5 s → 约 0.1 s，数字见
    [REPORT.md](../REPORT.md) 第 5 节。改过模组后离开模组页仍要 2.5 s 左右：游戏在重新载入所有模组的配置，插件没有改这一步。DX11 只做过离线测试。
- 产出计算（Civ6Perf_Yields，游戏核心插件）：换政策卡或切换政体会让每座城的产出重新计算，引擎同时生成产出提示的每一行（`TrackedValue::AddStep`）。
  - MergeYieldEvents（提速的主要来源）：卡上的每个加成作用到每座城，引擎都发一次“城市产出变了”的事件（0xef1e2348），每次都把整座城和玩家的
    四块数据重新计算、抄进界面用的缓存。一次切换政体发约 1,516 次，占 97% 的时间，实际只有 21 座城变化。插件只在执行政策命令和切换政体期间，
    把同一座城、同一种产出的事件合并，在下一个别的事件发出之前或命令结束时发一次（约 67 次）；政策事件一个不少，顺序不变。
    这份缓存只给界面用，不参与游戏计算。引擎自己在确认政策时对玩家那几块数据也是这样合并的，但没有包括城市和切换政体。
    要挂九个地址，有一个被别的插件占用或字节不符，这一项就整体不生效。
  - FastStepInsert：引擎把新的一行追加到末尾，再用 `std::rotate` 移到排好序的位置，做法是逐对交换 184 字节的元素，每次交换一个
    `Localization::String` 都是三次深复制。插件用直接移动字节的办法得到同样的排列；元素的每个成员都和自身地址无关，
    引擎自己的移动构造函数（同一个 vector 扩容时用的）也是逐成员照搬。
  - FastFindUpdateChange：`City::Buildings::FindUpdateChange` 逐项查找时，原版几乎每一项都重新取一次玩家的建筑表；插件整个列表只取一次，
    查找顺序和返回的项相同。
  - FastResourceYields（0.5.0 新增）：有的加成按“城市改良了几种资源”给产出。原版对每一种资源都把城市的地块从头走一遍；
    插件只走一遍，同时记下所有资源。没有这类加成时用不到。
  - FastEntertainmentAmenities（0.5.0 新增）：计算娱乐带来的宜居度时，原版对每一种建筑先查资料，再看城市有没有；插件先问有没有，有才查。
    这两项什么都不缓存，每次都现读引擎的数据。游戏外单线程跑同一回合约 31.6 s → 19.4 s；游戏里大多并行，省得少一些，没有单独测过。
  - 涉及的函数和代码字节在每局加载时逐个核对，有任何不同，对应的那一项就不挂钩。
  - 离线测试：把游戏自己的两个 DLL 加载进测试程序，原版函数和插件函数逐次比较，25 项全部通过。又在游戏外用游戏自己的 GameCore 运行
    一个 104 座城的存档（清空政策、切换政体两次、一整个 AI 回合），比较了约 3,900 万次查找和 46 万次插入，没有一次不同。
    合并事件这一项：同一串操作（确认、换卡、切换政体、随机更换、换卡后再过一回合）分别用原版和插件执行，槽里的卡、约 5.8 万条加成的状态和
    每座城的六项产出全部相同。
  - 实机（第 81 回合、21 座城的和而不同存档，2026-12-26，和两个政策卡界面脚本一起）：数字见 [REPORT.md](../REPORT.md) 第 5 节。
    0.5.0 新增的两项在实机里抽查了 15,000 + 41,518 次，没有一次和原版不同（2026-12-27）。
- 地形（Civ6Perf_Terrain，全局插件）：
  - 读档和开局生成地形前，引擎要为每一小块地形列出附近的地块，每一小块都把全图扫描一遍（106×66 的地图约 3,700 万次判断，单线程）。
    插件先算出哪些行、哪些列可能选中，只判断这些地块，算式和先后顺序不变，所以列表相同。列表放进游戏自己的数组，内存也由游戏自己的函数分配。
  - 地图尺寸或地块位置不符合预期时，交回原版函数。涉及的 12 个函数启动时逐个核对，有任何不同就什么都不挂钩。
  - 离线测试（两个游戏 exe，各 1,000 张随机地图、3,000 次调用）：由游戏自己的代码创建、读取和释放列表，和原版逐字节相同，没有多出或错误释放的内存。
  - 实机（DX12，106×66，2026-12-27）：1.8–2.3 s → 约 1.5 ms；测试版在三次读档时和原版的结果逐项比较，三次相同。DX11 只做过离线测试。

另一个插件已经挂在同一地址时，对应的那一项让出并写日志。

**暂不支持 Linux / SteamOS（Steam Deck）。** 附带的加载器在 Proton 下可能导致游戏启动时崩溃，已反馈给加载器作者，请改用兼容版。Linux / SteamOS 下已经装过加载器的，还要删掉游戏 `Base\Binaries\Win64Steam` 文件夹里的 `winmm.dll`。

**两个条目只需要一个，优先用完整版；两个可以同时启用。** 如果遇到兼容性问题（例如崩溃，或导致其他模组失效），停用完整版，只用兼容版。
完整版的 Lua/SQL 组件带 `criteria="Civ6PerformanceFull_CompatibleEditionNotInUse"`（`<ModInUse inverse="1">7598d7cd-22e8-4756-9794-d38aee9c9743</ModInUse>`），兼容版正在使用时这些组件不执行，
由兼容版的同一份文件生效，插件照常加载。2026-12-25 的实机日志确认了这一点（两个版本都是 0.4.0）。两个都用时请保持版本一致。

经过：0.1.x 随附这两个插件。0.2.0 改为随附 Civ6DllMods 基础插件（1.0.0.4），因为同样的三项功能都在基础插件里（GreatWorkOptimizer
是 Civ6DllMods 先做的；CityPlotScan、SyncArchiveIndex 由本仓库作者移植进去）。0.2.1 紧急移除了基础插件；0.2.2 只用自己的插件补回巨作一项；
0.2.3 把 0.1.1 的两个插件原样放回来；0.3.0 新增 Civ6Perf_SaveList 和 Civ6Perf_ModQuery；0.4.0 新增 Civ6Perf_Yields 和两个政策卡界面脚本；
0.5.0 新增 Civ6Perf_Terrain 和地图钉界面脚本，更新 Civ6Perf_Yields。

## English

How item 2, "Civ6 Performance (Full)" 0.5.0, is put together. Steam Workshop: <https://steamcommunity.com/sharedfiles/filedetails/?id=3856548507>
Zip: `Civ6PerformancePlugins-0.5.0.zip` on the [Releases](https://github.com/bingyang1132/civ6-performance/releases) page.

**0.5.0: faster late-game turns, and about 2 s less before terrain is generated for a loaded save or a new game. It carries the map
tack script of the Compatible edition 0.5.0 (with the Detailed Map Tacks mod, about 10 s -> under 0.2 s after loading and at the
start of each of your turns), Civ6Perf_Yields 0.2.0 with two more parts, and the new Global plugin Civ6Perf_Terrain. The other four plugins are byte-identical to 0.4.0, game results are unchanged, and the Civ6DllMods base plugin is still temporarily
removed.** The wrong character colours, broken borders and multiplayer crash on entering the Medieval Era in 0.2.0 came from
two of its modules (UnlockModelLimit: DX11 buffers never released, handle exhaustion; GreatWorkOptimizer: nondeterministic
skip, multiplayer desync); a fix was sent to its authors (<https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7>). Adding it back will be considered once they
publish the fixed release.

The full edition consists of:

| Part | Source | Place in the mod |
|---|---|---|
| All Lua/SQL of the Compatible edition | [`Civ6Performance/`](../Civ6Performance) of this repository, **byte-identical, same paths** (generated from the same source by the release script, compared byte by byte by the checks) | `Civ6Performance_LuaFix.lua`, `CityBannerManager_Civ6PerfPolicy.lua`, `ToolTipLoader_Civ6PerfPolicy.lua`, `ToolTipLoader_Civ6PerfMapTacks.lua`, `SQL/`, `UI/FrontEnd/LoadSaveMenu_Shared.lua` |
| This repository's own two plugins: Civ6Perf_GameCore (GameCore plugin: SkipHumanGreatWorks, FastPlotChangedRequirement) and Civ6Perf_SyncFix (Global plugin: sync table fix) | the files shipped with 0.1.1, **unchanged** (file version 0.1.0). Source, offline tests and build scripts: [`archive/plugins/`](../archive/plugins/README.md) (`/Brepro`, rebuilds both DLLs byte for byte); settings files [`Civ6Perf_GameCore.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/GameCore/Civ6Perf_GameCore.ini), [`Civ6Perf_SyncFix.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/Global/Civ6Perf_SyncFix.ini) | `Binaries/Win64/Plugins/GameCore/Civ6Perf_GameCore.dll`, `.ini`; `Binaries/Win64/Plugins/Global/Civ6Perf_SyncFix.dll`, `.ini` |
| This repository's own Civ6Perf_SaveList 0.1.0 (Global plugin: save list) | new in 0.3.0. Source, address check, offline test and build script: [`SaveList/`](SaveList) (`/Brepro`, rebuilds the DLL byte for byte); settings file [`Civ6Perf_SaveList.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/Global/Civ6Perf_SaveList.ini) | `Binaries/Win64/Plugins/Global/Civ6Perf_SaveList.dll`, `.ini` |
| This repository's own Civ6Perf_ModQuery 0.1.0 (Global plugin: main menu and Mods page) | new in 0.3.0. Source, address check, offline test and build script: [`ModQuery/`](ModQuery) (`/Brepro`, rebuilds the DLL byte for byte); settings file [`Civ6Perf_ModQuery.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/Global/Civ6Perf_ModQuery.ini) | `Binaries/Win64/Plugins/Global/Civ6Perf_ModQuery.dll`, `.ini` |
| This repository's own Civ6Perf_Yields 0.2.0 (GameCore plugin: yield calculation) | new in 0.4.0, updated in 0.5.0. Source, address check, offline test and build script: [`Yields/`](Yields) (`/Brepro`, rebuilds the DLL byte for byte); settings file [`Civ6Perf_Yields.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/GameCore/Civ6Perf_Yields.ini) | `Binaries/Win64/Plugins/GameCore/Civ6Perf_Yields.dll`, `.ini` |
| This repository's own Civ6Perf_Terrain 0.1.0 (Global plugin: plot scan before terrain generation) | new in 0.5.0. Source, address check, offline test and build script: [`Terrain/`](Terrain) (`/Brepro`, rebuilds the DLL byte for byte); settings file [`Civ6Perf_Terrain.ini`](Civ6PerformancePlugins/Binaries/Win64/Plugins/Global/Civ6Perf_Terrain.ini) | `Binaries/Win64/Plugins/Global/Civ6Perf_Terrain.dll`, `.ini` |
| Shell and runtime of Civ6DllLoader 1.5.5 | official release of [Civ6DllLoader](https://github.com/sociometry/Civ6DllLoader), unchanged, included with its author's permission (see [`THIRD_PARTY_Civ6DllLoader.txt`](Civ6PerformancePlugins/THIRD_PARTY_Civ6DllLoader.txt)) | `Binaries/Win64/GameCore_XP2_Shell_FinalRelease.dll`, `Binaries/Win64/Civ6DllLoader.runtime.dll` |

| Plugin file | sha256 (the first four are the same as in 0.1.1) |
|---|---|
| `Civ6Perf_GameCore.dll` | `f8ddb7b13b21574280d852b5f7740d3460e3c3e3e473a66dad9857f2862790fd` |
| `Civ6Perf_GameCore.ini` | `a6ccea1dccc255a453366e878de6c7970d28d32211cd25a7c333c642e716b51d` |
| `Civ6Perf_SyncFix.dll` | `42d46af6fedf246e64edc4ce736a0a67e28f4a8511dd8903adf0642d6dcdbedc` |
| `Civ6Perf_SyncFix.ini` | `e35d327bcc5ba3c3a4040ad3d8d211146bec50f31600e6c4e6506104c7e5930a` |
| `Civ6Perf_SaveList.dll` | `2f410125729660d715061f886373c791e16191b15d60d97e7d83598b341e48c6` |
| `Civ6Perf_SaveList.ini` | `da9c851a5cb4eef2c3fd2426a1ec1d74ec49d4bd90b9105702f870990781f009` |
| `Civ6Perf_ModQuery.dll` | `1e687bd27aefdaff99e1508044731690df5c7a82ac88d15093e73c2948f86be4` |
| `Civ6Perf_ModQuery.ini` | `6d51803dfd6aa28b6c4060591b39d0350f272d65ecae00037e0598163c6624bf` |
| `Civ6Perf_Yields.dll` | `e7c1131a355379f967af907aa89916f6b9ccb7696063aced1527e127db832c99` |
| `Civ6Perf_Yields.ini` | `ed97f0cbaa3f1b01d4172a95df1698849ffc33cf0fbd78976304ed47b6b7a59a` |
| `Civ6Perf_Terrain.dll` | `85fd7bc5be98d62fb9a455a5b084bd8a6429e879169190f270032e74cc824f67` |
| `Civ6Perf_Terrain.ini` | `ab9e7affa06a1be6997e44cee27f7b575ae3dabde96ebdfd5ed111d906a51a39` |

[`Civ6PerformancePlugins/`](Civ6PerformancePlugins) in this folder holds the mod's own text files (modinfo, the `Config.sql` that installs the
loader, the marker file, the readme, the six plugin inis, `SHA256SUMS.txt`); no binaries, and not a second copy of the
Compatible edition's Lua/SQL. The inis of Civ6Perf_GameCore and Civ6Perf_SyncFix are also unchanged from 0.1.1; their header names the mod as it was called then,
"Civ6 Performance - Optional Plugins 0.1.1".

**What the six plugins do** (none changes game results):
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
- Save list (Civ6Perf_SaveList, Global plugin): opening the Load or Save page makes the engine read the header of every save
  on the main thread (about 1,300 records each in the author's saves). Its file stream has no buffer: every 2- or 4-byte field
  is one `ReadFile`, more than 7,700 per save, about 43 ms. While the engine parses one save header, and only then, the plugin
  answers small reads of that same file from a 64 KB block; the parser is still the engine's own and gets the same bytes,
  counts and file positions. The 9 functions involved are checked at start; any difference and nothing is hooked.
  Offline test: both game executables are mapped into memory (never started) and the engine's own parser reads copies of saves
  with and without the plugin; about 62,000 reads compared one by one, all equal. In game (DX12, 35-37 saves, 2026-12-21) the
  freeze of one opening went from about 1.85 s (2.8-3.1 s for the first one of a session) to 0.04-0.12 s, tested in the main
  menu and in game; DX11 was tested offline only.
- Main menu and Mods page (Civ6Perf_ModQuery, Global plugin):
  - Mod database (Mods.sqlite): the interface asks for one value at a time, more than a thousand queries when the Mods page
    opens. Every query locks, checks and unlocks the file by itself, about 50-85 us, while the query alone takes 1-2 us. During
    one input event, one interface update or one build of the "enabled mods" list the plugin keeps one read statement open on
    the same connection, so the lock is held and the queries in between do not take it again. The game's own statements run
    unchanged, writes still commit at once, and the lock is released at the end.
  - Workshop items: to find the subscribed item a mod's folder belongs to, the game compares its path with the path of every
    item, character by character, each converted to lower case through the C++ locale. The first few dozen characters are the
    same in all of them; with 220+ mods this is about 80 ms per click. The plugin skips characters that are identical on both
    sides, compares digit with digit directly and leaves every other character to the game's own function.
  - The 7 functions involved are checked at start; any difference and nothing is hooked.
  - Offline test (both game executables, a copy of the mod database): query results, writes, rollback, exceptions and closing
    the database behave as in the unmodified game; 400,000 random path comparisons give the same answers as the game's function.
  - In game (DX12, 220+ mods, 2026-12-22): opening the Mods page about 1.8 s -> 0.24 s, enabling or disabling a mod 0.45-0.5 s
    -> about 0.1 s; numbers in [REPORT.md](../REPORT.md), section 5. Leaving the Mods page after changing mods still takes about
    2.5 s: the game reloads the configuration of all mods, which the plugin does not change. DX11 was tested offline only.
- Yield calculation (Civ6Perf_Yields, GameCore plugin): changing policy cards or the government makes the engine compute the
  yields of every city again, and with them every line of the yield tooltips (`TrackedValue::AddStep`).
  - MergeYieldEvents (most of the gain): for every bonus of a card applied to every city the engine sends the event "a yield of
    this city changed" (0xef1e2348), and each time the whole city and four parts of the player are computed again and copied into
    the cache the interface reads. One government change sends about 1,516 of them, 97% of its time, although only 21 cities
    change. While a policy command or a government change runs, the plugin merges the events for the same city and yield and sends
    them once, before the next other event leaves or when the command ends (about 67). Every policy event is still sent, in the same
    order. The cache is for the interface only and takes no part in the game's own calculations. The engine itself merges the
    player parts this way when policies are confirmed, but not the cities and not a government change. It needs nine addresses; if
    another plugin holds one of them or a byte differs, this part stays off.
  - FastStepInsert: the engine appends the new line and moves it to its sorted place with `std::rotate`, which swaps the
    184-byte elements pairwise; each swap of a `Localization::String` is three deep copies. The plugin produces the same
    permutation by moving the bytes. No member of the element depends on its own address, and the engine's own move
    constructor, which the same vector uses when it grows, also copies the members as they are.
  - FastFindUpdateChange: `City::Buildings::FindUpdateChange` fetches the player's building table again for almost every entry
    it looks at; the plugin fetches it once for the whole list. Search order and the entry returned are the same.
  - FastResourceYields (new in 0.5.0): some bonuses give yields per resource type a city has improved. The original walks the
    city's plots once for every resource type; the plugin walks them once and notes all resources. Not used without such a bonus.
  - FastEntertainmentAmenities (new in 0.5.0): for amenities from entertainment, the original looks up every building's data
    before it asks whether the city has the building; the plugin asks first. Neither of these two parts caches anything; both read
    the engine's data on every call. The same turn outside the game on one thread: about 31.6 s -> 19.4 s; in the game most of this
    runs in parallel, so the gain is smaller and was not measured separately.
  - The functions and code bytes involved are checked when a game loads; any difference and that feature is not hooked.
  - Offline test: the game's own two DLLs are loaded into a test program and the original and the plugin's functions are
    compared call by call; all 25 tests pass. The game's own GameCore was also run outside the game on a save
    with 104 cities (all policies removed, two government changes, one whole AI turn): about 39 million look-ups and 460,000
    insertions were compared with the original, with no difference. For the merged events the same actions (confirming, swapping,
    changing the government, random changes, one more turn after a change) were run with the original and with the plugin: the
    cards in the slots, the state of about 58,000 modifiers and the six yields of every city are all the same.
  - In game (turn-81 HD save with 21 cities, 2026-12-26, together with the two policy card scripts): numbers in
    [REPORT.md](../REPORT.md), section 5. The two parts new in 0.5.0 were spot-checked in game: 15,000 + 41,518 calls, none
    different from the original (2026-12-27).
- Terrain (Civ6Perf_Terrain, Global plugin):
  - Before terrain is generated for a loaded save or a new game, the engine lists the plots near every small piece of terrain and
    scans the whole map for each piece (about 37 million tests on a 106×66 map, on one thread). The plugin first works out which
    rows and columns can match and tests only those plots, with the same formulas in the same order, so the list is the same. It
    goes into the game's own arrays, allocated by the game's own function.
  - If the map size or the plot positions are not as expected, the original function runs. The 12 functions involved are checked
    at start; any difference and nothing is hooked.
  - Offline test (both game executables, 1,000 random maps and 3,000 calls each): the game's own code creates, reads and frees the lists; they are
    byte-identical to the original's, with no memory left over or freed wrongly.
  - In game (DX12, 106×66, 2026-12-27): 1.8-2.3 s -> about 1.5 ms; during three save loads a test build was compared with the
    original item by item, identical all three times. DX11 was tested offline only.

If another plugin already hooks the same address, that part steps back and logs it.

**Linux / SteamOS (Steam Deck) is not supported yet.** Under Proton the included loader may crash the game at startup (reported to its author).
Use the Compatible edition; if the loader is already installed on Linux / SteamOS, also delete `winmm.dll` in the game's `Base\Binaries\Win64Steam` folder.

**You only need one of the two items; prefer the Full edition. Both can be enabled together.** If the Full edition causes
compatibility problems (for example a crash, or another mod stops working), disable it and use the Compatible edition alone.
The full edition's Lua/SQL components carry `criteria="Civ6PerformanceFull_CompatibleEditionNotInUse"` (`<ModInUse inverse="1">7598d7cd-22e8-4756-9794-d38aee9c9743</ModInUse>`):
they do not run while the Compatible edition is in use, whose identical files run instead; the plugins load as usual. An
in-game log of 2026-12-25 confirms this (both editions at 0.4.0). Keep both at the same version.

History: 0.1.x shipped these two plugins. 0.2.0 bundled the Civ6DllMods base plugin (1.0.0.4) instead, because the same three
functions are in it (GreatWorkOptimizer was done first by Civ6DllMods; CityPlotScan and SyncArchiveIndex were ported there by
this repository's author). 0.2.1 removed the base plugin as a hotfix; 0.2.2 brought back only the great-work skip with our own
plugin; 0.2.3 put the two 0.1.1 plugins back unchanged; 0.3.0 added Civ6Perf_SaveList and
Civ6Perf_ModQuery; 0.4.0 added Civ6Perf_Yields and the two policy card scripts; 0.5.0 adds
Civ6Perf_Terrain and the map tack script and updates Civ6Perf_Yields.
