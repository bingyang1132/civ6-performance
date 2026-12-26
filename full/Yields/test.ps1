# Builds the offline test and runs it against the installed game's own GameCore and Localization DLLs. They are loaded
# into the test program; the game is never started and nothing is written to its folder. The test runs the original
# functions next to the replacements and compares every result.
#
#   .\test.ps1 -Sdk <folder containing HookAPI.h of Civ6DllLoader 1.5.5> -MinHook <checkout of the Civ6DllLoader source>
#              -TextDb <copy of DebugLocalization.sqlite> [-Game <game folder>] [-VcVars <vcvars64.bat>]
#
# -MinHook: only the test needs MinHook; DllLoaderRuntime\MinHook.h and DllLoader\resources\libMinHook.x64.lib of
#   https://github.com/sociometry/Civ6DllLoader are used.
# -TextDb: the file is in the Cache folder of the game's user data. Never point -TextDb at the game's own file.
# -Game: default CIV6_GAME_DIR, else the default Steam location.
param(
    [Parameter(Mandatory = $true)][string]$Sdk,
    [Parameter(Mandatory = $true)][string]$MinHook,
    [Parameter(Mandatory = $true)][string]$TextDb,
    [string]$Game = $(if ($env:CIV6_GAME_DIR) { $env:CIV6_GAME_DIR } else { "C:\Program Files (x86)\Steam\steamapps\common\Sid Meier's Civilization VI" }),
    [string]$VcVars = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
)
$ErrorActionPreference = 'Stop'
$TextDb = (Resolve-Path -LiteralPath $TextDb).ProviderPath
Push-Location (Join-Path $PSScriptRoot 'test')
try {
    cmd /c "`"$VcVars`" >nul 2>&1 && cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /utf-8 /DWIN32_LEAN_AND_MEAN /DCIV6_PLUGIN_GAMECORE /I`"$Sdk`" /I`"$MinHook\DllLoaderRuntime`" /Fe:test_yields.exe test_yields.cpp /link /NOLOGO `"$MinHook\DllLoader\resources\libMinHook.x64.lib`"" | Out-Host
    if ($LASTEXITCODE -ne 0) { throw 'test build failed' }
    & .\test_yields.exe $Game $TextDb
    $code = $LASTEXITCODE
} finally { Pop-Location }
if ($code) { "RESULT: FAIL"; exit 1 }
"RESULT: PASS"
exit 0
