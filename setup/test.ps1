# Exercise the real setup and uninstaller on a disposable GitHub-hosted VM only.
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted' -or
    $env:RUNNER_OS -ne 'Windows' -or [Environment]::OSVersion.Version.Build -lt 26100 -or !$env:RUNNER_TEMP) {
    throw 'This installation test requires a GitHub-hosted Windows Server 2025 runner.'
}
$registration = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\EvoBench.ID4.WindowsTools_is1'
if (Test-Path -LiteralPath $registration) { throw 'An installation already exists.' }
$root = Split-Path -Parent $PSScriptRoot
$group = 'EvoBench-CI-' + [Guid]::NewGuid().ToString('N')
$target = Join-Path $env:RUNNER_TEMP "$group local test"
$menu = Join-Path ([Environment]::GetFolderPath('Programs')) $group
if ((Test-Path -LiteralPath $target) -or (Test-Path -LiteralPath $menu)) {
    throw 'Expected an unused installation path and Start menu group.'
}
$flags = '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART'
function Invoke-EvoBenchSetupCheck([string]$File, [string]$Flags) {
    $process = Start-Process -FilePath $File -ArgumentList $Flags -Wait -PassThru
    if ($process.ExitCode -ne 0) { throw "Setup process exited with code $($process.ExitCode)" }
}
$uninstaller = Join-Path $target 'unins000.exe'
try {
    $argsForSetup = "$flags /DIR=`"$target`" /GROUP=`"$group`""
    Invoke-EvoBenchSetupCheck (Join-Path $root 'EvoBenchSetup.exe') $argsForSetup
    if (!(Test-Path -LiteralPath $registration)) { throw 'Missing current-user uninstall entry.' }
    if (!(Test-Path -LiteralPath $uninstaller -PathType Leaf)) { throw 'Missing uninstaller.' }
    foreach ($relative in 'EvoBench.exe', 'EvoPhoneCheck.exe', 'docs\phone-check.txt', 'setup\WARNING.txt') {
        $source = Join-Path $root $relative
        $installed = Join-Path $target (Split-Path -Leaf $relative)
        if ((Get-FileHash -Algorithm SHA256 -LiteralPath $source).Hash -ne
            (Get-FileHash -Algorithm SHA256 -LiteralPath $installed).Hash) {
            throw "Installed file differs from $relative"
        }
    }
    $links = @(Get-ChildItem -LiteralPath $menu -File -Filter '*.lnk')
    if ($links.Count -ne 4) { throw 'Expected four Start menu entries.' }
} finally {
    if (Test-Path -LiteralPath $uninstaller -PathType Leaf) {
        Invoke-EvoBenchSetupCheck $uninstaller $flags
    }
}
# The Windows uninstaller may release its last file after the parent exits.
$deadline = [DateTime]::UtcNow.AddSeconds(12)
while ((Test-Path -LiteralPath $target) -and [DateTime]::UtcNow -lt $deadline) {
    Start-Sleep -Milliseconds 250
}
foreach ($path in $target, $menu, $registration) {
    if (Test-Path -LiteralPath $path) { throw "Uninstall left a test resource behind at $path" }
}
Write-Host 'Per-user Windows install, four file hashes, Start menu and uninstall passed.'
