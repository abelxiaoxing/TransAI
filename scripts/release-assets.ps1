# Shared release-asset handling for the packaging scripts.
#
# The third-party license texts live in LICENSES/ (see LICENSES/README.md) and
# have to travel with every archive: QHotkey/ncnn are statically linked, the
# PP-OCR weights are redistributed, Qt is linked under the LGPL and the OpenMP
# runtime (libgomp/vcomp) is an OpenMP-enabled ncnn dependency. Missing texts are
# a compliance bug, so packaging aborts rather than shipping without them.
#
. "$PSScriptRoot/ocr-models.ps1"

$script:LicenseFiles = @(
    'QHotkey-BSD-3-Clause.txt',
    'ncnn-BSD-3-Clause.txt',
    'PP-OCR-Apache-2.0.txt',
    'Qt-LGPL-3.0.txt',
    'GPL-3.0.txt',
    'GCC-Runtime-Library-Exception-3.1.txt'
)

function Copy-LicenseFiles {
    param(
        [Parameter(Mandatory = $true)][string] $Destination,
        [string] $LicenseDir = (Join-Path (Get-Location) 'LICENSES')
    )
    $missing = $script:LicenseFiles | Where-Object {
        $path = Join-Path $LicenseDir $_
        -not (Test-Path $path) -or (Get-Item $path).Length -eq 0
    }
    if ($missing) {
        throw ("{0} is missing license texts (missing or empty: {1}). See LICENSES/README.md." -f $LicenseDir, ($missing -join ', '))
    }
    New-Item -ItemType Directory -Force $Destination | Out-Null
    Copy-Item (Join-Path $LicenseDir '*') $Destination
}

# True when the built executable actually imports $DllName. Used for the OpenMP
# runtime (libgomp-1.dll on MinGW, vcomp140.dll on MSVC): the bundled OCR backend
# links ncnn with OpenMP (CMakeLists `NCNN_OPENMP`), and a missing runtime means
# the app dies at launch with no OCR at all — but a build without OpenMP must not
# be blocked by a check for a DLL it never needs. The PE import table stores the
# DLL name as plain ASCII, so scanning the file avoids depending on
# dumpbin/objdump being on PATH.
function Test-BinaryImportsDll {
    param(
        [Parameter(Mandatory = $true)][string] $Path,
        [Parameter(Mandatory = $true)][string] $DllName
    )
    $text = [System.Text.Encoding]::ASCII.GetString([System.IO.File]::ReadAllBytes($Path))
    # A missed import ships an application that cannot start.
    return $text.IndexOf($DllName, [System.StringComparison]::OrdinalIgnoreCase) -ge 0
}

function Assert-BundleFile($Root, $RelativePath) {
    $file = Get-Item -LiteralPath (Join-Path $Root $RelativePath) -ErrorAction SilentlyContinue
    if (-not ($file -is [IO.FileInfo]) -or $file.Length -eq 0) { throw "Missing or empty: $Root/$RelativePath" }
}

function Assert-QtDeployment($Root) {
    foreach ($file in 'Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Network.dll', 'Qt6Qml.dll', 'Qt6Quick.dll',
                      'Qt6QuickControls2.dll', 'qml/QtQuick/Controls/qtquickcontrols2plugin.dll',
                      'plugins/platforms/qwindows.dll', 'plugins/imageformats/qjpeg.dll',
                      'plugins/tls/qschannelbackend.dll', 'qt.conf') {
        Assert-BundleFile $Root $file
    }
    foreach ($module in 'QtQml', 'QtQuick', 'QtQuick/Window', 'QtQuick/Layouts', 'QtQuick/Controls', 'Qt/labs/platform') {
        Assert-BundleFile $Root "qml/$module/qmldir"
    }
}

function Publish-WindowsArchive($ArchiveName, $TargetName, [string[]] $BuildDirs, $QtRoot, [scriptblock] $CopyRuntime) {
    $leaf = if ($TargetName.EndsWith('.exe', [StringComparison]::OrdinalIgnoreCase)) { $TargetName } else { "$TargetName.exe" }
    $exe = $BuildDirs | ForEach-Object { Get-Item -LiteralPath (Join-Path $_ $leaf) -ErrorAction SilentlyContinue } |
        Select-Object -First 1
    if (-not $exe) { throw "No $leaf in $($BuildDirs -join ' or '); build Release first" }
    if (Test-Path -LiteralPath "$ArchiveName.zip") { throw "Archive already exists: $ArchiveName.zip" }
    # No -Force: never merge this deployment with an old (or interrupted) one.
    $stage = (New-Item -ItemType Directory $ArchiveName -ErrorAction Stop).FullName
    # Publish on the destination volume only after compression succeeds.
    $partial = Join-Path ([IO.Path]::GetDirectoryName($stage)) ([guid]::NewGuid().ToString() + '.zip')
    try {
        Copy-Item -LiteralPath $exe.FullName -Destination $stage
        Get-ChildItem -LiteralPath $exe.DirectoryName -Filter *.dll -File | Copy-Item -Destination $stage
        $stagedExe = Join-Path $stage $exe.Name
        Assert-BundleFile $stage $exe.Name
        # An explicit Qt kit must supply its own tools (and DLL ABI). Only
        # use PATH when the caller did not select a kit.
        $deploy = if ($QtRoot) { Join-Path $QtRoot 'bin/windeployqt.exe' }
                  else { (Get-Command windeployqt -CommandType Application -TotalCount 1).Source }
        & $deploy --release --qmldir "$PSScriptRoot/../qml" --plugindir "$stage/plugins" --qml-deploy-dir "$stage/qml" --include-plugins 'qjpeg,qschannelbackend' --no-translations --compiler-runtime $stagedExe
        if ($LASTEXITCODE -ne 0) { throw "windeployqt failed (exit $LASTEXITCODE)" }
        Set-Content -LiteralPath "$stage/qt.conf" -Encoding ascii -Value '[Paths]', 'Prefix=.', 'Plugins=plugins', 'QmlImports=qml'
        Assert-QtDeployment $stage
        & $CopyRuntime $stage $stagedExe
        Get-ChildItem $stage -Recurse -File -Include *.qmlc, *.ilk, *.exp, *.lib, *.pdb | Remove-Item -Force
        Copy-OcrModelsTo -Destination "$stage/ocr/models"
        Copy-LicenseFiles -Destination "$stage/licenses"
        foreach ($name in $script:LicenseFiles) { Assert-BundleFile "$stage/licenses" $name }
        Compress-Archive -LiteralPath $stage -DestinationPath $partial
        [IO.File]::Move($partial, "$stage.zip")
    } catch {
        Remove-Item -LiteralPath $stage -Recurse -Force
        throw
    } finally {
        if (Test-Path -LiteralPath $partial) { Remove-Item -LiteralPath $partial -Force }
    }
}
