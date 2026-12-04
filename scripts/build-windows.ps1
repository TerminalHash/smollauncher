#Requires -Version 5.1
<#
.SYNOPSIS
    Build SmolLauncher on Windows and optionally deploy a runnable folder.

.DESCRIPTION
    Runs qmake with the Qt installation given by -QtDir (or qmake.exe from PATH),
    builds with the make tool matching the Qt kit (nmake/jom for MSVC,
    mingw32-make for MinGW), runs the tests, and uses windeployqt to collect the
    Qt runtime into dist-windows.

    toml++ is header-only. Pass -TomlPlusPlusDir or install it with vcpkg
    (vcpkg install tomlplusplus:x64-windows); the script also looks in
    %VCPKG_ROOT%\installed\x64-windows\include.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts\build-windows.ps1 `
        -QtDir C:\Qt\6.12.1\mingw_64

.EXAMPLE
    # From a "x64 Native Tools Command Prompt for VS 2022" with Qt on PATH
    powershell -ExecutionPolicy Bypass -File scripts\build-windows.ps1 `
        -TomlPlusPlusDir C:\deps\tomlplusplus\include -SkipTests
#>
[CmdletBinding()]
param(
    [string]$QtDir,
    [string]$BuildDir = "build-windows",
    [string]$DistDir = "dist-windows",
    [string]$TomlPlusPlusDir,
    [switch]$SkipTests,
    [switch]$SkipDeploy
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$buildPath = Join-Path $root $BuildDir
$distPath = Join-Path $root $DistDir

function Resolve-Qmake {
    param([string]$Dir)

    if ($Dir) {
        foreach ($candidate in @((Join-Path $Dir "bin\qmake.exe"), (Join-Path $Dir "qmake.exe"))) {
            if (Test-Path $candidate) { return (Resolve-Path $candidate).Path }
        }
        throw "qmake.exe was not found in '$Dir'. Point -QtDir at the Qt kit directory (for example C:\Qt\6.12.1\mingw_64)."
    }

    foreach ($name in @("qmake.exe", "qmake6.exe")) {
        $command = Get-Command $name -ErrorAction SilentlyContinue
        if ($command) { return $command.Source }
    }

    throw "qmake.exe is not on PATH. Pass -QtDir or run this from a Qt developer prompt."
}

function Resolve-Make {
    param([string]$Spec)

    if ($Spec -like "win32-g++*") {
        foreach ($name in @("mingw32-make.exe", "mingw32-make")) {
            $command = Get-Command $name -ErrorAction SilentlyContinue
            if ($command) { return $command }
        }
        throw "mingw32-make was not found. Add the Qt kit's MinGW bin directory to PATH."
    }

    if ($Spec -like "win32-msvc*") {
        foreach ($name in @("jom.exe", "nmake.exe")) {
            $command = Get-Command $name -ErrorAction SilentlyContinue
            if ($command) { return $command }
        }
        throw "nmake was not found. Run this from a 'x64 Native Tools Command Prompt for VS' or add the MSVC tools to PATH."
    }

    throw "Unsupported qmake spec '$Spec'."
}

function Invoke-Checked {
    param([string]$What, [scriptblock]$Command)

    & $Command
    if ($LASTEXITCODE -ne 0) {
        throw "$What failed with exit code $LASTEXITCODE."
    }
}

Push-Location $root
try {
    $qmake = Resolve-Qmake $QtDir
    $qtBin = Split-Path -Parent $qmake
    $env:PATH = "$qtBin;$env:PATH"

    $qtVersion = (& $qmake -query QT_VERSION).Trim()
    $spec = (& $qmake -query QMAKE_SPEC).Trim()
    if (-not $qtVersion) { throw "Could not query the Qt version from '$qmake'." }
    if ([version]$qtVersion -lt [version]"6.7") {
        throw "Qt 6.7 or newer is required (found $qtVersion)."
    }
    Write-Host "Qt $qtVersion ($spec) from $qtBin"

    $make = Resolve-Make $spec
    $makeDir = Split-Path -Parent $make.Source
    $env:PATH = "$makeDir;$env:PATH"
    $makeName = [System.IO.Path]::GetFileNameWithoutExtension($make.Source)
    Write-Host "make: $($make.Source)"

    $toml = $TomlPlusPlusDir
    if (-not $toml) {
        $candidates = @()
        if ($env:VCPKG_ROOT) { $candidates += (Join-Path $env:VCPKG_ROOT "installed\x64-windows\include") }
        if ($env:VCPKG_INSTALLATION_ROOT) { $candidates += (Join-Path $env:VCPKG_INSTALLATION_ROOT "installed\x64-windows\include") }
        $candidates += "C:\vcpkg\installed\x64-windows\include"
        foreach ($candidate in $candidates) {
            if (Test-Path (Join-Path $candidate "toml++\toml.hpp")) { $toml = $candidate; break }
        }
    }

    if ($toml) {
        if (-not (Test-Path (Join-Path $toml "toml++\toml.hpp"))) {
            throw "'$toml' does not contain toml++\toml.hpp."
        }
        $toml = $toml.Replace("\", "/")
        $env:TOMLPLUSPLUS_INCLUDE = $toml
        Write-Host "toml++: $toml"
    } else {
        Write-Warning "toml++ headers were not found. Install them (vcpkg install tomlplusplus:x64-windows) or pass -TomlPlusPlusDir."
    }

    New-Item -ItemType Directory -Force $buildPath | Out-Null
    Push-Location $buildPath
    try {
        Invoke-Checked "qmake" { & $qmake "..\SmolLauncher.pro" }
        if ($makeName -eq "nmake") {
            Invoke-Checked "nmake" { & $make }
        } else {
            Invoke-Checked $makeName { & $make "-j$($env:NUMBER_OF_PROCESSORS)" }
        }

        $exe = Join-Path $buildPath "smollauncher.exe"
        if (-not (Test-Path $exe)) { throw "Build finished but '$exe' is missing." }

        if (-not $SkipTests) {
            $testBuild = Join-Path $buildPath "tests"
            New-Item -ItemType Directory -Force $testBuild | Out-Null
            Push-Location $testBuild
            try {
                Invoke-Checked "qmake (tests)" { & $qmake "..\..\tests\tests.pro" }
                if ($makeName -eq "nmake") {
                    Invoke-Checked "nmake (tests)" { & $make }
                } else {
                    Invoke-Checked "$makeName (tests)" { & $make "-j$($env:NUMBER_OF_PROCESSORS)" }
                }

                $env:QT_QPA_PLATFORM = "offscreen"
                $env:QT_PLUGIN_PATH = Join-Path (Split-Path -Parent $qtBin) "plugins"
                foreach ($name in @("desktopentry", "commandline", "configfile", "editor")) {
                    $testExe = Join-Path $testBuild "$name\tst_$name.exe"
                    if (-not (Test-Path $testExe)) { throw "Test executable '$testExe' is missing." }
                    Invoke-Checked "$name tests" { & $testExe }
                }
            } finally {
                Remove-Item Env:\QT_QPA_PLATFORM -ErrorAction SilentlyContinue
                Remove-Item Env:\QT_PLUGIN_PATH -ErrorAction SilentlyContinue
                Pop-Location
            }
        }
    } finally {
        Pop-Location
    }

    if (-not $SkipDeploy) {
        New-Item -ItemType Directory -Force $distPath | Out-Null
        Copy-Item (Join-Path $buildPath "smollauncher.exe") $distPath -Force
        foreach ($doc in @("README.md", "LICENSE")) {
            $source = Join-Path $root $doc
            if (Test-Path $source) { Copy-Item $source $distPath -Force }
        }

        $windeployqt = Join-Path $qtBin "windeployqt.exe"
        if (-not (Test-Path $windeployqt)) { throw "windeployqt.exe was not found in '$qtBin'." }
        Invoke-Checked "windeployqt" {
            & $windeployqt --release --compiler-runtime --dir $distPath (Join-Path $distPath "smollauncher.exe")
        }
        Write-Host "Deployed to $distPath"
    }

    Write-Host "Built $exe"
} finally {
    Pop-Location
}
