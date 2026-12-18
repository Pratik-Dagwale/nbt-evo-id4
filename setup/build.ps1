# Run after compiling both x64 Windows tools into the repository root.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$compiler = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Inno Setup 6\ISCC.exe'
if (!(Test-Path -LiteralPath $compiler -PathType Leaf)) {
    throw 'Inno Setup 6.3 or later is required in Program Files (x86).'
}
foreach ($relative in 'EvoBench.exe', 'EvoPhoneCheck.exe', 'docs\phone-check.txt', 'setup\WARNING.txt') {
    if (!(Test-Path -LiteralPath (Join-Path $root $relative) -PathType Leaf)) {
        throw "Missing installer input $relative"
    }
}
& $compiler '/Qp' (Join-Path $PSScriptRoot 'EvoBench.iss')
if ($LASTEXITCODE -ne 0) { throw "ISCC exited with code $LASTEXITCODE" }
$output = Join-Path $root 'EvoBenchSetup.exe'
if (!(Test-Path -LiteralPath $output -PathType Leaf)) { throw 'Missing EvoBenchSetup.exe' }
Write-Host 'Built EvoBenchSetup.exe for the current Windows user.'
