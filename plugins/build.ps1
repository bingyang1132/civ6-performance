# Builds the two plugins of "Civ6 Performance - Optional Plugins" from the sources in this folder:
#   Civ6PerformancePlugins\Binaries\Win64\Plugins\GameCore\Civ6Perf_GameCore.dll   (GameCore plugin)
#   Civ6PerformancePlugins\Binaries\Win64\Plugins\Global\Civ6Perf_SyncFix.dll      (Global plugin)
# Needs Visual Studio 2022 Build Tools (x64 C++) and HookAPI.h from the SDK folder of the Civ6DllLoader
# 1.5.5 release (https://github.com/sociometry/Civ6DllLoader). HookAPI.h is not part of this repository.
#
#   .\build.ps1 -Sdk <folder containing HookAPI.h> [-Out <folder>] [-VcVars <vcvars64.bat>]
#
# /Brepro: the same sources, the same HookAPI.h and the same compiler give byte-identical DLLs, so a
# build can be compared with the released files (SHA256SUMS.txt in the mod folder).
param(
    [Parameter(Mandatory = $true)][string]$Sdk,
    [string]$Out = (Join-Path $PSScriptRoot 'Civ6PerformancePlugins\Binaries\Win64\Plugins'),
    [string]$VcVars = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
)
$ErrorActionPreference = 'Stop'
$hdr = Join-Path $Sdk 'HookAPI.h'
if (-not (Test-Path $hdr)) { throw "HookAPI.h not found in $Sdk" }
$want = 'e1c74f2e8800b07c107e499a3d6ce1c6ed8f7fd94d319995619b354b016ae8f5'
$got = (Get-FileHash $hdr -Algorithm SHA256).Hash.ToLower()
if ($got -ne $want) { Write-Warning "HookAPI.h sha256 $got differs from the Civ6DllLoader 1.5.5 header the release was built with ($want)" }
if (-not (Test-Path $VcVars)) { throw "vcvars64.bat not found: $VcVars (pass -VcVars)" }
$obj = Join-Path ([IO.Path]::GetTempPath()) ('civ6perf_plugins_' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $obj | Out-Null
$plugins = @(
    @{ Name = 'Civ6Perf_GameCore'; Dir = 'GameCore'; Kind = 'CIV6_PLUGIN_GAMECORE'; Sub = 'GameCore' },
    @{ Name = 'Civ6Perf_SyncFix';  Dir = 'SyncFix';  Kind = 'CIV6_PLUGIN_GLOBAL';   Sub = 'Global' }
)
try {
    foreach ($p in $plugins) {
        $src = Join-Path $PSScriptRoot "$($p.Dir)\src"
        $o = Join-Path $obj $p.Dir
        New-Item -ItemType Directory -Force $o | Out-Null
        $dstDir = Join-Path $Out $p.Sub
        New-Item -ItemType Directory -Force $dstDir | Out-Null
        $dll = Join-Path $dstDir "$($p.Name).dll"
        $cmd = "`"$VcVars`" >nul 2>&1 && rc /nologo /fo `"$o\version.res`" `"$src\version.rc`" && " +
               "cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /LD /utf-8 /Brepro /DNDEBUG /DWIN32_LEAN_AND_MEAN /D$($p.Kind) " +
               "/I`"$Sdk`" /I`"$src`" /Fo`"$o\\`" /Fe`"$dll`" `"$src\$($p.Name).cpp`" `"$o\version.res`" " +
               "/link /NOLOGO /OPT:REF /OPT:ICF /BREPRO /IMPLIB:`"$o\$($p.Name).lib`" /PDB:NONE"
        cmd /c $cmd | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "build failed: $($p.Name)" }
        "{0}  {1}" -f (Get-FileHash $dll -Algorithm SHA256).Hash.ToLower(), $dll
    }
} finally {
    Remove-Item -Recurse -Force $obj -ErrorAction SilentlyContinue
}
