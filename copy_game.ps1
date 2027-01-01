param([string]$Server, [string]$Destination)
$ErrorActionPreference = 'Stop'
if (-not $Server) { throw 'Server URL is required.' }
if (-not $Destination) { $Destination = Read-Host 'New destination folder (example D:\Games\Forza Horizon 6)' }
if ($Destination -notmatch '^[A-Za-z]:\\') { throw 'Enter a full local drive path, such as D:\Games\Forza Horizon 6.' }
$Destination = [IO.Path]::GetFullPath($Destination)
$manifest = Invoke-RestMethod -Uri "$Server/manifest.json"
Write-Host ('LAN copy: {0} files, {1:N1} GiB' -f $manifest.files.Count, ($manifest.bytes / 1GB))
Write-Host "Destination: $Destination"
Write-Host 'Existing unrelated files will not be overwritten. Rerun this script to resume.'
New-Item -ItemType Directory -Force -Path $Destination | Out-Null
$state = Join-Path $Destination '.fh6-lan-copy'
New-Item -ItemType Directory -Force -Path $state | Out-Null
$idFile = Join-Path $state 'manifest-id.txt'
$doneFile = Join-Path $state 'completed.txt'
if (Test-Path -LiteralPath $idFile) {
    if ((Get-Content -LiteralPath $idFile -Raw).Trim() -ne $manifest.id) { throw 'Source files changed since this transfer started. Contact the host.' }
} else { [IO.File]::WriteAllText($idFile, $manifest.id) }
$completed = New-Object 'System.Collections.Generic.HashSet[string]'
if (Test-Path -LiteralPath $doneFile) { foreach ($line in [IO.File]::ReadAllLines($doneFile)) { [void]$completed.Add($line) } }
$curl = (Get-Command curl.exe -ErrorAction Stop).Source
$drive = New-Object System.IO.DriveInfo -ArgumentList ([IO.Path]::GetPathRoot($Destination))
$required = [long]0
foreach ($file in $manifest.files) {
    $existing = Join-Path $Destination (([string]$file.path).Replace('/', '\'))
    $partial = Join-Path $state ('part-' + $file.index)
    if ((Test-Path -LiteralPath $existing) -and (Get-Item -LiteralPath $existing).Length -eq [long]$file.size) { continue }
    $remaining = [long]$file.size
    if (Test-Path -LiteralPath $partial) { $remaining = [Math]::Max([long]0, $remaining - (Get-Item -LiteralPath $partial).Length) }
    $required += $remaining
}
if ($drive.AvailableFreeSpace -lt ($required + 1GB)) { throw ('Not enough free space: this copy still needs {0:N1} GiB plus 1 GiB margin.' -f ($required / 1GB)) }
$index = 0
foreach ($file in $manifest.files) {
    $index++
    $relative = [string]$file.path
    $target = [IO.Path]::GetFullPath((Join-Path $Destination ($relative.Replace('/', '\'))))
    if (-not $target.StartsWith($Destination.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase)) { throw "Invalid file path: $relative" }
    $url = "$Server/file/$($file.index)"
    if ((Test-Path -LiteralPath $target) -and (Get-Item -LiteralPath $target).Length -eq [long]$file.size) {
        if (-not $completed.Contains([string]$file.index)) {
            # A file that predates this transfer must match before it is reused.
            $expected = Invoke-RestMethod -Uri "$Server/sha256/$($file.index)"
            $actual = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash.ToLowerInvariant()
            if ($actual -ne $expected.sha256) { throw "Existing file differs; nothing overwritten: $target" }
            [IO.File]::AppendAllText($doneFile, [string]$file.index + "`n")
        }
        continue
    }
    if (Test-Path -LiteralPath $target) { throw "Existing file differs in size; nothing overwritten: $target" }
    New-Item -ItemType Directory -Force -Path ([IO.Path]::GetDirectoryName($target)) | Out-Null
    $part = Join-Path $state ("part-" + $file.index)
    Write-Host ("[{0}/{1}] {2}" -f $index, $manifest.files.Count, $relative)
    # curl supports byte-range continuation; an interrupted file stays in the state folder.
    if ((Test-Path -LiteralPath $part) -and (Get-Item -LiteralPath $part).Length -gt [long]$file.size) { throw "Partial file is oversized: $part" }
    if (-not (Test-Path -LiteralPath $part) -or (Get-Item -LiteralPath $part).Length -lt [long]$file.size) {
        & $curl --fail --show-error --silent --retry 3 --connect-timeout 10 --continue-at - --output $part $url
        if ($LASTEXITCODE -ne 0) { throw 'Transfer interrupted. Leave files in place and rerun this script to resume.' }
    }
    if (-not (Test-Path -LiteralPath $part) -or (Get-Item -LiteralPath $part).Length -ne [long]$file.size) { throw "Incomplete file: $relative" }
    [IO.File]::Move($part, $target)
    [IO.File]::AppendAllText($doneFile, [string]$file.index + "`n")
}
$exe = Join-Path $Destination 'forzahorizon6.exe'
$expectedExe = 'b8c18ec88ab3143da03c3bb9bd9d0761f23e00f809b1bd9d50cf07496e5d1ce5'
if ((Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expectedExe) { throw 'Game EXE hash differs from the supported multiplayer build.' }
Write-Host 'COPY COMPLETE. Game executable hash matches the supported multiplayer build.'
Write-Host 'Only installed game files were copied. Saves, account sessions and game ownership were not transferred.'
