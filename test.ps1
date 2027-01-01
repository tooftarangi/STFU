param([string]$Zig)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/tool-paths.ps1"
$zigTool = Resolve-StfuToolPath -Path $Zig -RelativePath 'zig-windows-x86_64-0.13.0/zig.exe'
& $zigTool objcopy -O binary -j .text "$PSScriptRoot/build/filter.o" "$PSScriptRoot/build/filter.bin"
if ($LASTEXITCODE -ne 0) { throw 'Filter extraction failed' }
& $zigTool cc -O2 "$PSScriptRoot/test-filter.c" -o "$PSScriptRoot/build/test-filter.exe"
if ($LASTEXITCODE -ne 0) { throw 'Native test compilation failed' }
& "$PSScriptRoot/build/test-filter.exe" "$PSScriptRoot/build/filter.bin"
if ($LASTEXITCODE -ne 0) { throw 'Filter execution tests failed' }
& "$PSScriptRoot/verify-elf.ps1"
& "$PSScriptRoot/verify-startup.ps1"
Get-ChildItem -LiteralPath $PSScriptRoot -Filter '*.ps1' | ForEach-Object {
    $tokens = $null; $parseErrors = $null
    [Management.Automation.Language.Parser]::ParseFile($_.FullName,[ref]$tokens,[ref]$parseErrors) | Out-Null
    if ($parseErrors.Count) { throw ($parseErrors | Out-String) }
}
Write-Output 'PASS PowerShell script syntax'
