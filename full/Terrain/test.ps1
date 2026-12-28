# Builds the offline test and runs it against both game executables. The executables are mapped from disk and never
# started; nothing is written to the game folder. The game's own code creates, reads and frees the lists; ours and the
# original's are compared byte for byte.
#
#   .\test.ps1 -Sdk <folder containing HookAPI.h of Civ6DllLoader 1.5.5> [-Game <game folder>] [-Maps <random maps>]
#              [-VcVars <vcvars64.bat>]
#
# -Game: default CIV6_GAME_DIR, else the default Steam location. Each random map is used for three calls.
param(
    [Parameter(Mandatory = $true)][string]$Sdk,
    [string]$Game = $(if ($env:CIV6_GAME_DIR) { $env:CIV6_GAME_DIR } else { "C:\Program Files (x86)\Steam\steamapps\common\Sid Meier's Civilization VI" }),
    [int]$Maps = 1000,
    [string]$VcVars = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
)
$ErrorActionPreference = 'Stop'
$test = Join-Path $PSScriptRoot 'test\test_terrain.cpp'
$obj = Join-Path ([IO.Path]::GetTempPath()) ("Civ6Perf_Terrain_test_" + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $obj | Out-Null
$fail = 0
try {
    cmd /c "`"$VcVars`" >nul 2>&1 && cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /utf-8 /DWIN32_LEAN_AND_MEAN /DNOMINMAX /I`"$Sdk`" /Fo`"$obj\\`" /Fe`"$obj\test_terrain.exe`" `"$test`" /link /BASE:0x200000000 /DYNAMICBASE:NO" | Out-Host
    if ($LASTEXITCODE -ne 0) { throw 'test build failed' }
    foreach ($exe in 'CivilizationVI_DX12.exe', 'CivilizationVI.exe') {
        "== $exe"
        & "$obj\test_terrain.exe" (Join-Path $Game "Base\Binaries\Win64Steam\$exe") $Maps
        if ($LASTEXITCODE -ne 0) { $fail++ }
    }
} finally { Remove-Item -Recurse -Force $obj -ErrorAction SilentlyContinue }
if ($fail) { "RESULT: FAIL"; exit 1 }
"RESULT: PASS"
exit 0
