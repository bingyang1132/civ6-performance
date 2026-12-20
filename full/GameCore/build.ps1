# Builds Civ6Perf_GameCore.dll 0.2.2, the GameCore plugin of "Civ6 Performance (Full)" 0.2.2
# (SkipHumanGreatWorks only), from src\ in this folder; with -Test also builds and runs the offline test in test\
# (fake loader and fake memory image, no game code; it reads the shipped ini from
# ..\Civ6PerformancePlugins\Binaries\Win64\Plugins\GameCore\Civ6Perf_GameCore.ini).
# Needs Visual Studio 2022 Build Tools (x64 C++) and HookAPI.h from the SDK folder of the Civ6DllLoader
# 1.5.5 release (https://github.com/sociometry/Civ6DllLoader). HookAPI.h is not part of this repository.
#
#   .\build.ps1 -Sdk <folder containing HookAPI.h> [-Out <folder>] [-VcVars <vcvars64.bat>] [-Test]
#
# /Brepro and a PDB named by file name only (LINK=/PDBALTPATH:%_PDB%): the same sources, the same HookAPI.h and the
# same compiler give a byte-identical DLL, so a build can be compared with the released file
# (sha256 3b1d2805f8791b41867ea66ef4c4340a521747a7c63e66bd11377dedd113f8af). The PDB is written next to the DLL; it is not shipped with the mod.
param(
    [Parameter(Mandatory = $true)][string]$Sdk,
    [string]$Out = (Join-Path $PSScriptRoot 'bin'),
    [string]$VcVars = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat",
    [switch]$Test
)
$ErrorActionPreference = 'Stop'
$hdr = Join-Path $Sdk 'HookAPI.h'
if (-not (Test-Path $hdr)) { throw "HookAPI.h not found in $Sdk" }
$want = 'e1c74f2e8800b07c107e499a3d6ce1c6ed8f7fd94d319995619b354b016ae8f5'
$got = (Get-FileHash $hdr -Algorithm SHA256).Hash.ToLower()
if ($got -ne $want) { Write-Warning "HookAPI.h sha256 $got differs from the Civ6DllLoader 1.5.5 header the release was built with ($want)" }
if (-not (Test-Path $VcVars)) { throw "vcvars64.bat not found: $VcVars (pass -VcVars)" }
$name = 'Civ6Perf_GameCore'
$src = Join-Path $PSScriptRoot 'src'
$obj = Join-Path ([IO.Path]::GetTempPath()) ('civ6perf_gamecore_' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $obj | Out-Null
New-Item -ItemType Directory -Force $Out | Out-Null
$oldLink = $env:LINK
try {
    if ($Test) {
        # the test finds the shipped ini at <exe folder>\..\..\Civ6PerformancePlugins\...: run it from a temporary copy of that layout
        $t = Join-Path $obj 't'
        $tdir = Join-Path $t 'GameCore\test'
        $idir = Join-Path $t 'Civ6PerformancePlugins\Binaries\Win64\Plugins\GameCore'
        New-Item -ItemType Directory -Force $tdir, $idir | Out-Null
        Copy-Item (Join-Path $PSScriptRoot '..\Civ6PerformancePlugins\Binaries\Win64\Plugins\GameCore\Civ6Perf_GameCore.ini') $idir
        $exe = Join-Path $tdir 'test_gamecore.exe'
        $env:LINK = $null
        $cmd = "`"$VcVars`" >nul 2>&1 && cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /utf-8 /DWIN32_LEAN_AND_MEAN " +
               "/DCIV6_PLUGIN_GAMECORE /I`"$Sdk`" /I`"$src`" /Fo`"$obj\\`" /Fe`"$exe`" `"$PSScriptRoot\test\test_gamecore.cpp`""
        cmd /c $cmd | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "test build failed" }
        & $exe | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "offline test FAILED (exit $LASTEXITCODE)" }
    }
    $dll = Join-Path $Out "$name.dll"
    $pdb = Join-Path $Out "$name.pdb"
    $env:LINK = '/PDBALTPATH:%_PDB%'   # the linker expands %_PDB% itself: the DLL names its PDB by file name only
    $cmd = "`"$VcVars`" >nul 2>&1 && rc /nologo /fo `"$obj\version.res`" `"$src\version.rc`" && " +
           "cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /LD /utf-8 /Brepro /Zi /DNDEBUG /DWIN32_LEAN_AND_MEAN " +
           "/DCIV6_PLUGIN_GAMECORE /I`"$Sdk`" /I`"$src`" /Fo`"$obj\\`" /Fd`"$obj\vc.pdb`" /Fe`"$dll`" `"$src\$name.cpp`" " +
           "`"$obj\version.res`" /link /NOLOGO /DEBUG /INCREMENTAL:NO /OPT:REF /OPT:ICF /BREPRO " +
           "/IMPLIB:`"$obj\$name.lib`" /PDB:`"$pdb`""
    cmd /c $cmd | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "build failed: $name" }
    "{0}  {1}" -f (Get-FileHash $dll -Algorithm SHA256).Hash.ToLower(), $dll
} finally {
    $env:LINK = $oldLink
    Remove-Item -Recurse -Force $obj -ErrorAction SilentlyContinue
}
