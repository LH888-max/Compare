#Requires -Version 7.0
$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
Remove-Item -LiteralPath (Join-Path $root '_build'),(Join-Path $root '_install') -Recurse -Force -ErrorAction SilentlyContinue
