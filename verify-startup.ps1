# Read-only checks of the linked startup code; never loads or executes an ELF.
param([string[]]$Paths = @(
    "$PSScriptRoot/build/STFU.elf", "$PSScriptRoot/build/STFU-restore.elf"
))
$ErrorActionPreference = 'Stop'
foreach ($path in $Paths) {
    $bytes = [IO.File]::ReadAllBytes($path)
    $sectionOffset = [BitConverter]::ToUInt64($bytes, 40)
    $sectionSize = [BitConverter]::ToUInt16($bytes, 58)
    $sectionCount = [BitConverter]::ToUInt16($bytes, 60)
    $sections = @(for ($i = 0; $i -lt $sectionCount; $i++) {
        $p = [int]($sectionOffset + $i * $sectionSize)
        @{
            Type = [BitConverter]::ToUInt32($bytes, $p + 4)
            Flags = [BitConverter]::ToUInt64($bytes, $p + 8)
            Address = [BitConverter]::ToUInt64($bytes, $p + 16)
            Offset = [BitConverter]::ToUInt64($bytes, $p + 24)
            Size = [BitConverter]::ToUInt64($bytes, $p + 32)
            Link = [BitConverter]::ToUInt32($bytes, $p + 40)
        }
    })
    $symbols = @{}
    foreach ($section in $sections) {
        if ($section.Type -ne 2) { continue }
        $strings = $sections[$section.Link]
        for ($o = 0; $o -lt $section.Size; $o += 24) {
            $p = [int]($section.Offset + $o)
            $nameOffset = [int]($strings.Offset + [BitConverter]::ToUInt32($bytes, $p))
            $end = $nameOffset
            while ($bytes[$end]) { $end++ }
            $name = [Text.Encoding]::ASCII.GetString($bytes, $nameOffset, $end - $nameOffset)
            $symbols[$name] = @{
                Address = [BitConverter]::ToUInt64($bytes, $p + 8)
                Size = [BitConverter]::ToUInt64($bytes, $p + 16)
                Section = [BitConverter]::ToUInt16($bytes, $p + 6)
            }
        }
    }
    foreach ($name in @('_start', '__crt_start', '__crt_reg_backup', '__kernel_init')) {
        if (-not $symbols.ContainsKey($name)) { throw "Missing startup symbol: $name" }
    }
    function SymbolFileOffset($symbol) {
        $section = $sections[$symbol.Section]
        [int]($section.Offset + $symbol.Address - $section.Address)
    }
    $start = $symbols['_start']
    if ([BitConverter]::ToUInt64($bytes, 24) -ne $start.Address) {
        throw 'ELF entry does not point to the stack-preserving _start'
    }
    $p = SymbolFileOffset $start
    $shape = [BitConverter]::ToString($bytes, $p, 24)
    if ($shape -notmatch '^48-89-25-(?:[0-9A-F]{2}-){4}48-83-E4-F0-E8-(?:[0-9A-F]{2}-){4}48-8B-25-(?:[0-9A-F]{2}-){4}C3$') {
        throw 'Unexpected _start stack-save/call/stack-restore/return instructions'
    }
    $backup = $symbols['__crt_reg_backup']
    $saveTarget = [long]$start.Address + 7 + [BitConverter]::ToInt32($bytes, $p + 3)
    $restoreTarget = [long]$start.Address + 23 + [BitConverter]::ToInt32($bytes, $p + 19)
    $callTarget = [long]$start.Address + 16 + [BitConverter]::ToInt32($bytes, $p + 12)
    if ($saveTarget -ne $backup.Address -or $restoreTarget -ne $backup.Address -or
        $callTarget -ne $symbols['__crt_start'].Address) {
        throw 'Startup instructions do not reference the expected saved stack and CRT'
    }
    $backupSection = $sections[$backup.Section]
    if ($backupSection.Type -eq 8 -or -not ($backupSection.Flags -band 1)) {
        throw 'Loader stack backup must be writable file-backed data, outside BSS'
    }
    $crt = $symbols['__crt_start']
    $p = SymbolFileOffset $crt
    for ($i = 0; $i + 1 -lt $crt.Size; $i++) {
        if ($bytes[$p + $i] -eq 0x0f -and $bytes[$p + $i + 1] -eq 0x0b) {
            throw 'Old UD2 trap byte sequence found in __crt_start'
        }
    }
    if (-not [Text.Encoding]::ASCII.GetString($bytes).Contains('runtime_revision')) {
        throw 'Missing source-built runtime startup log marker'
    }
    Write-Output "PASS startup $([IO.Path]::GetFileName($path)): entry wrapper saves/restores loader stack, backup outside BSS, no UD2 bytes in CRT entry, runtime log marker present"
}
