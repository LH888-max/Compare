#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Tool
)

$ErrorActionPreference = 'Stop'

function Assert-True([bool]$Condition, [string]$Message) {
    if (-not $Condition) {
        throw $Message
    }
}

function Invoke-Validation(
    [string]$Name,
    [string]$Expected,
    [int]$CancelAfterMiB = 0
) {
    $output = Join-Path $script:testRoot $Name
    [void](New-Item -ItemType Directory -Path $output)
    & $Tool `
        --left-file $script:leftFile `
        --right-file $script:rightFile `
        --output $output `
        --scenario $Name `
        --expected $Expected `
        --cache-state unknown `
        --disk-layout unknown `
        --buffer-mib 1 `
        --cancel-after-mib $CancelAfterMiB | Out-Null
    Assert-True ($LASTEXITCODE -eq 0) "$Name validation exited with $LASTEXITCODE"
    $reportPath = Join-Path $output 'customer_validation.json'
    Assert-True (Test-Path -LiteralPath $reportPath -PathType Leaf) "$Name report is missing"
    return Get-Content -LiteralPath $reportPath -Raw -Encoding UTF8
}

$testRoot = Join-Path ([IO.Path]::GetTempPath()) ('CompareV361_' + [guid]::NewGuid().ToString('N'))
$leftFile = Join-Path $testRoot 'private_left_name.bin'
$rightFile = Join-Path $testRoot 'private_right_name.bin'
[void](New-Item -ItemType Directory -Path $testRoot)

try {
    $bytes = New-Object byte[] (8 * 1024 * 1024)
    [IO.File]::WriteAllBytes($leftFile, $bytes)
    [IO.File]::WriteAllBytes($rightFile, $bytes)
    $leftHashBefore = (Get-FileHash -LiteralPath $leftFile -Algorithm SHA256).Hash
    $rightHashBefore = (Get-FileHash -LiteralPath $rightFile -Algorithm SHA256).Hash

    $sameJson = Invoke-Validation 'same' 'same'
    $same = $sameJson | ConvertFrom-Json
    Assert-True $same.resultValid 'same result was not valid'
    Assert-True ($same.leftSizeBytes -eq '8388608' -and $same.rightSizeBytes -eq '8388608') 'exact byte counts are wrong'
    Assert-True ($same.result.equal -and $same.result.bytesCompared -eq '8388608') 'same comparison result is wrong'
    Assert-True ($same.result.peakWorkingSetBytes -as [UInt64] -gt 0) 'peak working set is missing'
    Assert-True ($same.result.peakPrivateBytes -as [UInt64] -gt 0) 'peak private memory is missing'
    Assert-True (-not $sameJson.Contains($leftFile)) 'report leaked the left path'
    Assert-True (-not $sameJson.Contains($rightFile)) 'report leaked the right path'
    Assert-True (-not $sameJson.Contains('private_left_name.bin')) 'report leaked the left file name'
    Assert-True (-not $sameJson.Contains('private_right_name.bin')) 'report leaked the right file name'
    Assert-True (-not $sameJson.Contains('sampleA')) 'report leaked difference samples'

    $stream = [IO.File]::Open($rightFile, [IO.FileMode]::Open, [IO.FileAccess]::ReadWrite, [IO.FileShare]::Read)
    try {
        $stream.Position = 4 * 1024 * 1024
        $stream.WriteByte(90)
    } finally {
        $stream.Dispose()
    }
    $rightHashBefore = (Get-FileHash -LiteralPath $rightFile -Algorithm SHA256).Hash
    $different = (Invoke-Validation 'sparse' 'different') | ConvertFrom-Json
    Assert-True $different.resultValid 'different result was not valid'
    Assert-True ($different.result.firstDifferenceOffsetA -eq '4194304') 'first difference offset is wrong'

    $canceled = (Invoke-Validation 'cancel' 'canceled' 1) | ConvertFrom-Json
    Assert-True $canceled.resultValid 'cancel result was not valid'
    Assert-True $canceled.result.canceled 'cancel request was not observed'
    Assert-True ($canceled.result.cancelLatencyMs -as [Int64] -ge 0) 'cancel latency is missing'

    $leftHashAfter = (Get-FileHash -LiteralPath $leftFile -Algorithm SHA256).Hash
    $rightHashAfter = (Get-FileHash -LiteralPath $rightFile -Algorithm SHA256).Hash
    Assert-True ($leftHashBefore -eq $leftHashAfter) 'left input changed during validation'
    Assert-True ($rightHashBefore -eq $rightHashAfter) 'right input changed during validation'
} finally {
    if (Test-Path -LiteralPath $testRoot) {
        Remove-Item -LiteralPath $testRoot -Recurse -Force
    }
}

Write-Output 'RESULT=LARGE_FILE_VALIDATION_TEST_PASSED'
