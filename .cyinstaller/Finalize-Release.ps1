[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $WindowsRelease,
    [Parameter(Mandatory)] [string] $LinuxRelease,
    [Parameter(Mandatory)] [string] $CyInstaller,
    [Parameter(Mandatory)] [string] $OutputDirectory,
    [string] $PreviousUpdate
)

$ErrorActionPreference = 'Stop'
$project = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$manifest = Join-Path $PSScriptRoot 'cyinstaller.json'
$engine = (Resolve-Path -LiteralPath $CyInstaller).Path
$versionMatch = [regex]::Match([IO.File]::ReadAllText((Join-Path $project 'CMakeLists.txt')), 'project\(CyBinaryLab VERSION (\d+\.\d+\.\d+)')
if (-not $versionMatch.Success) { throw 'Cannot read the project version.' }
$version = $versionMatch.Groups[1].Value
$output = [IO.Path]::GetFullPath($OutputDirectory)
if ((Test-Path -LiteralPath $output) -and (Get-ChildItem -LiteralPath $output -Force | Select-Object -First 1)) {
    throw 'Use a new, empty output directory to avoid stale release files.'
}
New-Item -ItemType Directory -Path $output -Force | Out-Null
$manifestHash = (Get-FileHash -LiteralPath $manifest -Algorithm SHA256).Hash
foreach ($inputDirectory in $WindowsRelease, $LinuxRelease) {
    $inputPath = (Resolve-Path -LiteralPath $inputDirectory).Path
    if ((Get-FileHash -LiteralPath (Join-Path $inputPath 'cyinstaller.json') -Algorithm SHA256).Hash -ne $manifestHash) {
        throw "The platform release does not use the common manifest: $inputPath"
    }
    $metadata = Get-Content -Raw -LiteralPath (Join-Path $inputPath 'update.json') | ConvertFrom-Json
    if ($metadata.version -ne $version -or $metadata.app_id -ne 'mrmybal.cybinarylab') {
        throw "Unexpected release identity or version: $inputPath"
    }
    foreach ($file in Get-ChildItem -LiteralPath $inputPath -File) {
        if ($file.Name -match '^CyBinaryLab-[\d.]+-(win|linux)-x64(?:-portable(?:-payload)?)?\.zip$|^CyBinaryLab-[\d.]+-(?:win-x64-setup\.exe|linux-x64-setup\.run|linux-x64\.deb)$|^cyinstall-(win|linux)-x64\.zip$') {
            Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $output $file.Name)
        }
    }
}
Copy-Item -LiteralPath $manifest -Destination (Join-Path $output 'cyinstaller.json')
$arguments = @('release-manifest', '--manifest', $manifest, '--changelog', (Join-Path $project 'CHANGELOG.md'),
    '--version', $version, '--assets', $output)
if ($PreviousUpdate) { $arguments += @('--previous', (Resolve-Path -LiteralPath $PreviousUpdate).Path) }
& $engine @arguments
if ($LASTEXITCODE -ne 0) { throw 'Cannot generate the combined update manifest.' }
$update = Join-Path $output 'update.json'
$metadata = Get-Content -Raw -LiteralPath $update | ConvertFrom-Json
foreach ($platform in 'win-x64', 'linux-x64') {
    foreach ($kind in 'payload', 'engine', 'setup', 'portable', 'portable_payload') {
        if (-not $metadata.assets.$platform.$kind) { throw "Missing $kind for $platform" }
    }
}
if (-not $metadata.assets.'linux-x64'.deb) { throw 'Missing Linux Debian package.' }
if ((Get-Content -Raw -LiteralPath $manifest | ConvertFrom-Json).signing.mode -ne 'github') {
    throw 'This pipeline requires explicit GitHub trust mode.'
}
$sums = foreach ($file in Get-ChildItem -LiteralPath $output -File | Sort-Object Name) {
    '{0}  {1}' -f (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant(), $file.Name
}
[IO.File]::WriteAllText((Join-Path $output 'SHA256SUMS.txt'), ($sums -join "`n") + "`n", [Text.UTF8Encoding]::new($false))
Write-Output "Prepared Windows/Linux GitHub-mode release $version in $output"
