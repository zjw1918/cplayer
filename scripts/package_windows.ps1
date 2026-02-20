param(
    [Parameter(Mandatory = $true)] [string] $BinDir,
    [Parameter(Mandatory = $true)] [string] $DistDir,
    [Parameter(Mandatory = $true)] [string] $DistWindowsDir,
    [Parameter(Mandatory = $true)] [string] $DistZip,
    [Parameter(Mandatory = $true)] [string] $SdlLicense,
    [Parameter(Mandatory = $true)] [string] $FfmpegLicense,
    [Parameter(Mandatory = $true)] [string] $WindowsReadme
)

$ErrorActionPreference = "Stop"

if (Test-Path $DistWindowsDir) {
    Remove-Item $DistWindowsDir -Recurse -Force
}

if (-not (Test-Path $DistDir)) {
    New-Item -ItemType Directory -Path $DistDir | Out-Null
}

New-Item -ItemType Directory -Path $DistWindowsDir -Force | Out-Null

$runtimeFiles = @(
    "cplayer.exe",
    "SDL3.dll",
    "avformat-62.dll",
    "avcodec-62.dll",
    "swscale-9.dll",
    "swresample-6.dll",
    "avutil-60.dll"
)

foreach ($file in $runtimeFiles) {
    Copy-Item (Join-Path $BinDir $file) $DistWindowsDir -Force
}

if (Test-Path $SdlLicense) {
    Copy-Item $SdlLicense (Join-Path $DistWindowsDir "SDL3-LICENSE.txt") -Force
}

if (Test-Path $FfmpegLicense) {
    Copy-Item $FfmpegLicense (Join-Path $DistWindowsDir "FFmpeg-LICENSE.txt") -Force
}

if (Test-Path $WindowsReadme) {
    Copy-Item $WindowsReadme (Join-Path $DistWindowsDir "README-windows.md") -Force
}

if (Test-Path $DistZip) {
    Remove-Item $DistZip -Force
}

Compress-Archive -Path (Join-Path $DistWindowsDir "*") -DestinationPath $DistZip -Force
