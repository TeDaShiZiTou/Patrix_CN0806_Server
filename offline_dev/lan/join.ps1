param([string]$Server)
$ErrorActionPreference = 'Stop'
try {
    if (-not $Server) { $Server = Read-Host 'Host IPv4 (for example 192.168.1.20 or 192.168.1.20:31415)' }
    if ($Server -notmatch '^([0-9]{1,3}\.){3}[0-9]{1,3}(:[0-9]{1,5})?$') { throw 'Enter an IPv4 address with an optional TCP port.' }
    if (-not $Server.Contains(':')) { $Server += ':31415' }
    $parts = $Server.Split(':')
    $parsed = $null
    if (-not [Net.IPAddress]::TryParse($parts[0], [ref]$parsed) -or [int]$parts[1] -lt 1 -or [int]$parts[1] -gt 65535) { throw 'Invalid IPv4 address or port.' }
    $gameRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
    $gameExe = Join-Path $gameRoot 'PatrixReborn.exe'
    & $gameExe --lan-join $Server
    exit $LASTEXITCODE
} catch {
    Write-Host $_.Exception.Message -ForegroundColor Red
    exit 2
}
