# 文明6性能优化-可选插件 / Civ6 Performance - Optional Plugins 0.1.1：源码 / source

[中文](#中文) | [English](#english)

## 中文

这里是第二个条目 **文明6性能优化-可选插件** 的两个 Civ6DllLoader 插件的源码、离线测试和地址核对脚本。玩家说明（安装、兼容、
实测数据）见仓库根目录的 [README.md](../README.md)。

| 目录 | 内容 |
|---|---|
| `Civ6PerformancePlugins/` | 发布的模组文件夹（和创意工坊、压缩包里的一样）：modinfo、两个插件 DLL、两个 ini、`SHA256SUMS.txt`；另有随附的 Civ6DllLoader 1.5.5 薄壳和加载器本体（`Binaries/Win64/`，原样，经加载器作者同意，不在本仓库的 MIT 许可内，见 `THIRD_PARTY_Civ6DllLoader.txt`）和首次安装用的 `Data/Civ6PerformancePlugins_Config.sql` |
| `GameCore/src/` | `Civ6Perf_GameCore.dll`（GameCore 插件，每局加载）：SkipHumanGreatWorks、FastPlotChangedRequirement |
| `GameCore/test/` | 离线测试：假加载器 + 假内存映像，不运行游戏代码 |
| `GameCore/tools/verify_targets.py` | 按 `src/AggrTargets.h` 逐字节核对 `GameCore_XP2_FinalRelease.dll`（只读）；装了 capstone 时还做反汇编检查 |
| `SyncFix/src/` | `Civ6Perf_SyncFix.dll`（全局插件，游戏启动时加载）：同步表修复 |
| `SyncFix/test/` | 离线测试：从磁盘只读两个游戏 exe，对真实字节运行插件的检查 |
| `SyncFix/tools/gen_targets.py` | 核对两个游戏 exe 并生成 `src/SyncFixTargets.h`；`--check` 只核对不写 |
| `build.ps1`、`test.ps1` | 构建两个 DLL / 构建并运行两个离线测试 |

### 构建

需要 Visual Studio 2022 Build Tools（x64 C++）和 Civ6DllLoader 1.5.5 发布包 SDK 文件夹里的 `HookAPI.h`
（https://github.com/sociometry/Civ6DllLoader）。**`HookAPI.h` 不在本仓库里**，请从加载器的发布包取得；作者用的文件 sha256 是
`e1c74f2e8800b07c107e499a3d6ce1c6ed8f7fd94d319995619b354b016ae8f5`。

```powershell
.\build.ps1 -Sdk <含 HookAPI.h 的文件夹>             # 输出到 Civ6PerformancePlugins\Binaries\Win64\Plugins\
.\test.ps1  -Sdk <含 HookAPI.h 的文件夹> [-Quick]    # 两个离线测试；-Quick 跳过 SyncFix 12 万条目的那一项
python GameCore\tools\verify_targets.py --dll "<游戏目录>\DLC\Expansion2\Binaries\Win64\GameCore_XP2_FinalRelease.dll"
python SyncFix\tools\gen_targets.py --game "<游戏目录>\Base\Binaries\Win64Steam" --check
```

编译用 `/Brepro`：同样的源码、同样的 `HookAPI.h`、同样的编译器（作者：MSVC 19.44.35230）得到逐字节相同的 DLL，
可以和 `Civ6PerformancePlugins/SHA256SUMS.txt` 对照。也可以设置环境变量 `CIV6_GAME_DIR`（游戏安装目录），两个脚本和 SyncFix 测试都会用它，省去 `--dll`/`--game`。

### 设计要点

- 两个插件都只认当前游戏版本（Steam 1.0.12.74）。挂钩前逐字节核对要用到的每个函数入口、调用点和相对跳转目标；
  有任何不符就不挂钩，日志写明原因。
- Civ6DllLoader 1.5.5 每个地址只允许一个插件挂钩。SkipHumanGreatWorks 挂钩的 `AI::CultureAi_GreatWorks::Execute`
  也被 Civ6DllMods（https://github.com/sociometry/Civ6DllMods）的 Civ6BasePlugin_GameCore（GreatWorkOptimizer 模块）挂钩；它先占了地址时，
  本项让出并写日志，其他功能不受影响。跳过人类巨作搜索是 Civ6DllMods 先做的，本插件为没装它的玩家重复；
  FastPlotChangedRequirement 和同步表修复是新做的。实测数字和条件见根目录的 [REPORT.md](../REPORT.md)。
- FastPlotChangedRequirement 只改 `OnPlotChanged` 里的一个调用点：原来对每个条件都全图扫描，现在只用游戏自己的判断
  检查变化的那一格。`VerifyPlotChanged=N` 让前 N 次同时运行原来的扫描并比较。
- 同步表修复给游戏的修改器同步表加一个侧索引，登记/注销不再沿长链表逐个比较；表本身的内容、顺序和原版相同。
  `Verify=N` 用原版方式核对前 N 次，`Audit=1` 每批开始时整表核对一次，不一致就关闭快速路径。
- 只依赖 KERNEL32；导出 `Civ6PluginKind`、`OnLoad`、`OnUnload`；版本资源 id 为 1（加载器要求）。

### 许可

MIT，见 [LICENSE](../LICENSE)。

---

## English

Source, offline tests and address-check scripts of the two Civ6DllLoader plugins of the second item,
**Civ6 Performance - Optional Plugins**. Player documentation (install, compatibility, measurements) is in the root [README.md](../README.md).

| Folder | Contents |
|---|---|
| `Civ6PerformancePlugins/` | the released mod folder (same as on the Workshop and in the zip): modinfo, both plugin DLLs, both ini files, `SHA256SUMS.txt`; plus the bundled shell and loader of Civ6DllLoader 1.5.5 (`Binaries/Win64/`, unchanged, with the loader author's permission, not covered by this repository's MIT license, see `THIRD_PARTY_Civ6DllLoader.txt`) and `Data/Civ6PerformancePlugins_Config.sql` for the first-time install |
| `GameCore/src/` | `Civ6Perf_GameCore.dll` (GameCore plugin, loaded per game): SkipHumanGreatWorks, FastPlotChangedRequirement |
| `GameCore/test/` | offline test: fake loader and fake memory image, no game code runs |
| `GameCore/tools/verify_targets.py` | checks `GameCore_XP2_FinalRelease.dll` byte by byte against `src/AggrTargets.h` (read only); disassembly checks when capstone is installed |
| `SyncFix/src/` | `Civ6Perf_SyncFix.dll` (Global plugin, loaded at game start): sync table fix |
| `SyncFix/test/` | offline test: reads both game executables from disk (read only) and runs the plugin's checks on the real bytes |
| `SyncFix/tools/gen_targets.py` | checks both game executables and writes `src/SyncFixTargets.h`; `--check` only checks |
| `build.ps1`, `test.ps1` | build both DLLs / build and run both offline tests |

### Build

Needs Visual Studio 2022 Build Tools (x64 C++) and `HookAPI.h` from the SDK folder of the Civ6DllLoader 1.5.5 release
(https://github.com/sociometry/Civ6DllLoader). **`HookAPI.h` is not part of this repository**; get it from the loader's release. The author's copy has
sha256 `e1c74f2e8800b07c107e499a3d6ce1c6ed8f7fd94d319995619b354b016ae8f5`.

```powershell
.\build.ps1 -Sdk <folder with HookAPI.h>             # output: Civ6PerformancePlugins\Binaries\Win64\Plugins\
.\test.ps1  -Sdk <folder with HookAPI.h> [-Quick]    # both offline tests; -Quick skips the 120,000-entry SyncFix test
python GameCore\tools\verify_targets.py --dll "<game folder>\DLC\Expansion2\Binaries\Win64\GameCore_XP2_FinalRelease.dll"
python SyncFix\tools\gen_targets.py --game "<game folder>\Base\Binaries\Win64Steam" --check
```

Built with `/Brepro`: the same sources, the same `HookAPI.h` and the same compiler (author: MSVC 19.44.35230) give
byte-identical DLLs, comparable with `Civ6PerformancePlugins/SHA256SUMS.txt`. Alternatively set the environment variable `CIV6_GAME_DIR`
(the game install folder): both scripts and the SyncFix test use it, so `--dll` / `--game` can be left out.

### Design notes

- Both plugins accept only the current game build (Steam 1.0.12.74). Before hooking they check the bytes of every function
  entry, call site and relative jump target they use; on any mismatch nothing is hooked and the log says why.
- Civ6DllLoader 1.5.5 allows one plugin hook per address. `AI::CultureAi_GreatWorks::Execute`, hooked by
  SkipHumanGreatWorks, is also hooked by Civ6BasePlugin_GameCore (GreatWorkOptimizer module) of Civ6DllMods
  (https://github.com/sociometry/Civ6DllMods). If that plugin holds the address first, this feature yields and logs it; the other features are
  unaffected. Skipping the human great-work search was done first by Civ6DllMods and is repeated here for players who
  don't run it; FastPlotChangedRequirement and the sync table fix are new. Measurements and conditions: the root
  [REPORT.md](../REPORT.md).
- FastPlotChangedRequirement changes one call site in `OnPlotChanged`: instead of every requirement scanning the whole map,
  the game's own test is applied to the changed plot only. `VerifyPlotChanged=N` also runs the original scan for the first
  N calls and compares.
- The sync table fix adds a side index to the game's modifier sync table, so register/unregister no longer compare along a
  long chain; the table's content and order are the same as in vanilla. `Verify=N` checks the first N operations the
  vanilla way, `Audit=1` compares the whole table at the start of every burst; a difference switches the fast path off.
- KERNEL32 is the only import; exports `Civ6PluginKind`, `OnLoad`, `OnUnload`; version resource id 1 (required by the
  loader).

### License

MIT, see [LICENSE](../LICENSE).
