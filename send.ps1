param(
    [ValidateSet('quiet','restore')][string]$Mode = 'quiet',
    [string]$ConsoleAddress = '192.168.1.100',
    [ValidateRange(1,65535)][int]$Port = 9021
)
$ErrorActionPreference = 'Stop'
$elfName = if ($Mode -eq 'quiet') { 'STFU.elf' } else { 'STFU-restore.elf' }
$payload = Join-Path $PSScriptRoot "build/$elfName"
$bytes = [IO.File]::ReadAllBytes($payload)
if ($bytes.Length -lt 64 -or $bytes[0] -ne 0x7f -or
    [Text.Encoding]::ASCII.GetString($bytes,1,3) -ne 'ELF') { throw 'Invalid ELF' }
$client = [Net.Sockets.TcpClient]::new()
try {
    $task = $client.ConnectAsync($ConsoleAddress,$Port)
    if (-not $task.Wait(5000)) { throw 'ELF loader connection timed out' }
    $task.GetAwaiter().GetResult()
    $stream = $client.GetStream()
    $stream.WriteTimeout = 10000
    $stream.ReadTimeout = 30000
    $stream.Write($bytes,0,$bytes.Length)
    $client.Client.Shutdown([Net.Sockets.SocketShutdown]::Send)
    Write-Host "Sent $($bytes.Length) bytes to ${ConsoleAddress}:$Port. Waiting for loader output..."
    $buffer = [byte[]]::new(4096)
    try {
        while (($count = $stream.Read($buffer,0,$buffer.Length)) -gt 0) {
            [Console]::Write([Text.Encoding]::UTF8.GetString($buffer,0,$count))
        }
    } catch [IO.IOException] {
        Write-Host 'Loader output ended or timed out. Transfer alone does not prove execution succeeded.'
    }
} finally { $client.Dispose() }
