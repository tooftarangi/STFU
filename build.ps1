param(
    [string]$Sdk,
    [string]$Zig
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/tool-paths.ps1"
. "$PSScriptRoot/build-runtime.ps1"
$Sdk = Resolve-StfuToolPath -Path $Sdk -RelativePath 'sdk/ps5-payload-sdk'
$Zig = Resolve-StfuToolPath -Path $Zig -RelativePath 'zig-windows-x86_64-0.13.0/zig.exe'
$outputDir = Join-Path $PSScriptRoot 'build'
New-Item -ItemType Directory -Force $outputDir | Out-Null
$runtimeObjects = @(Build-StfuRuntime -Sdk $Sdk -Zig $Zig -OutputDirectory $outputDir)
$common = @('cc','-target','x86_64-freestanding','-D__PROSPERO__',
    '-D__FreeBSD__=9','-D__BSD_VISIBLE=1','-nostdinc','-isystem',"$Sdk/target/include",
    '-I',"$PSScriptRoot/vendor/lib-ptrace/headers",'-Oz','-fPIC',
    '-fno-stack-protector','-fno-plt','-ffunction-sections','-fdata-sections',
    '-Wall','-Wextra')
function Invoke-Zig([string[]]$Arguments) {
    & $Zig @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Zig exited with code $LASTEXITCODE" }
}
Invoke-Zig ($common + @('-c',"$PSScriptRoot/vendor/lib-ptrace/source/ptrace.c",'-o',"$outputDir/ptrace.o"))
Invoke-Zig ($common + @('-c',"$PSScriptRoot/filter.S",'-o',"$outputDir/filter.o"))
Invoke-Zig ($common + @('-c',"$PSScriptRoot/ptrace_syscall.S",'-o',"$outputDir/ptrace_syscall.o"))
foreach ($mode in @('quiet','restore')) {
    $elfName = if ($mode -eq 'quiet') { 'STFU.elf' } else { 'STFU-restore.elf' }
    $restore = if ($mode -eq 'restore') { '1' } else { '0' }
    Invoke-Zig ($common + @("-DQUIET_RESTORE=$restore",'-Werror','-c',"$PSScriptRoot/main.c",'-o',"$outputDir/$mode.o"))
    $link = @('cc','-target','x86_64-linux-musl','-nostdlib','-pie',
        '-Wl,--gc-sections','-Wl,--hash-style=gnu',
        '-Wl,-z,max-page-size=0x4000',"-Wl,-T,$Sdk/ldscripts/elf_x86_64.x",
        '-Wl,--eh-frame-hdr','-Wl,-e,_start',"-L$Sdk/target/lib",
        "$outputDir/$mode.o","$outputDir/filter.o",
        "$outputDir/ptrace.o","$outputDir/ptrace_syscall.o","$Sdk/target/lib/libc.a",'-lkernel_sys','-lSceLibcInternal','-lSceNet',
        '-o',"$outputDir/$elfName")
    Invoke-Zig ($link + $runtimeObjects)
}
Get-FileHash -Algorithm SHA256 "$outputDir/*.elf" | Format-Table Path,Hash
