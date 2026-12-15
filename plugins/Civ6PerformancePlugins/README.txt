文明6性能优化-可选插件 / Civ6 Performance - Optional Plugins   0.1.0（预发布 / pre-release）
=====================================================================

中文
----
需要 Civ6DllLoader 1.5.5（https://github.com/sociometry/Civ6DllLoader，DX11 和 DX12 都支持），按它的发布页安装（游戏 exe 目录里的 winmm.dll）。
没有加载器时本模组什么都不做。

安装：把这个 Civ6PerformancePlugins 文件夹放进
  文档\My Games\Sid Meier's Civilization VI\Mods\
然后在游戏的“额外内容”里启用，并完全退出游戏再启动。从创意工坊订阅的只需启用。

内容：
  Binaries\Win64\Plugins\GameCore\Civ6Perf_GameCore.dll + .ini   每局加载
    SkipHumanGreatWorks          跳过游戏替人类玩家跑的巨作收藏分析（结果对人类从不执行）
    FastPlotChangedRequirement   地块变化时“城市拥有已改良资源”条件只检查变化的那一格
  Binaries\Win64\Plugins\Global\Civ6Perf_SyncFix.dll + .ini      游戏启动时加载
    同步表修复：修改器登记/注销不再沿长链表逐个比较（读档、回合处理更快）
每一项都可以在对应 ini 里关闭。日志：Logs\Civ6Perf_GameCore.log、Logs\Civ6Perf_SyncFix.log、Civ6DllLoader_Loader.log。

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
Requires Civ6DllLoader 1.5.5 (https://github.com/sociometry/Civ6DllLoader; DX11 and DX12), installed as its release page says (winmm.dll in the
game's exe folder). Without the loader this mod does nothing.

Install: put this Civ6PerformancePlugins folder into
  Documents\My Games\Sid Meier's Civilization VI\Mods\
then enable it in Additional Content and restart the game. Workshop subscribers only need to enable it.

Contents:
  Binaries\Win64\Plugins\GameCore\Civ6Perf_GameCore.dll + .ini   loaded per game
    SkipHumanGreatWorks          skips the great-work collection analysis the game runs for human players (never applied)
    FastPlotChangedRequirement   "city has improved resource" requirements test only the changed plot
  Binaries\Win64\Plugins\Global\Civ6Perf_SyncFix.dll + .ini      loaded at game start
    sync table fix: modifier register/unregister no longer compare along a long chain (faster loading and turns)
Each part can be switched off in its ini. Logs: Logs\Civ6Perf_GameCore.log, Logs\Civ6Perf_SyncFix.log,
Civ6DllLoader_Loader.log.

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

License: MIT (LICENSE.txt).
