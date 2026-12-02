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
    Add-JetEntry $archive $payload -NativeName 'ANVILHEATED' -Filename 'image with spaces.i2'
    $entry = $archive | Get-JetEntry
    if ($entry.filename -cne 'image with spaces.i2' -or $entry.native_name -cne 'ANVILHEATED' -or
        $entry.id -cne '00ed08926c1781a5') { throw 'Incorrect listing' }
    if (-not ($archive | Test-JetArchive).Valid) { throw 'Verification failed' }
    Expand-JetArchive $archive $copy -Selector 'filename:image with spaces.i2'
    if ([IO.File]::ReadAllText($copy) -cne 'I2payload') { throw 'Incorrect extraction' }
    Set-JetEntryFilename $archive 'ANVILHEATED' '旅人.i2'
    if ((Get-JetEntry $archive).filename -cne '旅人.i2') { throw 'Unicode rename failed' }
    $unicodeOutput = Join-Path $directory '旅人.i2'
    Push-Location -LiteralPath $directory
    try { Expand-JetArchive $archive -Selector 'native:Anvilheated' }
    finally { Pop-Location }
    if ([IO.File]::ReadAllText($unicodeOutput) -cne 'I2payload') { throw 'Unicode extraction failed' }
    Remove-JetEntry $archive 'ANVILHEATED' -Confirm:$false
    if (@(Get-JetEntry $archive).Count) { throw 'Deletion failed' }
} finally {
    if ((Get-Item -LiteralPath $directory).Parent.FullName -eq [IO.Path]::GetTempPath().TrimEnd([IO.Path]::DirectorySeparatorChar)) {
        Remove-Item -LiteralPath $directory -Recurse -Force
    }
}
