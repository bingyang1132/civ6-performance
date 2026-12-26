# 0.1.x 的两个插件（完整版 0.4.0 随附） / The two plugins of 0.1.x (shipped with the Full edition 0.4.0)

[中文](#中文) | [English](#english)

## 中文

**“文明6性能优化（完整版）” 0.4.0 随附的 Civ6Perf_GameCore 和 Civ6Perf_SyncFix 就是这里的源码编译出来的，和 0.1.1 发布的文件逐字节相同**（组成见
[`full/README.md`](../../full/README.md)）。这里是它们 0.1.1 发布时的源码、离线测试和构建脚本。0.2.0–0.2.2 曾改用
[Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) 基础插件里的同等功能（城市扫图和同步表修复已移植进 Civ6DllMods）；基础插件暂时移除后，0.2.3
把这两个插件原样放回来。文件夹名 `archive/` 保留，免得旧链接失效。

| 0.1.x 插件里的功能 | 基础插件里的同等模块 |
|---|---|
| `Civ6Perf_GameCore.dll`：SkipHumanGreatWorks（跳过替人类跑的巨作搜索；Civ6DllMods 先做的） | GreatWorkOptimizer |
| `Civ6Perf_GameCore.dll`：FastPlotChangedRequirement（城市扫图） | CityPlotScan（移植自本插件） |
| `Civ6Perf_SyncFix.dll`：同步表修复 | SyncArchiveIndex（移植自本插件） |

这两个 DLL 随“文明6性能优化-可选插件” 0.1.1 发布（文件版本 0.1.0），完整版 0.4.0 随附的是同样的文件。

| 目录 | 内容 |
|---|---|
| `GameCore/src/` | `Civ6Perf_GameCore.dll`（游戏核心插件，每局加载）：SkipHumanGreatWorks、FastPlotChangedRequirement |
| `GameCore/test/` | 离线测试：假加载器 + 假内存映像，不运行游戏代码 |
| `GameCore/tools/verify_targets.py` | 按 `src/AggrTargets.h` 逐字节核对 `GameCore_XP2_FinalRelease.dll`（只读）；装了 capstone 时还做反汇编检查 |
| `GameCore/Civ6Perf_GameCore.ini` | 0.1.x 发布时随附的设置文件（各项说明在文件里；完整版 0.4.0 随附同一文件） |
| `SyncFix/src/` | `Civ6Perf_SyncFix.dll`（全局插件，游戏启动时加载）：同步表修复 |
| `SyncFix/test/` | 离线测试：从磁盘只读两个游戏 exe，对真实字节运行插件的检查 |
| `SyncFix/tools/gen_targets.py` | 核对两个游戏 exe 并生成 `src/SyncFixTargets.h`；`--check` 只核对不写 |
| `SyncFix/Civ6Perf_SyncFix.ini` | 0.1.x 发布时随附的设置文件（完整版 0.4.0 随附同一文件） |
| `build.ps1`、`test.ps1` | 构建两个 DLL（输出到 `bin\`）/ 构建并运行两个离线测试 |

### 构建和核对

需要 Visual Studio 2022 Build Tools（x64 C++）和 Civ6DllLoader 1.5.5 发布包 SDK 文件夹里的 `HookAPI.h`
（https://github.com/sociometry/Civ6DllLoader）。**`HookAPI.h` 不在本仓库里**；作者用的文件 sha256 是 `e1c74f2e8800b07c107e499a3d6ce1c6ed8f7fd94d319995619b354b016ae8f5`。

```powershell
.\build.ps1 -Sdk <含 HookAPI.h 的文件夹>             # 输出到 bin\GameCore\、bin\Global\
.\test.ps1  -Sdk <含 HookAPI.h 的文件夹> [-Quick]    # 两个离线测试；-Quick 跳过 SyncFix 12 万条目的那一项
```

编译用 `/Brepro`：同样的源码、同样的 `HookAPI.h`、同样的编译器（作者：MSVC 19.44.35230）得到和 0.1.1 发布时逐字节相同的 DLL：

| 文件 | sha256（0.1.1） |
|---|---|
| `Civ6Perf_GameCore.dll` | `f8ddb7b13b21574280d852b5f7740d3460e3c3e3e473a66dad9857f2862790fd` |
| `Civ6Perf_SyncFix.dll` | `42d46af6fedf246e64edc4ce736a0a67e28f4a8511dd8903adf0642d6dcdbedc` |

两个插件只认游戏版本 Steam 1.0.12.74，挂钩前逐字节核对用到的每个地址，不符就不挂钩。

### 许可

MIT，见 [LICENSE](../../LICENSE)。

---

## English

**The Civ6Perf_GameCore and Civ6Perf_SyncFix DLLs shipped with "Civ6 Performance (Full)" 0.4.0 are built from the source here and are byte-identical to
the files released with 0.1.1** (how the mod is put together: [`full/README.md`](../../full/README.md)). This folder holds their
source, offline tests and build scripts as released with 0.1.1. 0.2.0 to 0.2.2 used the equivalent functions of the
[Civ6DllMods](https://github.com/Civ6DllCommunity/Civ6DllMods) base plugin instead (the city scan and the sync table fix were ported into Civ6DllMods); with the
base plugin temporarily removed, 0.2.3 put these two plugins back unchanged. The folder name `archive/` is kept so
that old links keep working.

| Function in the 0.1.x plugins | Equivalent module in the base plugin |
|---|---|
| `Civ6Perf_GameCore.dll`: SkipHumanGreatWorks (skips the great-work search run for humans; done first by Civ6DllMods) | GreatWorkOptimizer |
| `Civ6Perf_GameCore.dll`: FastPlotChangedRequirement (city scan) | CityPlotScan (ported from this plugin) |
| `Civ6Perf_SyncFix.dll`: sync table fix | SyncArchiveIndex (ported from this plugin) |

Both DLLs were released with "Civ6 Performance - Optional Plugins" 0.1.1 (file version 0.1.0); the Full edition 0.4.0 ships the same files.

| Folder | Contents |
|---|---|
| `GameCore/src/` | `Civ6Perf_GameCore.dll` (GameCore plugin, loaded per game): SkipHumanGreatWorks, FastPlotChangedRequirement |
| `GameCore/test/` | offline test: fake loader and fake memory image, no game code runs |
| `GameCore/tools/verify_targets.py` | checks `GameCore_XP2_FinalRelease.dll` byte by byte against `src/AggrTargets.h` (read only); disassembly checks when capstone is installed |
| `GameCore/Civ6Perf_GameCore.ini` | the settings file shipped with 0.1.x (every option is explained in it; the Full edition 0.4.0 ships the same file) |
| `SyncFix/src/` | `Civ6Perf_SyncFix.dll` (Global plugin, loaded at game start): sync table fix |
| `SyncFix/test/` | offline test: reads both game executables from disk (read only) and runs the plugin's checks on the real bytes |
| `SyncFix/tools/gen_targets.py` | checks both game executables and writes `src/SyncFixTargets.h`; `--check` only checks |
| `SyncFix/Civ6Perf_SyncFix.ini` | the settings file shipped with 0.1.x (the Full edition 0.4.0 ships the same file) |
| `build.ps1`, `test.ps1` | build both DLLs (output in `bin\`) / build and run both offline tests |

### Build and compare

Needs Visual Studio 2022 Build Tools (x64 C++) and `HookAPI.h` from the SDK folder of the Civ6DllLoader 1.5.5 release
(https://github.com/sociometry/Civ6DllLoader). **`HookAPI.h` is not part of this repository**; the author's copy has sha256 `e1c74f2e8800b07c107e499a3d6ce1c6ed8f7fd94d319995619b354b016ae8f5`.

```powershell
.\build.ps1 -Sdk <folder with HookAPI.h>             # output: bin\GameCore\, bin\Global\
.\test.ps1  -Sdk <folder with HookAPI.h> [-Quick]    # both offline tests; -Quick skips the 120,000-entry SyncFix test
```

Built with `/Brepro`: the same sources, the same `HookAPI.h` and the same compiler (author: MSVC 19.44.35230) give DLLs
byte-identical to the 0.1.1 release:

| File | sha256 (0.1.1) |
|---|---|
| `Civ6Perf_GameCore.dll` | `f8ddb7b13b21574280d852b5f7740d3460e3c3e3e473a66dad9857f2862790fd` |
| `Civ6Perf_SyncFix.dll` | `42d46af6fedf246e64edc4ce736a0a67e28f4a8511dd8903adf0642d6dcdbedc` |

Both plugins accept only the game build Steam 1.0.12.74 and check the bytes at every address they use before hooking;
on a mismatch nothing is hooked.

### License

MIT, see [LICENSE](../../LICENSE).
