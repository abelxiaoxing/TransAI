[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $Archive,
    # Opt in on a disposable Windows profile. Launching uses the real user's
    # settings and command pipe; ordinary archive inspection must not do that.
    [switch] $SmokeTest
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/release-assets.ps1"

$temp = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
$root = Join-Path $temp ([IO.Path]::GetFileNameWithoutExtension($Archive))
$first = $second = $errors = $secondErrors = $null
try {
    Expand-Archive -LiteralPath $Archive -DestinationPath $temp
    Assert-BundleFile $root 'TransAI.exe'
    Assert-QtDeployment $root
    foreach ($name in $script:LicenseFiles) { Assert-BundleFile $root "licenses/$name" }
    $models = "$root/ocr/models"
    Assert-OcrModelsPresent $models
    if (@(Get-ChildItem -LiteralPath $models -Force).Count -ne $script:OcrModelFiles.Count) { throw "Unexpected files in $models" }
    if (-not $SmokeTest) { return }

    # Only the child gets this environment. No SDK, QML import overrides,
    # compiler PATH or source/build working directory may rescue a broken zip.
    $start = [Diagnostics.ProcessStartInfo]::new("$root/TransAI.exe")
    $start.UseShellExecute = $false
    $start.WorkingDirectory = $root
    $start.RedirectStandardError = $true
    $start.Environment.Clear()
    foreach ($key in 'SystemRoot', 'WINDIR', 'TEMP', 'TMP', 'USERPROFILE', 'LOCALAPPDATA', 'APPDATA') {
        $start.Environment[$key] = [Environment]::GetEnvironmentVariable($key)
    }
    $start.Environment['PATH'] = "$env:SystemRoot\System32;$env:SystemRoot"
    $start.Environment['QT_QPA_PLATFORM'] = 'windows'
    $start.Environment['QT_QUICK_BACKEND'] = 'software'
    $start.Environment['QT_FORCE_STDERR_LOGGING'] = '1'

    $first = [Diagnostics.Process]::Start($start)
    $errors = $first.StandardError.ReadToEndAsync()
    $timer = [Diagnostics.Stopwatch]::StartNew()
    do {
        if ($first.WaitForExit(200)) {
            # STATUS_DLL_NOT_FOUND occurs before Qt or main() can log. Show
            # unresolved imports from the extracted payload, not the build tree.
            $objdump = Get-Command objdump.exe -CommandType Application -TotalCount 1 -ErrorAction SilentlyContinue
            if ($first.ExitCode -eq -1073741515 -and $objdump) {
                foreach ($file in Get-ChildItem -LiteralPath $root -File | Where-Object Extension -in '.exe', '.dll') {
                    foreach ($line in (& $objdump.Source -p $file.FullName | Select-String '^\s*DLL Name:\s*(.+)$')) {
                        $dll = $line.Matches[0].Groups[1].Value.Trim()
                        if ($dll -notmatch '^(api|ext)-ms-' -and -not (Test-Path -LiteralPath "$root/$dll") -and
                            -not (Test-Path -LiteralPath "$env:SystemRoot/System32/$dll")) {
                            Write-Warning "$($file.Name) requires missing $dll"
                        }
                    }
                }
            }
            throw "Primary instance exited: $($first.ExitCode)"
        }
        $first.Refresh()
        if ($first.MainWindowTitle -eq 'TransAI') { break }
        if ($timer.Elapsed.TotalSeconds -ge 30) { throw 'QML did not show the TransAI window' }
    } while ($true)

    $start.Arguments = '--background'
    $second = [Diagnostics.Process]::Start($start)
    $secondErrors = $second.StandardError.ReadToEndAsync()
    if (-not $second.WaitForExit(15000)) { throw 'Second instance did not forward --background' }
    if ($second.ExitCode -ne 0 -or $first.HasExited) { throw "Single-instance smoke failed (second exit: $($second.ExitCode))" }
} finally {
    try {
        foreach ($p in $second, $first) {
            if ($p -and -not $p.HasExited) {
                $p.Kill()
                if (-not $p.WaitForExit(5000)) { throw 'Timed out stopping smoke-test process' }
            }
        }
        # Drain both redirected streams before disposing their processes.
        $log = foreach ($task in $errors, $secondErrors) {
            if ($task) {
                if (-not $task.Wait(5000)) { throw 'Timed out collecting application diagnostics' }
                $task.Result
            }
        }
        $log | Out-Host
    } finally {
        foreach ($p in $second, $first) { if ($p) { $p.Dispose() } }
        if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Recurse -Force }
    }
}
if ($log -match 'failed to load component|module .* is not installed|ReferenceError:|TypeError:|Unable to assign|Cannot assign') {
    throw 'QML errors in the extracted application'
}
