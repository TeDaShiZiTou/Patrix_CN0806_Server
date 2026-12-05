param([ValidateRange(1,65535)][int]$Port = 31415, [switch]$Join)
$ErrorActionPreference = 'Stop'
$client = New-Object Net.Sockets.UdpClient
try {
    $client.EnableBroadcast = $true
    $client.Client.ReceiveTimeout = 200
    $query = New-Object byte[] 12
    [BitConverter]::GetBytes([uint32]0x444e4c50).CopyTo($query, 0)
    [BitConverter]::GetBytes([uint32]1).CopyTo($query, 4)
    [BitConverter]::GetBytes([uint32]0x52505606).CopyTo($query, 8)
    $found = @{}
    $deadline = [DateTime]::UtcNow.AddSeconds(3)
    foreach ($address in @('255.255.255.255', '127.0.0.1')) {
        [void]$client.Send($query, $query.Length, $address, $Port)
    }
    while ([DateTime]::UtcNow -lt $deadline) {
        try {
            $sender = New-Object Net.IPEndPoint([Net.IPAddress]::Any, 0)
            $reply = $client.Receive([ref]$sender)
            if ($reply.Length -ne 20 -or [BitConverter]::ToUInt32($reply, 0) -ne 0x444e4c50 -or
                [BitConverter]::ToUInt32($reply, 4) -ne 1 -or [BitConverter]::ToUInt32($reply, 8) -ne 0x52505606) { continue }
            $serverPort = [BitConverter]::ToUInt32($reply, 12)
            if ($serverPort -lt 1 -or $serverPort -gt 65535 -or $sender.Port -ne $serverPort) { continue }
            $endpoint = '{0}:{1}' -f $sender.Address, $serverPort
            $found[$endpoint] = $endpoint
        } catch [Net.Sockets.SocketException] {
            if ($_.Exception.SocketErrorCode -ne [Net.Sockets.SocketError]::TimedOut) { throw }
        }
    }
    $servers = @($found.Values | Sort-Object)
    if (-not $servers.Count) {
        Write-Host 'No LAN host found. Start LAN-Host.cmd first, or use LAN-Join.cmd with the host IPv4.'
        exit 1
    }
    for ($index = 0; $index -lt $servers.Count; ++$index) { Write-Host ('{0}. {1}' -f ($index + 1), $servers[$index]) }
    if ($Join) {
        $choice = Read-Host 'Host number (Enter to cancel)'
        if (-not $choice) { exit 0 }
        $number = 0
        if (-not [int]::TryParse($choice, [ref]$number) -or $number -lt 1 -or $number -gt $servers.Count) { throw 'Invalid host number.' }
        & (Join-Path $PSScriptRoot 'join.ps1') -Server $servers[$number - 1]
        exit $LASTEXITCODE
    }
} catch {
    Write-Host $_.Exception.Message -ForegroundColor Red
    exit 2
} finally { $client.Dispose() }
