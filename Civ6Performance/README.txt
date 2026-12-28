文明6性能优化（兼容版） / Civ6 Performance (Compatible)   0.5.0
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
  4. 换政策卡时只重新计算有变化的卡，城市横幅整批只刷新一次（21 座城：约 1.6 秒 → 约 0.05 秒）。
     切换政体时的卡顿要用完整版才能解决。
  5. 装有地图钉模组 Detailed Map Tacks 时，先挑出它需要的那几十条加成，再交给它自己的代码计算：读档后和每次轮到玩家时
     约 10 秒 → 不到 0.2 秒，图钉显示的产出不变。没有装它，或它更新后对不上时，什么都不做。
这是兼容版：不带 DLL，不需要加载器，不改变游戏结果，可以和替换游戏核心的 DLL 模组同时使用。
“文明6性能优化（完整版）”已经包含本模组的全部内容，另带七项插件优化和加载器 Civ6DllLoader（自动安装），快得多，
同样不改变游戏结果。只需要一个，优先用完整版；两个都启用也可以，重复的部分只加载一次，效果和只用完整版相同。
如果完整版遇到兼容性问题（例如崩溃，或导致其他模组失效），停用完整版，只用兼容版（本模组）。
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
  4. When you change policy cards, only the cards that changed are recomputed, and the city banners are redrawn once
     per batch (21 cities: about 1.6 s -> about 0.05 s). The freeze when you switch government needs the full edition.
  5. With the Detailed Map Tacks mod: the few dozen modifiers it needs are picked out first, then its own code runs on
     them alone. After loading and at each of your turns: about 10 s -> under 0.2 s, same yields on the tacks. Does
     nothing without that mod, or when an update of it no longer matches.
This is the Compatible edition: no DLL, no loader needed, game results unchanged, works together with DLL mods that
replace the GameCore. "Civ6 Performance (Full)" contains everything in this mod plus seven plugin speed-ups and the loader
Civ6DllLoader (installed automatically); it is much faster and does not change game results either. You only
need one; prefer the Full edition. Enabling both is fine: the shared part loads only once, with the same effect as the
Full edition alone. If the Full edition causes compatibility problems (for example a crash, or another mod stops
working), disable it and use the Compatible edition (this mod) alone.
Uninstall: saves do not depend on it (AffectsSavedGames=0); disable or delete it at any time.
Details, measurements and source: https://github.com/bingyang1132/civ6-performance

License: MIT (LICENSE.txt). UI/FrontEnd/LoadSaveMenu_Shared.lua is a modified copy of a game file (original copyright
Firaxis Games), for use as a Civilization VI mod only.
