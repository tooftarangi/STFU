$ErrorActionPreference = 'Stop'
foreach ($mode in @('quiet','restore')) {
    $elfName = if ($mode -eq 'quiet') { 'STFU.elf' } else { 'STFU-restore.elf' }
    $path = Join-Path $PSScriptRoot "build/$elfName"
    $data = [IO.File]::ReadAllBytes($path)
    function U16($p) { [BitConverter]::ToUInt16($data,$p) }
    function U32($p) { [BitConverter]::ToUInt32($data,$p) }
    function U64($p) { [BitConverter]::ToUInt64($data,$p) }
    if ($data[0] -ne 127 -or [Text.Encoding]::ASCII.GetString($data,1,3) -ne 'ELF' -or
        $data[4] -ne 2 -or $data[5] -ne 1 -or (U16 16) -ne 3 -or (U16 18) -ne 62) {
        throw "Invalid x86-64 ELF PIE: $path"
    }
    $entry = U64 24
    $phoff = U64 32; $phsize = U16 54; $phnum = U16 56
    $segments = @()
    for ($i=0; $i -lt $phnum; $i++) {
        $p = $phoff + $i * $phsize
        $type = U32 $p
        if ($type -eq 3) { throw 'Unexpected PT_INTERP (host runtime dependency)' }
        if ($type -eq 1) {
            $s = @{ flags=(U32 ($p+4)); offset=(U64 ($p+8)); address=(U64 ($p+16));
                filesz=(U64 ($p+32)); memsz=(U64 ($p+40)); align=(U64 ($p+48)) }
            if ($s.offset + $s.filesz -gt $data.Length -or $s.filesz -gt $s.memsz -or
                $s.align -ne 0x4000 -or ($s.offset % 0x4000) -ne ($s.address % 0x4000)) {
                throw 'Invalid load segment'
            }
            $segments += $s
        }
    }
    if (@($segments | Where-Object { ($_.flags -band 1) -and $entry -ge $_.address -and
                $entry -lt $_.address + $_.memsz }).Count -ne 1) { throw 'Entry point outside executable segment' }
    $shoff = U64 40; $shsize = U16 58; $shnum = U16 60
    $sections = @()
    for ($i=0; $i -lt $shnum; $i++) {
        $p = $shoff + $i * $shsize
        $sections += @{ type=(U32 ($p+4)); offset=(U64 ($p+24)); size=(U64 ($p+32));
            link=(U32 ($p+40)); entsize=(U64 ($p+56)) }
    }
    function CString($offset) {
        $end = $offset
        while ($end -lt $data.Length -and $data[$end] -ne 0) { $end++ }
        [Text.Encoding]::ASCII.GetString($data,$offset,$end-$offset)
    }
    $needed = @(); $relocations = @()
    foreach ($s in $sections) {
        if ($s.type -eq 6) {
            $strings = $sections[$s.link]
            for ($o=0; $o -lt $s.size; $o+=16) {
                $tag = U64 ($s.offset+$o)
        if ($tag -eq 1) { $needed += CString ($strings.offset+(U64 ($s.offset+$o+8))) }
            }
        }
        if ($s.type -eq 4) {
            for ($o=0; $o -lt $s.size; $o+=24) {
                $relocations += U32 ($s.offset+$o+8)
            }
        }
    }
    if (@($needed | Where-Object { $_ -notin @('libkernel_sys.sprx','libSceLibcInternal.sprx','libSceNet.sprx') }).Count) {
        throw "Unexpected runtime dependencies: $needed"
    }
    if (@($relocations | Where-Object { $_ -notin @(1,6,7,8) }).Count) { throw 'Unsupported ELF relocation' }
    if (-not $needed.Count -or -not $relocations.Count) { throw 'Missing dynamic linking metadata' }
    Write-Output "PASS $mode ELF: $($data.Length) bytes, $($segments.Count) load segments, entry=0x$($entry.ToString('x')), imports=$($needed -join ', '), relocation types=$((@($relocations | Sort-Object -Unique)) -join ',')"
}
