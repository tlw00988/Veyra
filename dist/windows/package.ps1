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
# Ninja puts veyra.exe into the build root, the Visual Studio generator into
# a per-configuration folder below it. Release layouts win over Debug.
$exeCandidates = @("veyra.exe", "Release/veyra.exe", "RelWithDebInfo/veyra.exe",
                   "Debug/veyra.exe") |
    ForEach-Object { Join-Path $repo "$BuildDir/$_" } |
    Where-Object { Test-Path $_ }
$exe = $exeCandidates | Select-Object -First 1
if (-not $exe) {
    throw "veyra.exe was not found below $BuildDir - build it first (cmake --build $BuildDir --config Release)."
}
$config = if ($exe -like "*\Debug\*") { "debug" } else { "release" }
Write-Host "Packaging $exe"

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
& $windeployqt.Source --$config --compiler-runtime --qmldir (Join-Path $repo "qml") `
    (Join-Path $staging "veyra.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed with exit code $LASTEXITCODE." }

# A portable build: the launcher keeps its data next to veyra.exe when the
# folder is writable (see Paths::portableRoot).
New-Item -ItemType Directory -Force -Path (Join-Path $repo $OutDir) | Out-Null
$zip = Join-Path $repo "$OutDir/veyra-$version-windows-x64.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
Compress-Archive -Path (Join-Path $staging "*") -DestinationPath $zip

Write-Host "Package written to $zip"
