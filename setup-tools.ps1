$ErrorActionPreference = 'Stop'
$toolsDir = Join-Path $PSScriptRoot 'tools'
New-Item -ItemType Directory -Force $toolsDir | Out-Null
$downloads = @(
    @{ Url='https://github.com/ps5-payload-dev/sdk/releases/download/v0.50/ps5-payload-sdk.zip';
       File='sdk.zip'; Destination='sdk';
       Hash='2993A69E52FEA04A32BF1753318FC60B3F918AB635BDF946870E7D1849557BB2' },
    @{ Url='https://ziglang.org/download/0.13.0/zig-windows-x86_64-0.13.0.zip';
       File='zig.zip'; Destination='';
       Hash='D859994725EF9402381E557C60BB57497215682E355204D754EE3DF75EE3C158' }
)
foreach ($item in $downloads) {
    $archive = Join-Path $toolsDir $item.File
    if (-not (Test-Path -LiteralPath $archive)) {
        Invoke-WebRequest $item.Url -OutFile $archive
    }
    if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne $item.Hash) {
        throw "Archive checksum mismatch: $archive"
    }
    $destination = if ($item.Destination) { Join-Path $toolsDir $item.Destination } else { $toolsDir }
    Expand-Archive -LiteralPath $archive -DestinationPath $destination -Force
}
