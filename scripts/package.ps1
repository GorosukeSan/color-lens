<#
.SYNOPSIS
Packs the programs in bin for a GitHub release: dist\color-lens-<version>-win-x64.zip and its .sha256.
#>
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$version = (Get-Content (Join-Path $root 'VERSION') -TotalCount 1).Trim()
$files = 'bin\ColorLens.exe', 'bin\ColorLensCli.exe', 'LICENSE', 'THIRD_PARTY_NOTICES.md' |
    ForEach-Object { Join-Path $root $_ }

foreach ($program in $files | Where-Object { $_ -like '*.exe' }) {
    $built = (Get-Item $program).VersionInfo.ProductVersion
    if ($built -ne $version) { throw "$program is version $built, expected $version. Build first." }
}

# What a build machine must not give away, in every encoding that a program can hold it in.
$latin1 = [Text.Encoding]::GetEncoding(28591) # one character per byte
$private = foreach ($path in $root, $env:USERPROFILE | Where-Object { $_ }) {
    foreach ($spelling in $path, $path.Replace('\', '/')) {
        foreach ($encoding in [Text.Encoding]::UTF8, [Text.Encoding]::Unicode) { $latin1.GetString($encoding.GetBytes($spelling)) }
    }
}
foreach ($file in $files) {
    $bytes = [IO.File]::ReadAllBytes($file)
    $content = $latin1.GetString($bytes)
    foreach ($text in $private) {
        if ($content.IndexOf($text, [StringComparison]::OrdinalIgnoreCase) -ge 0) {
            throw "$file contains a local path: $($text.Replace("`0", ''))"
        }
    }
    if ($file -like '*.exe') {
        $machine = [BitConverter]::ToUInt16($bytes, [BitConverter]::ToInt32($bytes, 0x3C) + 4)
        if ($machine -ne 0x8664) { throw ('{0} is not an x64 program (machine type 0x{1:X4}).' -f $file, $machine) }
    }
}

$dist = Join-Path $root 'dist'
New-Item -ItemType Directory -Force $dist | Out-Null
$zip = Join-Path $dist "color-lens-$version-win-x64.zip"
Compress-Archive -Path $files -DestinationPath $zip -Force
# Get-FileHash is missing in Windows PowerShell when a PowerShell 7 session started it through another program.
$hash = [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([IO.File]::ReadAllBytes($zip))).Replace('-', '').ToLowerInvariant()
[IO.File]::WriteAllText("$zip.sha256", "$hash  $(Split-Path -Leaf $zip)`n")
Write-Host "$zip`n$hash"
