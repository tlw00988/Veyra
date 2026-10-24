# Packages a Windows release of Veyra: the executable is copied into a clean
# folder, the Qt runtime is deployed with windeployqt (including the QML
# modules and, for MinGW builds, the compiler runtime) and the folder is
# zipped.
#
# Run inside a Qt developer shell (MSVC or MinGW) after building:
#
#   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
#   cmake --build build -j
#   dist/windows/package.ps1
param(
    [string]$BuildDir = "build",
    [string]$OutDir = "dist/windows/out"
)

$ErrorActionPreference = "Stop"

$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$exe = Join-Path $repo "$BuildDir/veyra.exe"
if (-not (Test-Path $exe)) {
    throw "veyra.exe was not found at $exe - build it first (cmake --build $BuildDir)."
}

$windeployqt = Get-Command windeployqt -ErrorAction SilentlyContinue
if (-not $windeployqt) {
    throw "windeployqt was not found - run this script from a Qt developer shell."
}

$version = (Select-String -Path (Join-Path $repo "CMakeLists.txt") `
        -Pattern 'project\(Veyra\s+VERSION\s+([0-9.]+)').Matches[0].Groups[1].Value

$staging = Join-Path $repo "$OutDir/veyra"
if (Test-Path $staging) { Remove-Item -Recurse -Force $staging }
New-Item -ItemType Directory -Force -Path $staging | Out-Null

Copy-Item $exe $staging
# --compiler-runtime copies the MinGW DLLs (libgcc, libstdc++); for an MSVC
# build windeployqt skips it on its own. --qmldir makes the QML plugins and
# the Quick Controls style land in the package.
& $windeployqt.Source --release --compiler-runtime --qmldir (Join-Path $repo "qml") `
    (Join-Path $staging "veyra.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed with exit code $LASTEXITCODE." }

# A portable build: the launcher keeps its data next to veyra.exe when the
# folder is writable (see Paths::portableRoot).
New-Item -ItemType Directory -Force -Path (Join-Path $repo $OutDir) | Out-Null
$zip = Join-Path $repo "$OutDir/veyra-$version-windows-x64.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
Compress-Archive -Path (Join-Path $staging "*") -DestinationPath $zip

Write-Host "Package written to $zip"
