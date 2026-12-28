文明6性能优化（完整版） / Civ6 Performance (Full)   0.5.0
=====================================================================

中文
----
0.5.0：后期过回合更快，读档和开局再快约 2 秒，计算结果和原版相同。更新后请完全退出游戏再启动。
  装有地图钉模组 Detailed Map Tacks 时，读档后和每次轮到玩家时不再长时间卡住（第 81、82 回合的和而不同存档：
  约 10 秒 → 不到 0.2 秒），图钉显示的产出不变。
  Civ6Perf_Yields 更新到 0.2.0：按改良资源种类的产出和娱乐带来的宜居度计算更快。
  新插件 Civ6Perf_Terrain：读档和开局生成地形前的地块扫描，巨大地图约 2 秒 → 约 2 毫秒。
  两个版本现在可以同时启用。
0.4.0：后期换政策卡、切换政体不再卡住，计算结果和原版相同。
  第 81 回合、21 座城的和而不同存档实测（从点确认到产出更新）：换 1 张政策卡约 47 秒 → 约 0.3 秒；
  切换政体约 41 秒 → 约 3.6 秒，画面不卡；切换政体后插满空槽约 16 秒 → 约 1.4 秒。
  由插件 Civ6Perf_Yields（产出计算更快）和两个界面脚本（只重新计算有变化的卡；城市横幅只刷新一次）一起做到。
0.3.0：新增两个插件。
  Civ6Perf_SaveList：打开读档页和存档页不再卡住（作者 36 个存档：约 1.9 秒 → 约 0.1 秒，主菜单和游戏内都测过）。
  Civ6Perf_ModQuery：打开“额外内容”的模组页（作者 220 多个模组：约 1.8 秒 → 约 0.25 秒）、启用或停用模组
  （约 0.5 秒 → 约 0.1 秒）和主菜单点击都更快。改过模组后离开模组页仍会卡几秒，那是游戏在重新载入所有模组的配置。
Civ6DllMods 基础插件仍暂时移除：0.2.0 中人物颜色异常、边境线异常和联机进封建时代崩溃来自基础插件的两个模块，
已提交修复给作者（https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7），作者发布修复版后再考虑加回。

完整版 = 兼容版“文明6性能优化（兼容版）”的全部内容 + 本模组自己的六个插件 Civ6Perf_GameCore、Civ6Perf_SyncFix（0.1.1 的文件，原样）、Civ6Perf_SaveList、Civ6Perf_ModQuery、Civ6Perf_Yields、Civ6Perf_Terrain
+ 加载器 Civ6DllLoader 1.5.5（https://github.com/sociometry/Civ6DllLoader，DX11 和 DX12 都支持，经加载器作者同意随附，不用另外安装）。

完整版还是兼容版：
  - 完整版快得多（后期回合和读档），但需要加载器。两个版本都不改变游戏结果。
  - 兼容版不需要加载器，不改变游戏结果，可以和替换游戏核心的 DLL 模组同时使用。
  - 只需要一个，优先用完整版（本模组）。两个可以同时启用：本模组会跳过和兼容版重复的部分，效果和只用本模组相同。
  - 如果遇到兼容性问题（例如崩溃，或导致其他模组失效），停用本模组，只用兼容版。

安装：从创意工坊订阅，或把这个 Civ6PerformancePlugins 文件夹放进
  文档\My Games\Sid Meier's Civilization VI\Mods\
然后在游戏的“额外内容”里启用，开一局（新游戏或读档都行）。第一次会自动装好加载器并提示重启；重启一次即可，
以后加载器自动更新。主菜单右上角齿轮面板里的“启用全局插件”和“启用游戏核心插件”两项要勾上。
已经装过加载器的（主菜单右上角有齿轮按钮），启用后完全退出游戏再启动即可。
自动安装没成功时（开局后没有弹出“已安装，点击确定立即重启游戏”，重启后主菜单也没有齿轮按钮）：
有条件的话，强烈建议使用能读写本机文件的 AI agent（比如 DeepSeek 等，花不到一块钱）：把这个文件或创意工坊页面发给它，
让它按下面的清单排查，或者直接让它手动安装。这样能解决 99% 以上的问题。
按顺序排查：
  1. 游戏开着时订阅或启用的：完全退出游戏，重新启动，再开一局（启用模组后要重启一次游戏才生效）。
  2. 规则要是风云变幻。
  3. 停用其他替换游戏核心的模组（不基于 Civ6DllLoader 的 DLL 模组），它们会让自动安装不触发。
  4. 加载器目前只支持 Steam 版。
  5. 游戏装在 C 盘时，游戏目录可能没有写入权限，可以把游戏迁移到 C 盘之外
     （Steam 库里右键文明6 →“属性”→“已安装文件”→“移动安装文件夹”）。
  6. 看 Logs\Civ6DllLoader_Shell.log：没有这个文件，说明安装程序没被加载（看第 1–3 条）；有 failed 或 Loader missing，
     说明写文件失败，同一行写着原因（err=5 是没有写入权限，看第 5 条）。
  7. 装好了但插件没生效：本模组要保持启用，齿轮面板里“启用全局插件”和“启用游戏核心插件”两项都要勾上。
