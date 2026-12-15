文明6性能优化 / Civ6 Performance   0.1.1
=====================================================================

中文
----
安装：把这个 Civ6Performance 文件夹放进
  文档\My Games\Sid Meier's Civilization VI\Mods\
然后在游戏的“额外内容”里启用，并完全退出游戏再启动一次（读档页的改动在启动时加载）。
从创意工坊订阅的不用做这一步，启用即可。

作用：
  1. 开新局和读档时加载更快（模组应用期间临时建数据库索引，结束时删除，不改任何游戏数据）。
  2. 读档/存档页点选存档不再卡顿；存档列出已卸载模组时允许点“加载”（原版没有反应）。
  3. 和而不同（Harmony in Diversity）Lua 修复：BinaryCompress 只写真正变化的地块属性位，过回合更快，
     最终地块属性与原函数相同。没有和而不同时什么都不做（Lua.log 里一行 CIV6PERF_LUAFIX ... skipped）。
不需要 DLL 加载器。原生插件优化在另一个模组“文明6性能优化-可选插件”（自带加载器 Civ6DllLoader，订阅即用），两者独立。
卸载：不影响存档（AffectsSavedGames=0），随时可以停用或删除。
说明、实测数据和源码：https://github.com/bingyang1132/civ6-performance

English
-------
Install: put this Civ6Performance folder into
  Documents\My Games\Sid Meier's Civilization VI\Mods\
then enable it in Additional Content and restart the game once (the Load/Save screen part is loaded at startup).
Workshop subscribers only need to enable it.

What it does:
  1. Faster new-game and save loading (temporary database indexes while mods are applied, dropped at the end; no game data
     is changed).
  2. No lag when clicking a save in the Load/Save screens; the Load button now works when a save lists an
     uninstalled mod (it did nothing before).
  3. Harmony in Diversity Lua fix: BinaryCompress writes only the plot-property bits that change (faster turns); final
     plot properties are the same as with the original. Does nothing without Harmony in Diversity (one
     CIV6PERF_LUAFIX ... skipped line in Lua.log).
No DLL loader needed. Native-plugin optimizations are the separate mod "Civ6 Performance - Optional Plugins" (loader Civ6DllLoader
included, just subscribe); the two are independent.
Uninstall: saves do not depend on it (AffectsSavedGames=0); disable or delete it at any time.
Details, measurements and source: https://github.com/bingyang1132/civ6-performance

License: MIT (LICENSE.txt). UI/FrontEnd/LoadSaveMenu_Shared.lua is a modified copy of a game file (original copyright
Firaxis Games), for use as a Civilization VI mod only.
