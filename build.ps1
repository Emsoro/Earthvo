param(
    [ValidateSet('Debug','Release')]
    [string]$Config = 'Debug',
    [switch]$Run
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$build = Join-Path $root 'build'

cmake -S $root -B $build -A x64
cmake --build $build --config $Config

$exe = Join-Path $build "$Config\Earthvo.exe"
if ($Run -and (Test-Path $exe)) {
    Start-Process -FilePath $exe -WorkingDirectory (Split-Path -Parent $exe)
}
