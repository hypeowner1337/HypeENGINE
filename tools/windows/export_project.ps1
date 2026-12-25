# PowerShell 5.1 / Windows 10: copy current source/assets into a session ZIP.
# Does not compile, alter maps, install software, access the network or rebuild SDK.
param([string]$Destination = '', [switch]$NoOpen)
$ErrorActionPreference = 'Stop'
$OutputEncoding = [Text.UTF8Encoding]::new($false)
[Console]::OutputEncoding = $OutputEncoding
$Project = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..')).TrimEnd([char[]]'\/')
$Partial = $null
$OwnPartial = $false
try {
    Write-Host ('PANELKA session exporter v1.1 / PowerShell ' + $PSVersionTable.PSVersion.ToString())
    # Windows PowerShell 5.1 / .NET Framework keeps the ZIP types in TWO
    # separate assemblies. FileSystem alone does not load ZipArchiveMode.
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    if (-not (Test-Path -LiteralPath (Join-Path $Project 'CMakeLists.txt')) -or
        -not (Test-Path -LiteralPath (Join-Path $Project 'src\game.c'))) {
        throw 'Place PACK_FOR_AGENT.cmd and tools/ inside the actual PANELKA source project, not release/.'
    }
    if (-not $Destination) {
        $Exports = Join-Path $Project 'exports'
        New-Item -ItemType Directory -Force -Path $Exports | Out-Null
        $Destination = Join-Path $Exports ('PANELKA-for-agent-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + '.zip')
    }
    $Destination = [IO.Path]::GetFullPath($Destination)
    if (Test-Path -LiteralPath $Destination) { throw 'Output archive already exists; choose a new filename.' }
    $Partial = $Destination + '.partial'
    if (Test-Path -LiteralPath $Partial) { throw 'An unfinished export already exists at this output path.' }
    New-Item -ItemType Directory -Force -Path ([IO.Path]::GetDirectoryName($Destination)) | Out-Null
    $SkipDirs = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    @('.git','.arena','.cache','.local','.venv','__pycache__','node_modules',
      'pc-build','CMakeFiles','build','dist','out','target','coverage','logs','exports',
      'xsdk','xsdk-gcc','depsroot','wine-prefix') | ForEach-Object { [void]$SkipDirs.Add($_) }
    $Queue = [Collections.Generic.Stack[string]]::new()
    $Queue.Push($Project)
    $Files = [Collections.Generic.List[IO.FileInfo]]::new()
    while ($Queue.Count) {
        $Directory = $Queue.Pop()
        foreach ($Item in (Get-ChildItem -LiteralPath $Directory -Force)) {
            # Never follow a junction/symlink outside the selected project.
            if ($Item.Attributes -band [IO.FileAttributes]::ReparsePoint) { continue }
            if ($Item.PSIsContainer) {
                if (-not $SkipDirs.Contains($Item.Name)) { $Queue.Push($Item.FullName) }
                continue
            }
            $Name = $Item.Name
            if ($Name -match '(?i)\.(zip|7z|rar|tar|tar\.gz|tar\.xz|tar\.zst|tmp|bak|pyc|part|partial|log|o|obj|pdb)$' -or
                $Name -match '(?i)\.local\.txt$' -or $Name -match '^\.env($|\.)' -or
                $Name -match '(?i)\.(pem|key|pfx|p12)$' -or $Name -eq 'CMakeCache.txt') { continue }
            if ($Item.FullName -eq $Destination -or $Item.FullName -eq $Partial) { continue }
            $Files.Add($Item)
        }
    }
    $Zip = [IO.Compression.ZipFile]::Open($Partial, [IO.Compression.ZipArchiveMode]::Create, [Text.Encoding]::UTF8)
    $OwnPartial = $true
    try {
        foreach ($File in ($Files | Sort-Object FullName)) {
            $Relative = $File.FullName.Substring($Project.Length).TrimStart([char[]]'\/') -replace '\\','/'
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $Zip, $File.FullName, ('PANELKA/' + $Relative), [IO.Compression.CompressionLevel]::Optimal)
        }
        $Entry = $Zip.CreateEntry('SESSION_EXPORT.txt')
        $Writer = [IO.StreamWriter]::new($Entry.Open(), [Text.UTF8Encoding]::new($false))
        try {
            $Writer.WriteLine('PANELKA source snapshot: ' + (Get-Date -Format 'yyyy-MM-dd HH:mm:ss'))
            $Writer.WriteLine('Current local sources, maps and assets copied; no compilation was run.')
            $Writer.WriteLine('Existing binaries may predate unbuilt source changes. Verify before claiming a build.')
            $Writer.WriteLine('Ready SDK archive is intentionally separate; see PANELKA/NEXT_SESSION_RU.txt.')
            $Writer.WriteLine('Caches, logs/, exports/, nested archives, .env and private-key file types were excluded.')
            $Writer.WriteLine('This is NOT a complete personal backup. Keep the full local project separately.')
        } finally { $Writer.Dispose() }
    } finally { $Zip.Dispose() }
    Move-Item -LiteralPath $Partial -Destination $Destination
    $Partial = $null
    Write-Host ''
    Write-Host ('READY: ' + $Destination) -ForegroundColor Green
    Write-Host ('Project files included: ' + $Files.Count)
    Write-Host 'Attach this ZIP to the next conversation, then paste NEXT_SESSION_RU.txt with your task.'
    Write-Host 'SDK archive is separate; do not ask the next agent to rebuild it.'
    Write-Host 'Maps outside this project folder must be attached separately.'
    if (-not $NoOpen -and $env:OS -eq 'Windows_NT') {
        try { Start-Process explorer.exe -ArgumentList ('/select,"' + $Destination + '"') }
        catch { Write-Host 'Open the exports folder to find the archive.' }
    }
} catch {
    if ($OwnPartial -and $Partial -and (Test-Path -LiteralPath $Partial)) { Remove-Item -LiteralPath $Partial -Force }
    Write-Host ('EXPORT ERROR: ' + $_.Exception.Message) -ForegroundColor Red
    exit 1
}
