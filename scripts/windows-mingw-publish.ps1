[CmdletBinding()]
param (
    [Parameter(Mandatory)][string] $archiveName,
    [Parameter(Mandatory)][string] $targetName,
    [string] $Qt6_DIR = $env:QT_ROOT_DIR,
    [string[]] $BuildDirs = @('build')
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/release-assets.ps1"

Publish-WindowsArchive $archiveName $targetName -BuildDirs $BuildDirs -QtRoot $Qt6_DIR -CopyRuntime {
    param($stage, $exe)
    $runtime = @('libgcc_s_seh-1.dll', 'libstdc++-6.dll', 'libwinpthread-1.dll')
    if (Test-BinaryImportsDll $exe 'libgomp-1.dll') { $runtime += 'libgomp-1.dll' }
    foreach ($dll in $runtime) {
        # windeployqt normally deploys these. Fill gaps from this Qt kit or
        # the active build compiler, not another install found by a DLL search.
        $dest = Join-Path $stage $dll
        if (-not (Test-Path -LiteralPath $dest)) {
            $source = if ($Qt6_DIR) { Join-Path $Qt6_DIR "bin/$dll" }
            if (-not $source -or -not (Test-Path -LiteralPath $source)) {
                $bin = Split-Path (Get-Command g++.exe -CommandType Application -TotalCount 1).Source
                $source = Join-Path $bin $dll
            }
            Copy-Item -LiteralPath $source -Destination $dest
        }
        Assert-BundleFile $stage $dll
    }
}
