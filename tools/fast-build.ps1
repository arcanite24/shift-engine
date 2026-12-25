# Fast incremental Windows build & test helper for shift-engine (MSVC + Ninja).
# Skips CMake reconfigure when build/ already exists and caps parallelism so builds
# stay fast without choking the workstation.
#
# Examples:
#   .\tools\fast-build.ps1 -Target carview
#   .\tools\fast-build.ps1 -Target carview,fh2_flow_controller_tests -Jobs 10
#   .\tools\fast-build.ps1 -Test -TestRegex "fh2_"
param(
    [string]$BuildDir = 'build',
    [string[]]$Target = @(),
    [switch]$Test,
    [string]$TestRegex = '',
    [int]$Jobs = 10
)
$ErrorActionPreference = 'Stop'
# Ensure UTF-8 console codepage so localized MSVC /showIncludes prefixes match rules.ninja.
try { & cmd.exe /d /c 'chcp 65001 >nul' } catch {}
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root $BuildDir

if (-not (Test-Path (Join-Path $build 'build.ninja'))) {
    throw "Build directory '$build' is not configured. Run .\tools\build-windows.ps1 -BuildDir $BuildDir first."
}

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) { throw 'vswhere.exe not found: install Visual Studio Build Tools' }
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { throw 'no Visual Studio with the C++ x64 tools found' }
    $devCmd = Join-Path $vs 'Common7\Tools\VsDevCmd.bat'
    $lines = & cmd.exe /d /s /c "`"$devCmd`" -arch=x64 -host_arch=x64 -no_logo >nul && set"
    foreach ($line in $lines) {
        if ($line -match '^([^=]+)=(.*)$') { Set-Item -Path "Env:$($Matches[1])" -Value $Matches[2] }
    }
}

$buildArgs = @('--build', $build, '-j', "$Jobs")
if ($Target.Count -gt 0) {
    $buildArgs += '--target'
    $buildArgs += $Target
}
cmake @buildArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if ($Test) {
    $ctArgs = @('--test-dir', $build, '-LE', 'corpus', '--output-on-failure', '-j', "$Jobs")
    if ($TestRegex) { $ctArgs += @('-R', $TestRegex) }
    ctest @ctArgs
    exit $LASTEXITCODE
}
