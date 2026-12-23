#Requires -Version 7.0
<#
.SYNOPSIS
    Lightweight Git pre-commit guard: checks version sync, .iss/.isl UTF-8 BOM, protected gate files, and staged PowerShell 7 scripts.
#>
$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
Set-Location -LiteralPath $repoRoot

$staged = @(& git diff --cached --name-only --diff-filter=ACMR | ForEach-Object { $_.Trim().Replace('\', '/') } | Where-Object { $_ -ne '' })
if ($staged.Count -eq 0) {
    exit 0
}

& pwsh -NoProfile -File (Join-Path $PSScriptRoot 'lint_diff.ps1') -Files $staged
exit $LASTEXITCODE
