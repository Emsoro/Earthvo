param(
    [ValidateSet('Debug','Release')]
    [string]$Config = 'Debug',
    [switch]$Run,
    # Static build: /MT CRT + vcpkg static ONNX Runtime + static espeak-ng.
    [switch]$Static,
    # Also build the Werfs unit-test suite.
    [switch]$Tests
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$build = Join-Path $root $(if ($Static) { 'build-static' } else { 'build' })
$wuiRoot = 'D:/Cplusplus/Werfs'

$cmakeArgs = @('-S', $root, '-B', $build, '-A', 'x64',
               "-DEARTHVO_STATIC_RUNTIME=$([bool]$Static)",
               "-DWUI_ROOT=$wuiRoot")

if ($Static) {
    if (-not $env:VCPKG_ROOT) {
        throw 'VCPKG_ROOT is not set; static build requires vcpkg onnxruntime:x64-windows-static.'
    }
    $cmakeArgs += @(
        "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake",
        '-DVCPKG_TARGET_TRIPLET=x64-windows-static',
        '-DUSE_VCPKG_ORT=ON'
    )
} else {
    $cmakeArgs += '-DUSE_VCPKG_ORT=OFF'
}

cmake @cmakeArgs
cmake --build $build --config $Config

if ($Tests) {
    Write-Host '--- Werfs tests ---' -ForegroundColor Cyan
    Push-Location $wuiRoot
    try {
        .\build.ps1 tests
    } finally {
        Pop-Location
    }
}

$exe = Join-Path $build "$Config\Earthvo.exe"
if ($Run -and (Test-Path $exe)) {
    Start-Process -FilePath $exe -WorkingDirectory (Split-Path -Parent $exe)
}
