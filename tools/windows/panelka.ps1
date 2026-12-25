# Windows 10 / PowerShell 5.1 launcher. The SDK is prebuilt Linux x86_64.
# No SDK download/build, global execution-policy changes or silent OS install.
param([ValidateSet('Setup','Build','Check')][string]$Action = 'Build')
$ErrorActionPreference = 'Stop'
$OutputEncoding = [Text.UTF8Encoding]::new($false)
[Console]::OutputEncoding = $OutputEncoding
$Project = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$LogDir = Join-Path $Project 'logs'
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null
$Log = Join-Path $LogDir ($Action.ToLowerInvariant() + '.txt')
$ExitCode = 1
$Transcript = $false

function Install-Wsl {
    Write-Host ''
    Write-Host 'One-time requirement: WSL + Ubuntu 24.04 on Windows 10 x64 (build 19041+).'
    Write-Host 'This installs Linux support, NOT a new XSDK compiler.'
    Write-Host 'Windows may ask for administrator permission and a restart.'
    if ((Read-Host 'Start the Windows WSL/Ubuntu installer now? [Y/N]') -ne 'Y') {
        throw 'Nothing installed. Run SETUP_WINDOWS10.cmd when you are ready.'
    }
    $Code = @'
wsl.exe --install -d Ubuntu-24.04
Write-Host ''
Write-Host 'If Windows requests a restart, restart it.'
Write-Host 'Then open Ubuntu 24.04 from Start, finish its first-run username/password prompts,'
Write-Host 'and run SETUP_WINDOWS10.cmd again. Keep the password for your Linux account.'
Read-Host 'Press Enter to close'
'@
    $Encoded = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($Code))
    Start-Process -FilePath 'powershell.exe' -Verb RunAs -Wait `
        -ArgumentList "-NoProfile -EncodedCommand $Encoded"
    throw 'Finish the one-time Windows/Ubuntu installation, then run SETUP_WINDOWS10.cmd again.'
}

function Invoke-Linux([string]$Step, [switch]$AsRoot) {
    $Arguments = @('-d', $script:Distro)
    if ($AsRoot) { $Arguments += @('-u', 'root') }
    $Arguments += @('--exec', '/bin/bash', "$script:LinuxProject/tools/windows/inside-wsl.sh", $Step)
    & $script:Wsl @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "Linux step '$Step' failed (exit $LASTEXITCODE). See $Log. No SDK rebuild was started."
    }
}

try {
    Start-Transcript -Path $Log -Force | Out-Null
    $Transcript = $true
    Write-Host 'PANELKA - existing XSDK toolset / Windows 10'
    $Build = [int](Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion').CurrentBuildNumber
    if ($Build -lt 19041) { throw 'Update Windows 10 to build 19041 or newer (22H2 recommended) before using WSL.' }
    if ($env:PROCESSOR_ARCHITECTURE -ne 'AMD64' -and $env:PROCESSOR_ARCHITEW6432 -ne 'AMD64') {
        throw 'This toolchain requires an x64 PC. ARM/32-bit Windows is not supported by this package.'
    }
    $script:Wsl = Join-Path $env:WINDIR 'System32\wsl.exe'
    if (Test-Path (Join-Path $env:WINDIR 'Sysnative\wsl.exe')) {
        $script:Wsl = Join-Path $env:WINDIR 'Sysnative\wsl.exe'
    }
    if (-not (Test-Path $script:Wsl)) {
        if ($Action -eq 'Setup') { Install-Wsl }
        throw 'WSL is missing. Run SETUP_WINDOWS10.cmd once.'
    }
    # WSL list output can contain UTF-16 NULs in older Windows/PowerShell builds.
    $SavedPreference = $ErrorActionPreference
    try {
        $ErrorActionPreference = 'Continue'
        $Raw = @(& $script:Wsl --list --quiet 2>$null)
        $ListCode = $LASTEXITCODE
    } finally { $ErrorActionPreference = $SavedPreference }
    $Distros = @($Raw | ForEach-Object { ($_ -replace "`0", '' -replace '^\uFEFF', '').Trim() } | Where-Object { $_ })
    $Ubuntu = @($Distros | Where-Object { $_ -match '^Ubuntu' })
    $Preference = Join-Path $Project 'toolchain\wsl-distro.local.txt'
    $script:Distro = $env:PANELKA_WSL_DISTRO
    if (-not $script:Distro -and ($Distros -contains 'Ubuntu-24.04')) {
        $script:Distro = 'Ubuntu-24.04'
    }
    if (-not $script:Distro -and (Test-Path $Preference)) {
        $script:Distro = (Get-Content -LiteralPath $Preference -Raw).Trim()
    }
    if (-not $script:Distro -and $Ubuntu.Count -eq 1) { $script:Distro = $Ubuntu[0] }
    if (-not $script:Distro -and $Ubuntu.Count -gt 1) {
        for ($i = 0; $i -lt $Ubuntu.Count; $i++) { Write-Host "[$($i+1)] $($Ubuntu[$i])" }
        $Choice = 0
        if (-not [int]::TryParse((Read-Host 'Choose your Ubuntu number'), [ref]$Choice) -or
            $Choice -lt 1 -or $Choice -gt $Ubuntu.Count) { throw 'No valid Ubuntu selected.' }
        $script:Distro = $Ubuntu[$Choice-1]
    }
    if ($ListCode -ne 0 -or -not $script:Distro) {
        if ($Action -eq 'Setup') { Install-Wsl }
        throw 'No Ubuntu distribution selected. Run SETUP_WINDOWS10.cmd first.'
    }
    if ($Distros -notcontains $script:Distro) { throw "WSL distribution '$script:Distro' was not found." }
    Write-Host "Linux distribution: $script:Distro"
    $Converted = @(& $script:Wsl -d $script:Distro --exec wslpath -u $Project)
    if ($LASTEXITCODE -ne 0 -or $Converted.Count -ne 1) {
        throw 'Cannot access the project from WSL. Extract it to a local disk, e.g. C:\PANELKA.'
    }
    $script:LinuxProject = $Converted[0].Trim()
    if ($Action -eq 'Setup') {
        $OsInfo = @(& $script:Wsl -d $script:Distro --exec cat /etc/os-release) -join "`n"
        if ($OsInfo -match '(?m)^ID=ubuntu$' -and $OsInfo -match 'VERSION_ID="([0-9]+)\.') {
            if ([int]$Matches[1] -lt 24) {
                Write-Host 'This Ubuntu is too old for the packaged CMake workflow. Installing Ubuntu 24.04 keeps it separate.'
                Install-Wsl
            }
        }
        Write-Host 'Setup will install standard Ubuntu packages and restore your ready archive.'
        if ((Read-Host 'Continue? [Y/N]') -ne 'Y') { throw 'Setup cancelled; no packages changed.' }
        Invoke-Linux 'setup' -AsRoot
        $Archive = Join-Path $Project 'toolchain\xsdk-toolchain.tar.zst'
        if (-not (Test-Path $Archive)) {
            Add-Type -AssemblyName System.Windows.Forms
            $Dialog = New-Object System.Windows.Forms.OpenFileDialog
            $Dialog.Title = 'Select your existing xsdk-toolchain.tar.zst (no new compiler will be built)'
            $Dialog.Filter = 'XSDK archive (*.tar.zst)|*.tar.zst'
            if ($Dialog.ShowDialog() -ne 'OK') { throw 'Archive selection cancelled.' }
            Copy-Item -LiteralPath $Dialog.FileName -Destination $Archive
            $Dialog.Dispose()
        }
        Invoke-Linux 'prepare'
        $script:Distro | Set-Content -LiteralPath $Preference -Encoding ASCII
        Write-Host ''
        Write-Host 'SETUP COMPLETE. From now on, use BUILD_XBOX.cmd. Setup is not needed for each build.' -ForegroundColor Green
    } elseif ($Action -eq 'Check') {
        Invoke-Linux 'check'
    } else {
        Invoke-Linux 'build'
        Write-Host ''
        Write-Host "READY: $Project\release\panelka.xex" -ForegroundColor Green
        Write-Host 'Copy panelka.xex + levels/start.pmap to the console. Do not copy the Windows editor there.'
    }
    $ExitCode = 0
} catch {
    Write-Host ''
    Write-Host $_.Exception.Message -ForegroundColor Red
    Write-Host "Log: $Log"
} finally {
    if ($Transcript) { Stop-Transcript | Out-Null }
}
exit $ExitCode
