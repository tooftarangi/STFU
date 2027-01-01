# Resolve existing local tools only. This script never downloads or runs tools.
function Resolve-StfuToolPath {
    param([string]$Path, [string]$RelativePath)
    if ($Path) {
        return (Resolve-Path -LiteralPath $Path -ErrorAction Stop).Path
    }
    $candidates = @(
        (Join-Path $PSScriptRoot "tools/$RelativePath"),
        (Join-Path (Split-Path $PSScriptRoot -Parent) "ps5-debug-quiet/tools/$RelativePath")
    )
    foreach ($candidate in $candidates) {
        if (Test-Path -LiteralPath $candidate) {
            return (Resolve-Path -LiteralPath $candidate -ErrorAction Stop).Path
        }
    }
    throw "Local tool not found: $RelativePath. Supply its path explicitly."
}
