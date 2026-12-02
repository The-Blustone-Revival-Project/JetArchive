param([Parameter(Mandatory)][string] $Cli)
$ErrorActionPreference = 'Stop'
$env:JETARC_PATH = $Cli
Import-Module "$PSScriptRoot/../powershell/JetArchive/JetArchive.psd1"
$directory = Join-Path ([IO.Path]::GetTempPath()) ('jetarchive-test-' + [guid]::NewGuid())
$null = New-Item -ItemType Directory -Path $directory
try {
    $archive = Join-Path $directory 'test archive.jt2'
    $payload = Join-Path $directory 'payload'
    $copy = Join-Path $directory 'output'
    [IO.File]::WriteAllText($payload, 'I2payload')
    New-JetArchive $archive -WhatIf
    if (Test-Path -LiteralPath $archive) { throw '-WhatIf created the archive' }
    New-JetArchive $archive
    Add-JetEntry $archive '1234' $payload -Name 'image with spaces'
    $entry = $archive | Get-JetEntry
    if ($entry.name -cne 'image with spaces' -or $entry.id -cne '00001234') { throw 'Incorrect listing' }
    if (-not ($archive | Test-JetArchive).Valid) { throw 'Verification failed' }
    Expand-JetArchive $archive $copy -Selector 'name:image with spaces'
    if ([IO.File]::ReadAllText($copy) -cne 'I2payload') { throw 'Incorrect extraction' }
    Set-JetEntryName $archive '1234' '旅人'
    if ((Get-JetEntry $archive).name -cne '旅人') { throw 'Unicode rename failed' }
    $unicodeOutput = Join-Path $directory '旅人.i2'
    Expand-JetArchive $archive $unicodeOutput -Selector 'name:旅人'
    if ([IO.File]::ReadAllText($unicodeOutput) -cne 'I2payload') { throw 'Unicode extraction failed' }
    Remove-JetEntry $archive '1234' -Confirm:$false
    if (@(Get-JetEntry $archive).Count) { throw 'Deletion failed' }
} finally {
    if ((Get-Item -LiteralPath $directory).Parent.FullName -eq [IO.Path]::GetTempPath().TrimEnd([IO.Path]::DirectorySeparatorChar)) {
        Remove-Item -LiteralPath $directory -Recurse -Force
    }
}