都不行就手动安装（只需一次）：把本模组文件夹里的 Binaries\Win64\Civ6DllLoader.runtime.dll 复制到游戏的
Base\Binaries\Win64Steam\ 文件夹（Steam 库里右键文明6 →“管理”→“浏览本地文件”可以打开游戏目录），改名为 winmm.dll；
那里如果有旧版加载器的 version.dll，删掉。启动游戏，主菜单右上角出现齿轮按钮就装好了。
卸载加载器：先停用本模组（启用着的话，下一局会把加载器装回来），再点主菜单齿轮面板里的“卸载加载器”，或删掉那个 winmm.dll。

本模组自己的六个插件（都不改变游戏结果，不改画面和渲染；前两个和 0.1.1 随附的文件逐字节相同，文件版本 0.1.0）：
  Civ6Perf_GameCore（游戏核心插件，每局加载）
    SkipHumanGreatWorks：游戏每回合会替人类玩家也跑一遍“巨作收藏分析”（AI 自动摆放巨作的搜索；作者的和而不同后期存档上
      每回合 94–160 秒），算出的方案对人类从不执行。插件对人类只计算巨作价值（原版在这项分析结尾做的同一步），跳过搜索本身；
      AI 玩家不受影响。这一项是 Civ6DllMods 的 GreatWorkOptimizer 先做的。
    FastPlotChangedRequirement（城市扫图）：任何一格的归属或改良变化时，“城市拥有已改良的某资源”条件不再把全图逐格扫一遍，
      只用游戏自己的同一个判断检查变化的那一格；条件更新的次数、顺序和参数与原版相同。
  Civ6Perf_SyncFix（全局插件，游戏启动时加载，所以齿轮面板里的“启用全局插件”也要勾上）
    同步表修复：修改器登记/注销不再沿几万长的链表逐个比较，读档和回合处理更快；每批开始时整表核对，不一致就关掉快速路径。
  Civ6Perf_SaveList（全局插件，版本 0.1.0）
    打开读档页或存档页时，游戏要读每个存档的头部；原版每次只读几个字节，一个存档要读七千多次，存档一多画面就卡住。
      插件改成每次读 64 KB，再由游戏自己的代码解析，得到的内容相同。云存档不走这条路，不受影响。
  Civ6Perf_ModQuery（全局插件，版本 0.1.0）
    主菜单点击和模组页要向模组数据库查询上千次，原版每查一次就给文件加锁、解锁一次；插件让一次点击只加一次锁，查到的内容相同。
      游戏还要为每个模组找出它属于哪个工坊条目，做法是逐字符比较文件夹路径；插件跳过两边相同的字符，结果相同。
  Civ6Perf_Yields（游戏核心插件，每局加载，版本 0.2.0）
    换政策卡或切换政体时，游戏要重新计算每座城的产出，同时生成产出提示里的每一行说明，并按顺序插入列表。
    MergeYieldEvents：每个加成作用到一座城，原版都把这座城和玩家的界面数据整份重算一遍，换一次政体要算约 1500 遍；
      插件把同一座城的合并，每张卡只算一次（约 67 遍），界面最后看到的数据相同。
    FastStepInsert：原版每插入一行，都要把排在它后面的每一行反复复制；插件只移动它们的位置，列表内容和顺序相同。
    FastFindUpdateChange：查找某建筑的产出加成时，原版几乎每看一项都重新取一次玩家和建筑表；插件整个列表只取一次，查到的内容相同。
    FastResourceYields：统计城市改良了几种资源时，原版为每种资源把城市的地块各走一遍；插件只走一遍，结果相同。
      只在有“按改良资源种类给产出”的加成时有用。
    FastEntertainmentAmenities：计算娱乐带来的宜居度时，插件先看城市有没有那座建筑，有才查建筑资料，结果相同。
  Civ6Perf_Terrain（全局插件，版本 0.1.0）
    读档和开局生成地形前，原版为每一小块地形把全图地块扫描一遍；插件只看附近的地块，选出的地块和顺序相同。
  每一项都可以在对应的 ini 里关闭（Binaries\Win64\Plugins\GameCore\ 里的 Civ6Perf_GameCore.ini、Civ6Perf_Yields.ini，Plugins\Global\ 里的 Civ6Perf_SyncFix.ini、
  Civ6Perf_SaveList.ini、Civ6Perf_ModQuery.ini、Civ6Perf_Terrain.ini）。
  日志：Logs 文件夹里和插件同名的 .log 文件，加载状态也在 Logs\Civ6DllLoader_Loader.log 里。
  另一个插件已经接管同一处时，本插件的那一项让出，日志里写明。前两个插件的 ini 文字也是 0.1.1 时的原样（文件头写着当时的模组名）。
  Civ6DllMods 基础插件（https://github.com/Civ6DllCommunity/Civ6DllMods）暂时不在本模组里。

