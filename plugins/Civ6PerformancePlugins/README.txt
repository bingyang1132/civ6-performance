文明6性能优化-可选插件 / Civ6 Performance - Optional Plugins   0.1.1
=====================================================================

中文
----
自带加载器 Civ6DllLoader 1.5.5（https://github.com/sociometry/Civ6DllLoader，DX11 和 DX12 都支持），经加载器作者同意随附，
不用另外安装。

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
  3. 停用其他替换游戏核心的模组（c6se 这类老式 DLL 模组，比如“四环上人口”），它们会让自动安装不触发。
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

内容：
  Binaries\Win64\GameCore_XP2_Shell_FinalRelease.dll、Civ6DllLoader.runtime.dll
                                 Civ6DllLoader 1.5.5 的薄壳和加载器本体，原样随附（见 THIRD_PARTY_Civ6DllLoader.txt）
  Data\Civ6PerformancePlugins_Config.sql   还没装加载器时让游戏加载上面的薄壳，由它装好加载器
  Data\Civ6PerformancePlugins_InGame.txt    空标记文件（让游戏开局时带上本模组，上面的 sql 才会执行；不改任何游戏内容）
  Binaries\Win64\Plugins\GameCore\Civ6Perf_GameCore.dll + .ini   每局加载
    SkipHumanGreatWorks          跳过游戏替人类玩家跑的巨作收藏分析（结果对人类从不执行）
    FastPlotChangedRequirement   地块变化时“城市拥有已改良资源”条件只检查变化的那一格
  Binaries\Win64\Plugins\Global\Civ6Perf_SyncFix.dll + .ini      游戏启动时加载
    同步表修复：修改器登记/注销不再沿长链表逐个比较（读档、回合处理更快）
每一项都可以在对应 ini 里关闭。日志：Logs\Civ6Perf_GameCore.log、Logs\Civ6Perf_SyncFix.log、Civ6DllLoader_Loader.log；
自动安装的过程记在 Logs\Civ6DllLoader_Shell.log。

SkipHumanGreatWorks 是前人做过的：Civ6DllMods（https://github.com/sociometry/Civ6DllMods）的 Civ6BasePlugin_GameCore（GreatWorkOptimizer 模块）
早已对人类玩家跳过这项搜索，本插件为没装它的玩家重复。两者都装时，先占到地址的那个生效，本项自动让出并写日志，其他部分照常。
新做的是 FastPlotChangedRequirement 和同步表修复。
只支持当前游戏版本（Steam 1.0.12.74）；版本不符时插件不生效并在日志里写明原因。
联机没有测试过：所有玩家必须使用同样的插件和同样的设置。
卸载：不影响存档（AffectsSavedGames=0），随时可以停用或删除，之后重启游戏。
同一作者的“文明6性能优化”（不需要加载器）是另一个模组，两者独立，可以一起用。
说明、实测报告和源码：https://github.com/bingyang1132/civ6-performance（实测报告：REPORT.md）
感谢 利牙菠萝 的赞助。本模组在 Claude（Anthropic 的 AI）的帮助下完成。

English
-------
The loader, Civ6DllLoader 1.5.5 (https://github.com/sociometry/Civ6DllLoader; DX11 and DX12), is included with its author's
permission; nothing else to install.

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
  3. Disable other mods that replace the GameCore (old-style DLL mods such as c6se mods, e.g. Workable 4th Ring); they stop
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

Contents:
  Binaries\Win64\GameCore_XP2_Shell_FinalRelease.dll, Civ6DllLoader.runtime.dll
                                 shell and loader of Civ6DllLoader 1.5.5, included unchanged (see THIRD_PARTY_Civ6DllLoader.txt)
  Data\Civ6PerformancePlugins_Config.sql   while the loader is not installed, makes the game load that shell, which installs it
  Data\Civ6PerformancePlugins_InGame.txt    marker file (keeps this mod active when a game starts, so the sql above runs; changes nothing in the game)
  Binaries\Win64\Plugins\GameCore\Civ6Perf_GameCore.dll + .ini   loaded per game
    SkipHumanGreatWorks          skips the great-work collection analysis the game runs for human players (never applied)
    FastPlotChangedRequirement   "city has improved resource" requirements test only the changed plot
  Binaries\Win64\Plugins\Global\Civ6Perf_SyncFix.dll + .ini      loaded at game start
    sync table fix: modifier register/unregister no longer compare along a long chain (faster loading and turns)
Each part can be switched off in its ini. Logs: Logs\Civ6Perf_GameCore.log, Logs\Civ6Perf_SyncFix.log,
Civ6DllLoader_Loader.log; the automatic install is logged in Logs\Civ6DllLoader_Shell.log.

SkipHumanGreatWorks was done before: Civ6BasePlugin_GameCore (GreatWorkOptimizer module) of Civ6DllMods (https://github.com/sociometry/Civ6DllMods)
already skips this search for human players; this plugin repeats it for players who don't run Civ6DllMods. With both
installed, whichever hooks the address first works; this feature yields and logs it, and the other parts work as usual.
New are FastPlotChangedRequirement and the sync table fix.
Current game build only (Steam 1.0.12.74); on a mismatch the plugins stay inactive and the log says why.
Multiplayer is untested: every player must run the same plugins with the same settings.
Uninstall: saves do not depend on it (AffectsSavedGames=0); disable or delete it at any time, then restart the game.
"Civ6 Performance" by the same author (no loader needed) is a separate mod; they are independent and can be used together.
Details, measurement report (REPORT.md) and source: https://github.com/bingyang1132/civ6-performance
Thanks to 利牙菠萝 for sponsoring this work. Made with the help of Claude (Anthropic's AI).

License: MIT (LICENSE.txt), except the two Civ6DllLoader files (THIRD_PARTY_Civ6DllLoader.txt).
许可：MIT（LICENSE.txt），两个 Civ6DllLoader 文件除外（见 THIRD_PARTY_Civ6DllLoader.txt）。
