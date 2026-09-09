#Requires -Version 7.0
$ErrorActionPreference = 'Stop'
$env:QT_QPA_PLATFORM = 'windows'
$env:QT_SCALE_FACTOR = '1'
$env:BFC_SESSION_EVIDENCE_DIR = 'C:\Users\30643\AppData\Local\Temp\v383_current_capture'
$env:Path = 'C:\Qt\6.8.3\msvc2022_64\bin;' + $env:Path
if (Test-Path -LiteralPath $env:BFC_SESSION_EVIDENCE_DIR) {
    Remove-Item -LiteralPath $env:BFC_SESSION_EVIDENCE_DIR -Recurse -Force
}
& 'D:\BinaryFileComparer_Releases\_build\v3-msvc2022-release\bin\test_responsivecommands.exe' -o 'C:\Users\30643\AppData\Local\Temp\v383_current_capture.log,txt'
if ($LASTEXITCODE -ne 0) {
    throw "响应式实窗截图测试失败，退出码 $LASTEXITCODE。"
}
Write-Output "CAPTURE_READY=$env:BFC_SESSION_EVIDENCE_DIR"