内容：
  Civ6Performance_LuaFix.lua、CityBannerManager_Civ6PerfPolicy.lua、ToolTipLoader_Civ6PerfPolicy.lua、
  ToolTipLoader_Civ6PerfMapTacks.lua、SQL\、UI\FrontEnd\LoadSaveMenu_Shared.lua
                                 与兼容版逐字节相同（和而不同 Lua 修复、城市横幅、换政策卡、地图钉、加载索引、读档页）
  Binaries\Win64\Plugins\GameCore\Civ6Perf_GameCore.dll、.ini   本模组的游戏核心插件和它的设置，每局加载
  Binaries\Win64\Plugins\GameCore\Civ6Perf_Yields.dll、.ini     本模组的游戏核心插件（产出计算）和它的设置，每局加载
  Binaries\Win64\Plugins\Global\Civ6Perf_SyncFix.dll、.ini      本模组的全局插件（同步表修复）和它的设置，游戏启动时加载
  Binaries\Win64\Plugins\Global\Civ6Perf_SaveList.dll、.ini     本模组的全局插件（存档列表）和它的设置，游戏启动时加载
  Binaries\Win64\Plugins\Global\Civ6Perf_ModQuery.dll、.ini     本模组的全局插件（主菜单和模组页）和它的设置，游戏启动时加载
  Binaries\Win64\Plugins\Global\Civ6Perf_Terrain.dll、.ini     本模组的全局插件（生成地形前的地块扫描）和它的设置，游戏启动时加载
  Binaries\Win64\GameCore_XP2_Shell_FinalRelease.dll、Civ6DllLoader.runtime.dll
                                 Civ6DllLoader 1.5.5 的薄壳和加载器本体，原样随附（见 THIRD_PARTY_Civ6DllLoader.txt）
  Data\Civ6PerformancePlugins_Config.sql   还没装加载器时让游戏加载上面的薄壳，由它装好加载器
  Data\Civ6PerformancePlugins_InGame.txt    空标记文件（让游戏开局时带上本模组，上面的 sql 才会执行；不改任何游戏内容）
自动安装的过程记在 Logs\Civ6DllLoader_Shell.log。
只支持当前游戏版本（Steam 1.0.12.74）；版本不符时插件不生效并在日志里写明原因。联机没有测试过，联机时所有人最好用同样的模组。
卸载：存档不依赖本模组（AffectsSavedGames=0），随时可以停用或删除，之后重启游戏。0.5.0 不改变游戏结果。
说明、实测报告和源码：https://github.com/bingyang1132/civ6-performance（实测报告：REPORT.md）
感谢 Civ6DllMods 的贡献者（https://github.com/Civ6DllCommunity/Civ6DllMods；基础插件暂时移除；跳过巨作这一项是它先做的）
和 Civ6DllLoader 的作者（https://github.com/sociometry/Civ6DllLoader）。
感谢 利牙菠萝 的赞助。
感谢 Claude 的协助。此致谢仅针对这份工作本身，不代表对任何公司的认可。

