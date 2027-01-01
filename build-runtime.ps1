# Shared source-built startup runtime for normal and diagnostic payloads.
function Build-StfuRuntime {
    param(
        [Parameter(Mandatory)][string]$Sdk,
        [Parameter(Mandatory)][string]$Zig,
        [Parameter(Mandatory)][string]$OutputDirectory
    )
    $runtimeSource = Join-Path $PSScriptRoot 'vendor/sdk-runtime'
    $runtimeOutput = Join-Path $OutputDirectory 'runtime'
    New-Item -ItemType Directory -Force $runtimeOutput | Out-Null
    foreach ($unit in @('crt','syscall','klog','nid','kernel','rtld','rtld_so',
        'rtld_sprx','rtld_payload','rtld_dlfcn','mdbg','patch','kernel_procio',
        'kernel_iommu','_start')) {
        $suffix = if ($unit -eq '_start') { 'S' } else { 'c' }
        $object = Join-Path $runtimeOutput "$unit.o"
        & $Zig cc -target x86_64-freestanding -D__PROSPERO__ -nostdinc `
            -isystem "$Sdk/target/include" -I $runtimeSource -ffreestanding `
            -fno-builtin -fPIC -fno-plt -fno-stack-protector -ffunction-sections `
            -fdata-sections -fms-extensions -masm=intel -O1 -Wall -Werror `
            -Wno-microsoft-anon-tag `
            -c "$runtimeSource/$unit.$suffix" -o $object
        if ($LASTEXITCODE -ne 0) { throw "Runtime compile failed: $unit" }
        $object
    }
}
