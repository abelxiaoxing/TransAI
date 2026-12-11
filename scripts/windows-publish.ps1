[CmdletBinding()]
param (
    [Parameter(Mandatory)][string] $archiveName,
    [Parameter(Mandatory)][string] $targetName
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/release-assets.ps1"

Publish-WindowsArchive $archiveName $targetName -BuildDirs @('build/Release', 'build') -QtRoot $env:QT_ROOT_DIR -CopyRuntime {
    param($stage, $exe)
    # Prefer explicit packaging overrides, otherwise use the variables set by
    # the Visual Studio Native Tools prompt.
    $arch = if ($env:msvcArch) { $env:msvcArch } else { $env:VSCMD_ARG_TGT_ARCH }
    $sdk = if ($env:winSdkDir) { $env:winSdkDir } else { $env:WindowsSdkDir }
    $version = if ($env:winSdkVer) { $env:winSdkVer } else { $env:WindowsSDKVersion }
    if (-not ($arch -and $sdk -and $version -and $env:VCToolsRedistDir)) {
        throw 'Run the MSVC publisher from the Native Tools environment matching your Qt kit.'
    }
    $redist = Join-Path $env:VCToolsRedistDir $arch
    $ucrt = Join-Path $sdk "Redist/$($version.Trim().TrimEnd('\', '/'))/ucrt/DLLs/$arch"
    Copy-Item "$redist/*.CRT/*.dll" -Destination $stage
    Copy-Item "$ucrt/*.dll" -Destination $stage
    foreach ($dll in 'msvcp140.dll', 'vcruntime140.dll', 'ucrtbase.dll') { Assert-BundleFile $stage $dll }
    if (Test-BinaryImportsDll $exe 'vcomp140.dll') {
        Copy-Item "$redist/Microsoft.VC*.OpenMP/vcomp140.dll" -Destination $stage
        Assert-BundleFile $stage 'vcomp140.dll'
    }
}
