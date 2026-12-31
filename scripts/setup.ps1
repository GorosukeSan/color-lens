<#
.SYNOPSIS
Gets ColorLens.exe and ColorLensCli.exe and puts them where the plugin looks for them.
.DESCRIPTION
Downloads the release that belongs to this version from GitHub, checks its SHA-256 and unpacks it. With -ZipPath
nothing is downloaded: the given zip is used, and its checksum is read from the file <zip>.sha256 beside it.
#>
[CmdletBinding()]
param(
    [string]$Dest,
    [string]$ZipPath
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

$root = Split-Path -Parent $PSScriptRoot
$version = (Get-Content (Join-Path $root 'VERSION') -TotalCount 1).Trim()
$name = "color-lens-$version-win-x64.zip"
if (-not $Dest) {
    $base = if ($env:CLAUDE_PLUGIN_DATA) { $env:CLAUDE_PLUGIN_DATA } else { $root }
    $Dest = Join-Path $base 'bin'
}

$work = Join-Path ([IO.Path]::GetTempPath()) ("color-lens-setup-" + [Guid]::NewGuid())
New-Item -ItemType Directory $work | Out-Null
try {
    if (-not $ZipPath) {
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        $url = "https://github.com/GorosukeSan/color-lens/releases/download/v$version/$name"
        $ZipPath = Join-Path $work $name
        Write-Host "Downloading $url"
        Invoke-WebRequest -UseBasicParsing $url -OutFile $ZipPath
        Invoke-WebRequest -UseBasicParsing "$url.sha256" -OutFile "$ZipPath.sha256"
    }
    $expected = ((Get-Content "$ZipPath.sha256" -TotalCount 1).Trim() -split '\s+')[0]
    # The cmdlets for hashes and archives fail in Windows PowerShell when a PowerShell 7 session started it through another program.
    $actual = [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $ZipPath).ProviderPath))).Replace('-', '')
    if ($actual -ne $expected) { throw "The SHA-256 of $ZipPath is $actual, expected $expected. Nothing was installed." }

    $unpacked = Join-Path $work 'files'
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::ExtractToDirectory((Resolve-Path -LiteralPath $ZipPath).ProviderPath, $unpacked)
    New-Item -ItemType Directory -Force $Dest | Out-Null
    try {
        Copy-Item (Join-Path $unpacked '*') $Dest -Recurse -Force
    } catch [IO.IOException] {
        throw "Cannot write to $Dest. Close Color Lens and try again. ($($_.Exception.Message))"
    }
    Write-Host "Color Lens $version is in $Dest"
} finally {
    Remove-Item -Recurse -Force $work
}
