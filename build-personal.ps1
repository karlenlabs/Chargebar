param(
    [string]$Version = '1.3.1',
    [ValidateRange(1, 64)]
    [int]$Jobs = 8
)

$ErrorActionPreference = 'Stop'
$compilerBin = Join-Path $PSScriptRoot '.toolchain\mingw64\bin'
$make = Join-Path $compilerBin 'mingw32-make.exe'
if (-not (Test-Path -LiteralPath $make -PathType Leaf)) {
    throw 'The local MinGW build tools are missing from .toolchain\mingw64.'
}

$gitExe = (Get-Command git.exe -CommandType Application).Source
$gitRoot = Split-Path (Split-Path $gitExe -Parent) -Parent
$shellBin = Join-Path $gitRoot 'usr\bin'
$shell = Join-Path $shellBin 'sh.exe'
if (-not (Test-Path -LiteralPath $shell -PathType Leaf)) {
    throw 'Git for Windows sh.exe is required by the Makefile.'
}

$originalPath = $env:Path
Push-Location -LiteralPath $PSScriptRoot
try {
    $env:Path = "$compilerBin;$shellBin;$originalPath"
    $makeArgs = @(
        "-j$Jobs"
        ('SHELL=' + $shell.Replace('\', '/'))
        'CXX=g++'
        "VERSION=$Version"
        'CHANNEL=test'
        'LDFLAGS=-municode -mwindows -static -s -Wl,--gc-sections -specs=res/batteryhub-app-manifest.specs'
    )
    & $make @makeArgs
    if ($LASTEXITCODE -ne 0) {
        throw "Chargebar build failed with exit code $LASTEXITCODE."
    }
    # The Makefile (shared with the original BatteryHub) links BatteryHub.exe; ship it as Chargebar.exe.
    Move-Item -LiteralPath (Join-Path $PSScriptRoot 'BatteryHub.exe') -Destination (Join-Path $PSScriptRoot 'Chargebar.exe') -Force
}
finally {
    Pop-Location
    $env:Path = $originalPath
}