English
-------
0.5.0: faster late-game turns, and loading a save or starting a game takes about 2 s less; computed results are the same as in
the original game. After updating, quit the game completely and restart.
  With the Detailed Map Tacks mod, no more long freeze after loading a save and at the start of each of your turns (HD save, turns
  81 and 82: about 10 s -> under 0.2 s); the yields on the tacks stay the same.
  Civ6Perf_Yields 0.2.0: faster yields per improved resource type and amenities from entertainment.
  New plugin Civ6Perf_Terrain: the plot scan before terrain generation takes about 2 ms instead of about 2 s on a huge map.
  Both editions can now be enabled together.
0.4.0: changing policy cards or the government no longer freezes the late game; computed results are the same as in the
original game.
  Measured in a turn-81 HD save with 21 cities, from confirming until the yields are updated: one card about 47 s -> about 0.3 s;
  switching government about 41 s -> about 3.6 s without a freeze; filling the empty slots after that about 16 s -> about 1.4 s.
  The plugin Civ6Perf_Yields (faster yield calculation) and two interface scripts
  (only changed cards are recomputed; city banners are redrawn once) do this together.
0.3.0: two new plugins.
  Civ6Perf_SaveList: opening the Load and Save pages no longer freezes the game (the author's 36 saves: about 1.9 s ->
  about 0.1 s, tested in the main menu and in game).
  Civ6Perf_ModQuery: opening the Mods page in Additional Content (the author's 220+ mods: about 1.8 s -> about 0.25 s),
  enabling or disabling a mod (about 0.5 s -> about 0.1 s) and main menu clicks are faster. Leaving the Mods page after
  changing mods still takes a few seconds: the game reloads the configuration of all mods.
The Civ6DllMods base plugin is still temporarily removed: the wrong character colours, broken borders and multiplayer
crash on entering the Medieval Era in 0.2.0 came from two of its modules; a fix was sent to its authors
(https://github.com/Civ6DllCommunity/Civ6DllMods/pull/7), and adding it back will be considered once they publish the fixed release.

Full edition = everything in the Compatible edition "Civ6 Performance (Compatible)" + this mod's own six plugins Civ6Perf_GameCore and
Civ6Perf_SyncFix (the 0.1.1 files, unchanged), Civ6Perf_SaveList, Civ6Perf_ModQuery, Civ6Perf_Yields and Civ6Perf_Terrain + the loader Civ6DllLoader 1.5.5 (https://github.com/sociometry/Civ6DllLoader; DX11 and DX12; included with its author's permission,
nothing else to install).

Full or Compatible edition:
  - The full edition is much faster (late-game turns and save loading), but needs the loader. Neither edition changes
    game results.
  - The Compatible edition needs no loader, keeps game results unchanged and works together with DLL mods that replace
    the GameCore.
  - You only need one; prefer the Full edition (this mod). Both can be enabled together: this mod skips the part it
    shares with the Compatible edition, with the same effect as this mod alone.
  - If it causes compatibility problems (for example a crash, or another mod stops working), disable this mod and use
    the Compatible edition alone.

Install: subscribe on the Steam Workshop, or put this Civ6PerformancePlugins folder into
  Documents\My Games\Sid Meier's Civilization VI\Mods\
then enable it in Additional Content and start a game (new or loaded). The first time, the loader installs itself and
asks for a restart; restart once and that's it, the loader updates itself from then on. In the gear panel at the top right
of the main menu, "enable global plugins" and "enable GameCore plugins" must be ticked.
If the loader is already installed (gear button at the top right of the main menu), just quit and restart the game after enabling.
If the automatic install did not work (no "installed, click OK to restart" window, and no gear button in the main menu after
a restart): if you can, we strongly recommend an AI agent that can read and write files on your PC (for example one using
DeepSeek; it costs only a few cents). Give it this file or the Workshop page and let it work through the checklist below,
or let it do the manual install. This solves more than 99% of problems.
Check in this order:
  1. Subscribed or enabled while the game was running: quit the game completely, start it again, then start a game
     (a newly enabled mod takes effect only after one game restart).
  2. The ruleset must be Gathering Storm.
  3. Disable other mods that replace the GameCore (DLL mods that do not use Civ6DllLoader); they stop
     the automatic install from starting.
  4. The loader currently supports the Steam version only.
  5. If the game is on drive C, its folder may not be writable; move the game off drive C
     (Steam library → right-click Civilization VI → Properties → Installed Files → Move install folder).
  6. Read Logs\Civ6DllLoader_Shell.log: if it does not exist, the installer was never loaded (see 1-3); if it says failed or
     Loader missing, writing the file failed and the same line gives the reason (err=5 means no write permission, see 5).
  7. Installed, but the plugins do nothing: keep this mod enabled and tick both "enable global plugins" and
     "enable GameCore plugins" in the gear panel.
If nothing helps, install it by hand (once only): copy Binaries\Win64\Civ6DllLoader.runtime.dll from this mod's folder
into the game's Base\Binaries\Win64Steam\ folder (right-click Civilization VI in the Steam library → Manage → Browse
local files opens the game folder) and rename it to winmm.dll; if a version.dll from an old loader version is there,
delete it. Start the game; a gear button at the top right of the main menu means it is installed.
To remove the loader: first disable this mod (while it is enabled, the next game installs the loader again), then click
"uninstall loader" in the main-menu gear panel, or delete that winmm.dll.

This mod's own six plugins (none changes game results, graphics or rendering; the first two are byte-identical to the
files shipped with 0.1.1, file version 0.1.0):
  Civ6Perf_GameCore (GameCore plugin, loaded per game)
    SkipHumanGreatWorks: every turn the game also runs the "great work collection analysis" for human players (the AI's
      great-work placement search; 94-160 s per turn on the author's late-game HD save) and never applies its result to
      a human. The plugin computes only the great-work values for humans (the same step the base game does at the end of
      that analysis) and skips the search itself; AI players are unchanged. The GreatWorkOptimizer of Civ6DllMods did
      this first.
    FastPlotChangedRequirement (city scan): when a plot changes owner or improvement, "city has improved resource"
      requirements no longer scan the whole map; the game's own test is applied to the changed plot only, and the
      requirement updates happen with the same count, order and arguments as in the base game.
  Civ6Perf_SyncFix (Global plugin, loaded at game start, which is why "enable global plugins" must be ticked too)
    sync table fix: registering or unregistering a modifier no longer compares along a chain tens of thousands long, so
      save loading and turn processing are faster; a full table check at the start of every burst switches the fast
      path off on any difference.
  Civ6Perf_SaveList (Global plugin, version 0.1.0)
    opening the Load or Save page makes the game read the header of every save, a few bytes at a time: more than seven
      thousand reads per save, so many saves freeze the screen. The plugin reads 64 KB at a time and the game's own code
      parses it; the result is the same. Cloud saves take another path and are not affected.
  Civ6Perf_ModQuery (Global plugin, version 0.1.0)
    main menu clicks and the Mods page ask the mod database more than a thousand times, and the game locks and unlocks the
      file for every query; with the plugin one click takes one lock, and the answers are the same. The game also finds the
      Workshop item of every mod by comparing folder paths character by character; the plugin skips the characters that are
      identical on both sides, with the same result.
  Civ6Perf_Yields (GameCore plugin, loaded per game, version 0.2.0)
    when policy cards or the government change, the game computes the yields of every city again, and with them every line
      of the yield tooltips, each inserted in order.
    MergeYieldEvents: for every single bonus applied to a city, the original recomputes all interface data of that city and
      of the player, about 1,500 times for one government change; the plugin merges them to once per city and card (about
      67 times), and the interface ends up with the same data.
    FastStepInsert: for every line inserted, the original copies all the lines behind it several times; the plugin only
      moves them. The list has the same content in the same order.
    FastFindUpdateChange: looking up a building's yield bonus, the original fetches the player and the building table again
      for almost every entry; the plugin fetches them once for the whole list and finds the same entry.
    FastResourceYields: to count how many resource types a city has improved, the original walks the city's plots once per
      resource type; the plugin walks them once, with the same result. Only matters with a bonus that gives yields per
      improved resource type.
    FastEntertainmentAmenities: for amenities from entertainment, the plugin asks whether the city has a building before
      looking up the building's data, with the same result.
  Civ6Perf_Terrain (Global plugin, version 0.1.0)
    before terrain is generated for a loaded save or a new game, the original scans every plot of the map for every small
      piece of terrain; the plugin looks only at the plots nearby and picks the same plots in the same order.
  Each part can be switched off in its ini (in Binaries\Win64\Plugins\GameCore\: Civ6Perf_GameCore.ini, Civ6Perf_Yields.ini; in Plugins\Global\:
  Civ6Perf_SyncFix.ini, Civ6Perf_SaveList.ini, Civ6Perf_ModQuery.ini, Civ6Perf_Terrain.ini). Logs: the .log file named like the plugin in the Logs
  folder; the load status is also in Logs\Civ6DllLoader_Loader.log. If another plugin already hooks the same code, that part
  steps back and the log says so. The inis of the first two are also unchanged from 0.1.1 (their header names the mod as it was called then).
  The Civ6DllMods base plugin (https://github.com/Civ6DllCommunity/Civ6DllMods) is not in this mod for now.

Contents:
  Civ6Performance_LuaFix.lua, CityBannerManager_Civ6PerfPolicy.lua, ToolTipLoader_Civ6PerfPolicy.lua,
  ToolTipLoader_Civ6PerfMapTacks.lua, SQL\, UI\FrontEnd\LoadSaveMenu_Shared.lua
                                 byte-identical to the Compatible edition (HD Lua fix, city banners, policy cards, map tacks, loading indexes, Load screen)
  Binaries\Win64\Plugins\GameCore\Civ6Perf_GameCore.dll, .ini   this mod's GameCore plugin and its settings, loaded per game
  Binaries\Win64\Plugins\GameCore\Civ6Perf_Yields.dll, .ini     this mod's GameCore plugin (yield calculation) and its settings, loaded per game
  Binaries\Win64\Plugins\Global\Civ6Perf_SyncFix.dll, .ini      this mod's Global plugin (sync table fix) and its settings, loaded at game start
  Binaries\Win64\Plugins\Global\Civ6Perf_SaveList.dll, .ini     this mod's Global plugin (save list) and its settings, loaded at game start
  Binaries\Win64\Plugins\Global\Civ6Perf_ModQuery.dll, .ini     this mod's Global plugin (main menu and Mods page) and its settings, loaded at game start
  Binaries\Win64\Plugins\Global\Civ6Perf_Terrain.dll, .ini     this mod's Global plugin (plot scan before terrain generation) and its settings, loaded at game start
  Binaries\Win64\GameCore_XP2_Shell_FinalRelease.dll, Civ6DllLoader.runtime.dll
                                 shell and loader of Civ6DllLoader 1.5.5, included unchanged (see THIRD_PARTY_Civ6DllLoader.txt)
  Data\Civ6PerformancePlugins_Config.sql   while the loader is not installed, makes the game load that shell, which installs it
  Data\Civ6PerformancePlugins_InGame.txt    marker file (keeps this mod active when a game starts, so the sql above runs; changes nothing in the game)
The automatic install is logged in Logs\Civ6DllLoader_Shell.log.
Current game build only (Steam 1.0.12.74); on a mismatch the plugins stay inactive and the log says why. Multiplayer is untested;
everyone in a game should use the same mods.
Uninstall: saves do not depend on it (AffectsSavedGames=0); disable or delete it at any time, then restart the game.
0.5.0 does not change game results.
Details, measurement report (REPORT.md) and source: https://github.com/bingyang1132/civ6-performance
Thanks to the contributors of Civ6DllMods (https://github.com/Civ6DllCommunity/Civ6DllMods; the base plugin is temporarily removed; the great-work skip
was done first there) and the author of Civ6DllLoader (https://github.com/sociometry/Civ6DllLoader).
Thanks to 利牙菠萝 for sponsoring this work.
Thanks to Claude for its help. This credit is for the work itself and is not an endorsement of any company.

License: MIT (LICENSE.txt) for this mod's own files, except the two Civ6DllLoader files (THIRD_PARTY_Civ6DllLoader.txt).
UI/FrontEnd/LoadSaveMenu_Shared.lua is a modified copy of a game file
(original copyright Firaxis Games), for use as a Civilization VI mod only.
许可：本模组自己的文件为 MIT（LICENSE.txt）；两个 Civ6DllLoader 文件（见 THIRD_PARTY_Civ6DllLoader.txt）除外。UI/FrontEnd/LoadSaveMenu_Shared.lua 是游戏文件的修改版（原版权属于 Firaxis Games），只能用于《文明6》模组。
