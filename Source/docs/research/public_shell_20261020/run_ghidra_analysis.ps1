#Requires -Version 7.0
$ErrorActionPreference = 'Stop'

$ghidra = $env:GHIDRA_INSTALL_DIR
if ([string]::IsNullOrWhiteSpace($ghidra)) {
    throw 'GHIDRA_INSTALL_DIR is not set'
}
$headless = Join-Path $ghidra 'support\analyzeHeadless.bat'
if (-not (Test-Path $headless)) {
    throw "analyzeHeadless not found: $headless"
}

$projectDir = 'C:\Users\30643\rea-ghidra-projects'
$projectName = 'bcompare_4_1_9'
$target = 'C:\Users\30643\Beyond Compare 4\BCompare.exe'
$evidenceDir = 'D:\software\BinaryFileComparer_Releases\Source\docs\research\public_shell_20261020'
$scriptDir = Join-Path $evidenceDir 'scripts'
$logPath = Join-Path $evidenceDir 'headless_run.log'

New-Item -ItemType Directory -Force $projectDir | Out-Null
New-Item -ItemType Directory -Force $evidenceDir | Out-Null

$projectFile = Join-Path $projectDir ($projectName + '.gpr')
if (Test-Path $projectFile) {
    Write-Output 'MODE=process-existing'
    $targetArgs = @('-process', 'BCompare.exe', '-noanalysis')
}
else {
    Write-Output 'MODE=import'
    $targetArgs = @('-import', $target, '-processor', 'x86:LE:32', '-cspec', 'borlanddelphi', '-analysisTimeoutPerFile', '2400')
}

$runArgs = @($projectDir, $projectName) + $targetArgs + @('-scriptPath', $scriptDir, '-postScript', 'PublicShellFacts.java', $evidenceDir)
Write-Output ("CMD: " + $headless + ' ' + ($runArgs -join ' '))
& $headless @runArgs > $logPath 2>&1
$code = $LASTEXITCODE
Write-Output "HEADLESS_EXIT=$code"
exit $code
