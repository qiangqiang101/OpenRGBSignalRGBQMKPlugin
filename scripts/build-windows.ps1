#-----------------------------------------------------------#
# Builds, tests and zips the Windows plugin with MSVC 2022  #
# and Qt 6.8.3, like official OpenRGB. Qt comes from        #
# OpenRGB's Qt packages (Qt has no 32-bit MSVC Qt 6         #
# builds) unless -QtDir is given.                           #
#                                                           #
# Usage: scripts/build-windows.ps1 -Arch x64|x86 -Name <n>  #
#   Writes dist/<n>.zip                                     #
#                                                           #
#   SPDX-License-Identifier: GPL-2.0-or-later               #
#-----------------------------------------------------------#
param(
    [Parameter(Mandatory = $true)][ValidateSet('x64', 'x86')][string]$Arch,
    [Parameter(Mandatory = $true)][string]$Name,
    [string]$QtDir = ''
)

$ErrorActionPreference = 'Stop'

$BuildType  = if ($env:BUILD_TYPE) { $env:BUILD_TYPE } else { 'Release' }
$CMakeArch  = if ($Arch -eq 'x86') { 'Win32' } else { 'x64' }
$BuildDir   = "build/ci-windows-$Arch"

function Invoke-Checked([string]$What, [scriptblock]$Command)
{
    & $Command
    if ($LASTEXITCODE -ne 0) { throw "$What failed (exit code $LASTEXITCODE)" }
}

#-----------------------------------------------------------#
# CMake: use the one on PATH, else the one in Visual Studio #
#-----------------------------------------------------------#
if (-not (Get-Command cmake -ErrorAction SilentlyContinue))
{
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs      = & $vswhere -latest -products * -property installationPath
    $env:Path = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;$env:Path"
}

#-----------------------------------------------------------#
# Qt 6.8.3 from OpenRGB's Qt packages                       #
#-----------------------------------------------------------#
if (-not $QtDir)
{
    $package = if ($Arch -eq 'x86') { 'qt-6.8.3-base-tools-core5compat-msvc2022.7z' } else { 'qt-6.8.3-base-tools-core5compat-msvc2022-64.7z' }
    $folder  = if ($Arch -eq 'x86') { 'msvc2022' } else { 'msvc2022_64' }
    $QtDir   = "C:\Qt\6.8.3\$folder"

    if (-not (Test-Path "$QtDir\lib\cmake\Qt6"))
    {
        $sevenZip = (Get-Command 7z -ErrorAction SilentlyContinue).Source

        if (-not $sevenZip -and (Test-Path "$env:ProgramFiles\7-Zip\7z.exe")) { $sevenZip = "$env:ProgramFiles\7-Zip\7z.exe" }

        if (-not $sevenZip)
        {
            Invoke-Checked 'Installing 7-Zip' { choco install 7zip.portable -y --no-progress }
            $sevenZip = (Get-Command 7z).Source
        }

        Invoke-WebRequest "https://gitlab.com/OpenRGBDevelopers/OpenRGB-Qt-Packages/-/raw/master/$package" -OutFile "$env:TEMP\$package"
        Invoke-Checked 'Extracting Qt' { & $sevenZip x "$env:TEMP\$package" -oC:\Qt\6.8.3 -y | Out-Null }
    }
}

#-----------------------------------------------------------#
# Build and test                                            #
#-----------------------------------------------------------#
Invoke-Checked 'CMake configuration' { cmake -S . -B $BuildDir -G 'Visual Studio 17 2022' -A $CMakeArch "-DCMAKE_PREFIX_PATH=$QtDir" -DSIGNALRGB_QMK_BUILD_TESTS=ON }
Invoke-Checked 'Build'               { cmake --build $BuildDir --config $BuildType --parallel }
Invoke-Checked 'Tests'               { ctest --test-dir $BuildDir -C $BuildType --output-on-failure }

#-----------------------------------------------------------#
# Package                                                   #
#-----------------------------------------------------------#
$packageDir = "package/$Name"

New-Item -ItemType Directory -Force $packageDir, dist | Out-Null
Copy-Item "$BuildDir/$BuildType/AnOpenRGBSignalRGBQMKPlugin.dll", LICENSE, README.md, README.zh-CN.md $packageDir
Compress-Archive -Path "$packageDir/*" -DestinationPath "dist/$Name.zip" -Force
