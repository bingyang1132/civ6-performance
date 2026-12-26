# Builds Civ6Perf_Yields.dll (GameCore plugin of "Civ6 Performance (Full)" 0.4.0) from the sources in this folder into bin\.
# Needs Visual Studio 2022 Build Tools (x64 C++) and HookAPI.h from the SDK folder of the Civ6DllLoader
# 1.5.5 release (https://github.com/sociometry/Civ6DllLoader). HookAPI.h is not part of this repository.
#
#   .\build.ps1 -Sdk <folder containing HookAPI.h> [-Out <folder>] [-VcVars <vcvars64.bat>]
#
# Compiled and linked with /Brepro: the same sources, the same HookAPI.h and the same compiler give a byte-identical DLL
# (sha256 in ..\README.md).
param(
    [Parameter(Mandatory = $true)][string]$Sdk,
    [string]$Out = (Join-Path $PSScriptRoot 'bin'),
    [string]$VcVars = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
)
$ErrorActionPreference = 'Stop'
$hdr = Join-Path $Sdk 'HookAPI.h'
if (-not (Test-Path $hdr)) { throw "HookAPI.h not found in $Sdk" }
$want = 'e1c74f2e8800b07c107e499a3d6ce1c6ed8f7fd94d319995619b354b016ae8f5'
$got = (Get-FileHash $hdr -Algorithm SHA256).Hash.ToLower()
if ($got -ne $want) { Write-Warning "HookAPI.h sha256 $got differs from the Civ6DllLoader 1.5.5 header the release was built with ($want)" }
if (-not (Test-Path $VcVars)) { throw "vcvars64.bat not found: $VcVars (pass -VcVars)" }
$name = 'Civ6Perf_Yields'
$src = Join-Path $PSScriptRoot 'src'
$obj = Join-Path ([IO.Path]::GetTempPath()) ("$name`_" + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $obj, $Out | Out-Null
$dll = Join-Path (Resolve-Path -LiteralPath $Out).ProviderPath "$name.dll"

try {
    $cmd = "`"$VcVars`" >nul 2>&1 && rc /nologo /fo `"$obj\version.res`" `"$src\version.rc`" && " +
           "cl /nologo /std:c++17 /O2 /Brepro /W4 /WX /EHsc /MT /LD /utf-8 /DNDEBUG /DWIN32_LEAN_AND_MEAN /DCIV6_PLUGIN_GAMECORE " +
           "/I`"$Sdk`" /I`"$src`" /Fo`"$obj\\`" /Fe`"$dll`" `"$src\$name.cpp`" `"$obj\version.res`" " +
           "/link /NOLOGO /Brepro /OPT:REF /OPT:ICF /IMPLIB:`"$obj\$name.lib`" /PDB:NONE"
    cmd /c $cmd | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "build failed: $name" }
    "{0}  {1}" -f (Get-FileHash $dll -Algorithm SHA256).Hash.ToLower(), $dll
} finally {
    Remove-Item -Recurse -Force $obj -ErrorAction SilentlyContinue
}
