文明6性能优化（完整版） / Civ6 Performance (Full)   0.2.0
=====================================================================

中文
----
完整版 = 兼容版“文明6性能优化（兼容版）”的全部内容 + Civ6DllMods 基础插件（https://github.com/Civ6DllCommunity/Civ6DllMods）
+ 加载器 Civ6DllLoader 1.5.5（https://github.com/sociometry/Civ6DllLoader，DX11 和 DX12 都支持，经加载器作者同意随附，不用另外安装）。

和兼容版二选一：
  - 完整版快得多，但需要加载器，并且会改变游戏结果（见下面“基础插件”）。
  - 兼容版不需要加载器，不改变游戏结果，可以和替换游戏核心的 DLL 模组同时使用。
  - 不要同时启用两个。优先用完整版（本模组）；如果遇到兼容性问题（例如崩溃，或导致其他模组失效），改用兼容版。
  - 以前两个都订阅的：更新后在“额外内容”里停用兼容版（或退订），只留完整版；想继续用兼容版的，停用本模组。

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

基础插件（Civ6DllMods，https://github.com/Civ6DllCommunity/Civ6DllMods）：
  本模组带着它的两个 DLL，原样、原文件名，按其作者的分发方式随附（模组作者把它放进自己的模组，不需要授权；不单独发布）。
  其他模组也带着基础插件时，加载器只加载版本最高的那一份。
  性能部分：跳过游戏替人类玩家跑的巨作摆放计算（GreatWorkOptimizer）、地块变化时“城市拥有已改良资源”条件
  只检查变化的那一格（CityPlotScan）、同步对象登记表不再沿长链表逐个比较（SyncArchiveIndex，读档和过回合更快）。
  后两项是本模组作者写的，移植进了基础插件；巨作那一项是 Civ6DllMods 先做的。
  基础插件还修复原版的若干缺陷，并为模组作者补充接口。其中的缺陷修复会改变游戏结果：联机时所有人必须用同一版本。
  日志：Logs\Civ6DllLoader_Loader.log（[GreatWorkOptimizer]、[CityPlotScan]、[SyncArchiveIndex] 等行）。

内容：
  Civ6Performance_LuaFix.lua、SQL\、UI\FrontEnd\LoadSaveMenu_Shared.lua
                                 与兼容版逐字节相同（加载索引、读档页、和而不同 Lua 修复）
  Binaries\Win64\Plugins\Global\Civ6BasePlugin_Global.dll       基础插件，游戏启动时加载
  Binaries\Win64\Plugins\GameCore\Civ6BasePlugin_GameCore.dll   基础插件，每局加载（见 THIRD_PARTY_Civ6DllMods.txt）
  Binaries\Win64\GameCore_XP2_Shell_FinalRelease.dll、Civ6DllLoader.runtime.dll
                                 Civ6DllLoader 1.5.5 的薄壳和加载器本体，原样随附（见 THIRD_PARTY_Civ6DllLoader.txt）
  Data\Civ6PerformancePlugins_Config.sql   还没装加载器时让游戏加载上面的薄壳，由它装好加载器
  Data\Civ6PerformancePlugins_InGame.txt    空标记文件（让游戏开局时带上本模组，上面的 sql 才会执行；不改任何游戏内容）
自动安装的过程记在 Logs\Civ6DllLoader_Shell.log。
只支持当前游戏版本（Steam 1.0.12.74）；版本不符时插件不生效并在日志里写明原因。联机没有测试过。
卸载：存档不依赖本模组（AffectsSavedGames=0），随时可以停用或删除，之后重启游戏。基础插件的缺陷修复会改变游戏结果，
同一个存档开不开本模组，之后的进程可能不同。
说明、实测报告和源码：https://github.com/bingyang1132/civ6-performance（实测报告：REPORT.md）
感谢 Civ6DllMods 的贡献者（https://github.com/Civ6DllCommunity/Civ6DllMods）和 Civ6DllLoader 的作者（https://github.com/sociometry/Civ6DllLoader）。
感谢 利牙菠萝 的赞助。本模组在 Claude（Anthropic 的 AI）的帮助下完成。

