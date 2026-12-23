[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $Tag,
    [string] $OutputDir = 'dist',
    [string] $TargetName = 'TransAI.exe',
    [string] $Qt6_DIR = $env:QT_ROOT_DIR,
    [string[]] $BuildDirs = @('build'),
    [switch] $KeepZip,
    [switch] $SmokeTest
)
$ErrorActionPreference = 'Stop'

function Resolve-IsccPath {
    $cmd = Get-Command iscc -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($cmd) { return $cmd.Source }
    foreach ($candidate in @(
        (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'),
        'C:\Program Files (x86)\Inno Setup 6\ISCC.exe',
        'C:\Program Files\Inno Setup 6\ISCC.exe'
    )) {
        if (Test-Path -LiteralPath $candidate) { return $candidate }
    }
    throw 'Inno Setup 6 (ISCC.exe) was not found. Install Inno Setup 6 or add ISCC.exe to PATH.'
}

$iscc = Resolve-IsccPath
$outFull = (New-Item -ItemType Directory -Force $OutputDir).FullName
$numericVersion = ($Tag -replace '^[vV]', '') -replace '[^0-9.].*$', ''
if ($numericVersion -notmatch '^\d+\.\d+\.\d+$') {
    $numericVersion = '1.0.0'
}

$tempRoot = Join-Path ([IO.Path]::GetTempPath()) ("transai-inno-" + [guid]::NewGuid().ToString('N'))
$archiveBase = Join-Path $tempRoot "TransAI-$Tag-win64"
$archiveZip = "$archiveBase.zip"
$installerBase = "TransAI-$Tag-win64-setup"
$installerExe = Join-Path $outFull "$installerBase.exe"

try {
    New-Item -ItemType Directory -Force $tempRoot | Out-Null

    # 1) Build & verify the complete self-contained Qt + OCR + license payload
    #    using the existing MinGW publishing pipeline.
    & "$PSScriptRoot/windows-mingw-publish.ps1" `
        -archiveName $archiveBase `
        -targetName $TargetName `
        -Qt6_DIR $Qt6_DIR `
        -BuildDirs $BuildDirs
    if ($LASTEXITCODE -ne 0) { throw "windows-mingw-publish.ps1 failed (exit $LASTEXITCODE)" }

    $verifyParams = @{
        Archive   = $archiveZip
        SmokeTest = [bool]$SmokeTest
    }
    & "$PSScriptRoot/verify-windows-archive.ps1" @verifyParams
    if ($LASTEXITCODE -ne 0) { throw "verify-windows-archive.ps1 failed (exit $LASTEXITCODE)" }

    # 2) Compile the verified payload directory into a single LZMA2 Inno Setup .exe installer.
    if (Test-Path -LiteralPath $installerExe) { Remove-Item -Force -LiteralPath $installerExe }
    $issPath = Join-Path $PSScriptRoot 'windows-installer.iss'
    Write-Host "Compiling Windows installer via $iscc ..."
    & $iscc `
        "/DAppVersion=$numericVersion" `
        "/DAppTag=$Tag" `
        "/DSourceDir=$archiveBase" `
        "/DOutputDir=$outFull" `
        "/DOutputBaseName=$installerBase" `
        $issPath
    if ($LASTEXITCODE -ne 0) { throw "ISCC.exe failed (exit $LASTEXITCODE)" }
    if (-not (Test-Path -LiteralPath $installerExe)) {
        throw "Expected installer was not produced: $installerExe"
    }

    if ($KeepZip) {
        Copy-Item -LiteralPath $archiveZip -Destination (Join-Path $outFull "TransAI-$Tag-win64.zip") -Force
    }

    $sizeMB = [math]::Round((Get-Item -LiteralPath $installerExe).Length / 1MB, 1)
    Write-Host "Created Windows installer: $installerExe ($sizeMB MB)"
} finally {
    if (Test-Path -LiteralPath $tempRoot) {
        Remove-Item -Recurse -Force -LiteralPath $tempRoot -ErrorAction SilentlyContinue
    }
}
