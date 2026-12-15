# Builds AutoCivPerf_Profiler.dll (measuring tool, Civ6DllLoader 1.5.5 GameCore plugin) from src\ into the
# host mod folder AutoCivPerf_Profiler\Binaries\Win64\Plugins\GameCore\. Needs Visual Studio 2022 Build Tools
# (x64 C++) and HookAPI.h from the SDK folder of the Civ6DllLoader 1.5.5 release
# (https://github.com/sociometry/Civ6DllLoader); HookAPI.h is not part of this repository.
#
#   .\build.ps1 -Sdk <folder containing HookAPI.h> [-VcVars <vcvars64.bat>]
param(
    [Parameter(Mandatory = $true)][string]$Sdk,
    [string]$Out = (Join-Path $PSScriptRoot 'AutoCivPerf_Profiler\Binaries\Win64\Plugins\GameCore'),
    [string]$VcVars = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
)
$ErrorActionPreference = 'Stop'
if (-not (Test-Path (Join-Path $Sdk 'HookAPI.h'))) { throw "HookAPI.h not found in $Sdk" }
if (-not (Test-Path $VcVars)) { throw "vcvars64.bat not found: $VcVars (pass -VcVars)" }
$src = Join-Path $PSScriptRoot 'src'
$obj = Join-Path ([IO.Path]::GetTempPath()) ('autocivperf_profiler_' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $obj, $Out | Out-Null
$dll = Join-Path $Out 'AutoCivPerf_Profiler.dll'
try {
    $cmd = "`"$VcVars`" >nul 2>&1 && rc /nologo /fo `"$obj\version.res`" `"$src\version.rc`" && " +
           "cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /LD /utf-8 /Brepro /DNDEBUG /DWIN32_LEAN_AND_MEAN /DCIV6_PLUGIN_GAMECORE " +
           "/I`"$Sdk`" /I`"$src`" /Fo`"$obj\\`" /Fe`"$dll`" `"$src\AutoCivPerf_Profiler.cpp`" `"$obj\version.res`" " +
           "/link /NOLOGO /OPT:REF /OPT:ICF /BREPRO /IMPLIB:`"$obj\AutoCivPerf_Profiler.lib`" /PDB:NONE"
    cmd /c $cmd | Out-Host
    if ($LASTEXITCODE -ne 0) { throw 'build failed: AutoCivPerf_Profiler' }
    "{0}  {1}" -f (Get-FileHash $dll -Algorithm SHA256).Hash.ToLower(), $dll
} finally {
    Remove-Item -Recurse -Force $obj -ErrorAction SilentlyContinue
}
