# Builds and runs the offline tests of both plugins. No game code is executed and nothing is written to
# the game folder. The GameCore test runs on a fake loader and a fake image; the SyncFix test reads
# CivilizationVI_DX12.exe and CivilizationVI.exe from disk (read only) so that the plugin's byte checks
# run against the real executables: set CIV6_GAME_DIR to the Civilization VI install folder if it is not
# the default Steam location.
#
#   .\test.ps1 -Sdk <folder containing HookAPI.h of Civ6DllLoader 1.5.5> [-Quick] [-VcVars <vcvars64.bat>]
#
# -Quick skips the SyncFix test with 120,000 entries (minutes in the vanilla model).
param(
    [Parameter(Mandatory = $true)][string]$Sdk,
    [switch]$Quick,
    [string]$VcVars = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
)
$ErrorActionPreference = 'Stop'
if (-not (Test-Path (Join-Path $Sdk 'HookAPI.h'))) { throw "HookAPI.h not found in $Sdk" }
if (-not (Test-Path $VcVars)) { throw "vcvars64.bat not found: $VcVars (pass -VcVars)" }
$fail = 0
foreach ($t in @(@{ Dir = 'GameCore'; Exe = 'test_gamecore'; Kind = 'CIV6_PLUGIN_GAMECORE' },
                 @{ Dir = 'SyncFix';  Exe = 'test_syncfix';  Kind = 'CIV6_PLUGIN_GLOBAL' })) {
    $here = Join-Path $PSScriptRoot "$($t.Dir)\test"
    "== $($t.Dir): building $($t.Exe).exe"
    cmd /c "`"$VcVars`" >nul 2>&1 && cd /d `"$here`" && cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /utf-8 /DWIN32_LEAN_AND_MEAN /D$($t.Kind) /I`"$Sdk`" /I`"$here\..\src`" /Fe:$($t.Exe).exe $($t.Exe).cpp" | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "test build failed: $($t.Exe)" }
    $exe = Join-Path $here "$($t.Exe).exe"
    if ($t.Dir -eq 'SyncFix' -and $Quick) { & $exe --quick } else { & $exe }
    if ($LASTEXITCODE -ne 0) { $fail++; "== $($t.Dir): FAILED (exit $LASTEXITCODE)" } else { "== $($t.Dir): passed" }
}
if ($fail) { "RESULT: FAIL"; exit 1 }
"RESULT: PASS"
exit 0
