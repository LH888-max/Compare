#Requires -Version 7.0
<#
.SYNOPSIS
    Runs the permanent v7.10.0 performance hot-path audit, perf budget tests, and UX contract tests.
.EXAMPLE
    pwsh -NoProfile -File Source/tools/run_perf_budgets.ps1
#>
[CmdletBinding()]
param(
    [string]$BuildDir = ''
)

$ErrorActionPreference = 'Stop'
$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent
Set-Location -LiteralPath $repoRoot

Write-Host '=== [1/2] Static Hot-Path & UX Ledger Audit ==='
$pyCmd = Get-Command python -ErrorAction SilentlyContinue
if (-not $pyCmd) { $pyCmd = Get-Command python3 -ErrorAction SilentlyContinue }
if (-not $pyCmd) { throw '未找到 python 可执行文件。' }

& $pyCmd.Source (Join-Path $PSScriptRoot 'audit_perf_hotpaths.py') --check-ledger (Join-Path $sourceDir 'cmake\inventory\PERF_UX_LEDGER.json')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host '=== [2/2] Build & Run test_perf_budgets + test_ux_contracts ==='
$devArgs = @(
    '-NoProfile', '-File', (Join-Path $PSScriptRoot 'dev.ps1'),
    '-Compact',
    '-Targets', 'test_perf_budgets,test_ux_contracts',
    '-TestRegex', '^(test_perf_budgets|test_ux_contracts)$'
)
if (-not [string]::IsNullOrWhiteSpace($BuildDir)) {
    $devArgs += @('-BuildDir', $BuildDir)
}
& pwsh @devArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Output 'RESULT=PERF_UX_BUDGETS_OK'
