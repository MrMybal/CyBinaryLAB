[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $BuildDirectory,
    [Parameter(Mandatory)] [string] $CyInstallerSource,
    [Parameter(Mandatory)] [string] $OutputDirectory,
    [string] $EngineDirectory,
    [string] $CMake = 'cmake',
    [string] $SigningKey = (Join-Path $env:LOCALAPPDATA 'CyInstaller/PublisherKeys/CyBinaryLab/publisher.key'),
    [string] $Changelog = (Join-Path $PSScriptRoot '../CHANGELOG.md'),
    [string] $PreviousUpdate
)

$ErrorActionPreference = 'Stop'
$project = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$build = (Resolve-Path -LiteralPath $BuildDirectory).Path
$source = (Resolve-Path -LiteralPath $CyInstallerSource).Path
if (-not $EngineDirectory) { $EngineDirectory = Join-Path $source 'build/bin/Release' }
$engine = (Resolve-Path -LiteralPath $EngineDirectory).Path
$cli = Join-Path $engine 'cyinstall.exe'
$key = (Resolve-Path -LiteralPath $SigningKey).Path
if ($key.StartsWith(($project.TrimEnd('\') + '\'), [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Keep the CyBinaryLab signing key outside the source repository.'
}
if (-not (Test-Path -LiteralPath (Join-Path $engine 'cyinstall-ui.exe') -PathType Leaf)) {
    throw 'Use a matching CyInstaller CLI and UI in the same directory.'
}

$manifest = Join-Path $PSScriptRoot 'cyinstaller.json'
& $cli manifest validate $manifest
if ($LASTEXITCODE -ne 0) { throw "CyInstaller manifest validation failed ($LASTEXITCODE)." }
$stage = Join-Path $build ('cyinstaller-stage-' + [Guid]::NewGuid().ToString('N'))
try {
    $install = Join-Path $stage 'install'
    & $CMake --install $build --config Release --prefix $install
    if ($LASTEXITCODE -ne 0) { throw "CyBinaryLab installation staging failed ($LASTEXITCODE)." }

    $payload = Join-Path $stage 'payload'
    New-Item -ItemType Directory -Path $payload | Out-Null
    foreach ($component in 'bin', 'LICENCES', 'share') {
        Copy-Item -LiteralPath (Join-Path $install $component) -Destination $payload -Recurse
    }
    $notices = Join-Path $payload 'LICENCES/CyInstaller'
    Copy-Item -LiteralPath (Join-Path $source 'licenses') -Destination $notices -Recurse
    Copy-Item -LiteralPath (Join-Path $source 'LICENSE') -Destination (Join-Path $notices 'CyInstaller-MIT.txt')

    $version = (& (Join-Path $payload 'bin/CyBinaryLab.exe') --version | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $version -notmatch '^\d+\.\d+\.\d+$') {
        throw 'Cannot read the application version from the staged executable.'
    }
    $arguments = @('release', '--manifest', $manifest, '--changelog', $Changelog,
        '--app-dir', $payload, '--version', $version, '--platform', 'win-x64',
        '--out', $OutputDirectory, '--key', $key, '--no-websetup')
    if ($PreviousUpdate) { $arguments += @('--previous', (Resolve-Path -LiteralPath $PreviousUpdate).Path) }
    & $cli @arguments
    if ($LASTEXITCODE -ne 0) { throw "CyInstaller release failed ($LASTEXITCODE)." }
} finally {
    if (Test-Path -LiteralPath $stage -PathType Container) {
        $directory = Get-Item -LiteralPath $stage -Force
        if ($directory.FullName -eq $stage -and $directory.Parent.FullName -eq $build -and
            -not ($directory.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            Remove-Item -LiteralPath $stage -Recurse -Force
        }
    }
}
