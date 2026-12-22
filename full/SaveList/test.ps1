# Builds the offline test and runs it against both game executables with your COPIES of save files. The executables
# are mapped from disk and never started; nothing is written to the game folder. The test runs the game's own header
# parser with and without the plugin and compares every byte, count and position it receives.
#
#   .\test.ps1 -Sdk <folder containing HookAPI.h of Civ6DllLoader 1.5.5> -Saves <folder with copies of .Civ6Save files>
#              [-Game <game folder>] [-VcVars <vcvars64.bat>]
#
# Never point -Saves at the game's own Saves folder. -Game: default CIV6_GAME_DIR, else the default Steam location.
param(
    [Parameter(Mandatory = $true)][string]$Sdk,
    [Parameter(Mandatory = $true)][string]$Saves,
    [string]$Game = $(if ($env:CIV6_GAME_DIR) { $env:CIV6_GAME_DIR } else { "C:\Program Files (x86)\Steam\steamapps\common\Sid Meier's Civilization VI" }),
    [string]$VcVars = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
)
$ErrorActionPreference = 'Stop'
$files = @(Get-ChildItem -LiteralPath $Saves -Filter *.Civ6Save | ForEach-Object FullName)
if (-not $files) { throw "no .Civ6Save file in $Saves" }
Push-Location (Join-Path $PSScriptRoot 'test')
try {
    cmd /c "`"$VcVars`" >nul 2>&1 && cl /nologo /std:c++17 /O2 /W3 /EHsc /MT /utf-8 /DWIN32_LEAN_AND_MEAN /DNOMINMAX /I`"$Sdk`" /Fe:test_savelist.exe test_savelist.cpp /link /BASE:0x200000000" | Out-Host
    if ($LASTEXITCODE -ne 0) { throw 'test build failed' }
    $fail = 0
    foreach ($exe in 'CivilizationVI_DX12.exe', 'CivilizationVI.exe') {
        "== $exe"
        & .\test_savelist.exe (Join-Path $Game "Base\Binaries\Win64Steam\$exe") @files
        if ($LASTEXITCODE -ne 0) { $fail++ }
    }
} finally { Pop-Location }
if ($fail) { "RESULT: FAIL"; exit 1 }
"RESULT: PASS"
exit 0
