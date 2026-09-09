#Requires -Version 7.0

$ErrorActionPreference = 'Stop'
$sources = [ordered]@{
    'bc-features' = 'https://www.scootersoftware.com/kb/feature_compare'
    'bc-gallery' = 'https://www.scootersoftware.com/home/gallery'
    'bc-hex' = 'https://www.scootersoftware.com/v5help/viewhex.html'
    'qt-model-view' = 'https://doc.qt.io/qt-6.8/model-view-programming.html'
    'qt-threads' = 'https://doc.qt.io/qt-6.8/threads-qobject.html'
    'qt-fetch-more' = 'https://doc.qt.io/qt-6.8/qtwidgets-itemviews-fetchmore-example.html'
    'qt-large-files' = 'https://doc.qt.io/qt-6.8/qfiledevice.html'
}
$records = foreach ($entry in $sources.GetEnumerator()) {
    $response = Invoke-WebRequest -Uri $entry.Value -TimeoutSec 45
    $html = [string]$response.Content
    $plain = [System.Net.WebUtility]::HtmlDecode([regex]::Replace($html, '<[^>]+>', ' '))
    $plain = [regex]::Replace($plain, '\s+', ' ').Trim()
    [pscustomobject]@{ id = $entry.Key; url = $entry.Value; accessed = (Get-Date -Format 'yyyy-MM-ddTHH:mm:ssK'); status = [int]$response.StatusCode; text = $plain }
}
$outputPath = Join-Path $PSScriptRoot '../docs/ARCHITECTURE_RESEARCH_SOURCES_20260908.json'
$records | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $outputPath -Encoding utf8
$records | Select-Object id, status, url | Format-Table -AutoSize