English
-------
Full edition = everything in the Compatible edition "Civ6 Performance (Compatible)" + the Civ6DllMods base plugin (https://github.com/Civ6DllCommunity/Civ6DllMods)
+ the loader Civ6DllLoader 1.5.5 (https://github.com/sociometry/Civ6DllLoader; DX11 and DX12; included with its author's permission,
nothing else to install).

Use either the full or the Compatible edition:
  - The full edition is much faster, but needs the loader and changes game results (see "Base plugin" below).
  - The Compatible edition needs no loader, keeps game results unchanged and works together with DLL mods that replace
    the GameCore.
  - Do not enable both. Prefer the Full edition (this mod); if it causes compatibility problems (for example a crash,
    or another mod stops working), use the Compatible edition instead.
  - Subscribed to both before? After the update, disable (or unsubscribe from) the Compatible edition in Additional
    Content and keep the full edition; to stay with the Compatible edition, disable this mod instead.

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

Base plugin (Civ6DllMods, https://github.com/Civ6DllCommunity/Civ6DllMods):
  This mod carries its two DLLs, unchanged and under their original names, the way its authors distribute it (mod
  authors put it into their own mods, no permission needed; it is not released on its own). If other mods carry the
  base plugin too, the loader loads only the highest version.
  Performance: skips the great-work placement the game computes for human players (GreatWorkOptimizer); "city has an
  improved resource" requirements test only the plot that changed (CityPlotScan); the sync object table no longer
  compares along a long chain (SyncArchiveIndex: faster save loading and turns). The last two were written by this mod's
  author and ported into the base plugin; the great-work skip was done first by Civ6DllMods.
  The base plugin also fixes several base-game bugs and adds interfaces for mod authors. Its bug fixes change game results: everyone in a multiplayer game must
  use the same version.
  Log: Logs\Civ6DllLoader_Loader.log ([GreatWorkOptimizer], [CityPlotScan], [SyncArchiveIndex] and other lines).

Contents:
  Civ6Performance_LuaFix.lua, SQL\, UI\FrontEnd\LoadSaveMenu_Shared.lua
                                 byte-identical to the Compatible edition (loading indexes, Load screen, HD Lua fix)
  Binaries\Win64\Plugins\Global\Civ6BasePlugin_Global.dll       base plugin, loaded at game start
  Binaries\Win64\Plugins\GameCore\Civ6BasePlugin_GameCore.dll   base plugin, loaded per game (see THIRD_PARTY_Civ6DllMods.txt)
  Binaries\Win64\GameCore_XP2_Shell_FinalRelease.dll, Civ6DllLoader.runtime.dll
                                 shell and loader of Civ6DllLoader 1.5.5, included unchanged (see THIRD_PARTY_Civ6DllLoader.txt)
  Data\Civ6PerformancePlugins_Config.sql   while the loader is not installed, makes the game load that shell, which installs it
  Data\Civ6PerformancePlugins_InGame.txt    marker file (keeps this mod active when a game starts, so the sql above runs; changes nothing in the game)
The automatic install is logged in Logs\Civ6DllLoader_Shell.log.
Current game build only (Steam 1.0.12.74); on a mismatch the plugins stay inactive and the log says why. Multiplayer is untested.
Uninstall: saves do not depend on it (AffectsSavedGames=0); disable or delete it at any time, then restart the game. The
base plugin's bug fixes change game results, so the same save may play out differently with and without this mod.
Details, measurement report (REPORT.md) and source: https://github.com/bingyang1132/civ6-performance
Thanks to the contributors of Civ6DllMods (https://github.com/Civ6DllCommunity/Civ6DllMods) and the author of Civ6DllLoader (https://github.com/sociometry/Civ6DllLoader).
Thanks to 利牙菠萝 for sponsoring this work. Made with the help of Claude (Anthropic's AI).

License: MIT (LICENSE.txt) for this mod's own files, except the two Civ6DllLoader files (THIRD_PARTY_Civ6DllLoader.txt) and the two
Civ6DllMods base plugin files (THIRD_PARTY_Civ6DllMods.txt). UI/FrontEnd/LoadSaveMenu_Shared.lua is a modified copy of a game file
(original copyright Firaxis Games), for use as a Civilization VI mod only.
许可：本模组自己的文件为 MIT（LICENSE.txt）；两个 Civ6DllLoader 文件（见 THIRD_PARTY_Civ6DllLoader.txt）和两个 Civ6DllMods 基础插件文件
（见 THIRD_PARTY_Civ6DllMods.txt）除外。UI/FrontEnd/LoadSaveMenu_Shared.lua 是游戏文件的修改版（原版权属于 Firaxis Games），只能用于《文明6》模组。
