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
自动安装没成功时（比如游戏目录不可写，开局后没有提示重启），按 https://github.com/bingyang1132/civ6-performance 上的手动步骤装：
从 https://github.com/sociometry/Civ6DllLoader/releases 下载 Civ6DllLoader-1.5.5.zip，把其中的 Binaries\Win64\Civ6DllLoader.runtime.dll
复制到游戏的 Base\Binaries\Win64Steam\ 文件夹，改名为 winmm.dll；那里如果有旧版加载器的 version.dll，删掉。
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
If the automatic install does not work (for example the game folder is not writable, and no restart prompt appears),
install it by hand as described on https://github.com/bingyang1132/civ6-performance: download Civ6DllLoader-1.5.5.zip from https://github.com/sociometry/Civ6DllLoader/releases,
copy its Binaries\Win64\Civ6DllLoader.runtime.dll into the game's Base\Binaries\Win64Steam\ folder and rename it to
winmm.dll; if a version.dll from an old loader version is there, delete it.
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
