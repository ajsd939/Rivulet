param(
    [string]$BuildDirectory = "",
    [string]$VisualStudioRedistRoot = ""
)

$ErrorActionPreference = "Stop"
$repositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if (-not $BuildDirectory) {
    $BuildDirectory = Join-Path $repositoryRoot "out\build\Release"
}
$BuildDirectory = (Resolve-Path $BuildDirectory).Path
$noticesFile = Join-Path $PSScriptRoot "licenses\THIRD_PARTY_NOTICES.txt"
$iconFile = (Resolve-Path (Join-Path $PSScriptRoot "..\resources\rivulet.ico")).Path
$imageFormatPlugin = Join-Path $repositoryRoot "out\build\vcpkg_installed\x64-windows\Qt6\plugins\imageformats\qico.dll"
$outputDirectory = Join-Path $repositoryRoot "out\installer"
$outputFile = Join-Path $outputDirectory "RivuletSetup.exe"

if (-not (Test-Path $noticesFile -PathType Leaf)) {
    throw "Third-party notices are missing: $noticesFile"
}
if (-not (Test-Path $iconFile -PathType Leaf)) {
    throw "Rivulet icon is missing: $iconFile"
}
if (-not (Test-Path $imageFormatPlugin -PathType Leaf)) {
    throw "Qt's ICO image plugin is missing: $imageFormatPlugin"
}
foreach ($file in @(
    "Rivulet.exe",
    "double-conversion.dll",
    "libcrypto-3-x64.dll",
    "libssl-3-x64.dll",
    "libz.dll",
    "md4c.dll",
    "pcre2-16.dll",
    "Qt6Core.dll",
    "Qt6Gui.dll",
    "Qt6Widgets.dll",
    "torrent-rasterbar.dll",
    "platforms\qwindows.dll"
)) {
    if (-not (Test-Path (Join-Path $BuildDirectory $file) -PathType Leaf)) {
        throw "Required runtime file is missing: $(Join-Path $BuildDirectory $file)"
    }
}

$makensis = Get-Command "makensis.exe" -ErrorAction SilentlyContinue
if ($makensis) {
    $makensisPath = $makensis.Source
} else {
    $makensisPath = Join-Path ${env:ProgramFiles(x86)} "NSIS\makensis.exe"
    if (-not (Test-Path $makensisPath -PathType Leaf)) {
        throw "NSIS was not found. Install NSIS or add makensis.exe to PATH."
    }
}

if (-not $VisualStudioRedistRoot) {
    if ($env:VCToolsRedistDir -and (Test-Path $env:VCToolsRedistDir -PathType Container)) {
        $VisualStudioRedistRoot = $env:VCToolsRedistDir
    } else {
        $VisualStudioRedistRoot = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\18\BuildTools\VC\Redist\MSVC"
    }
}

$crtCandidates = @()
if ((Split-Path $VisualStudioRedistRoot -Leaf) -eq "Microsoft.VC145.CRT") {
    $crtCandidates += $VisualStudioRedistRoot
} else {
    $crtCandidates += Get-ChildItem $VisualStudioRedistRoot -Directory -ErrorAction Stop |
        Sort-Object Name -Descending |
        ForEach-Object { Join-Path $_.FullName "x64\Microsoft.VC145.CRT" }
}
$crtDirectory = $crtCandidates |
    Where-Object { Test-Path (Join-Path $_ "vcruntime140.dll") -PathType Leaf } |
    Select-Object -First 1
if (-not $crtDirectory) {
    throw "The x64 Microsoft.VC145.CRT redistributable files were not found under: $VisualStudioRedistRoot"
}

New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null
$arguments = @(
    "/DAPP_DIR=$BuildDirectory",
    "/DCRT_DIR=$crtDirectory",
    "/DOUTPUT_FILE=$outputFile",
    "/DNOTICES_FILE=$noticesFile",
    "/DICON_FILE=$iconFile",
    "/DIMAGE_FORMAT_PLUGIN_DIR=$(Split-Path $imageFormatPlugin)",
    (Join-Path $PSScriptRoot "Rivulet.nsi")
)
& $makensisPath @arguments
if ($LASTEXITCODE -ne 0) {
    throw "NSIS failed with exit code $LASTEXITCODE"
}

Write-Output "Installer created: $outputFile"
