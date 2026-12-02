@{
    RootModule = 'JetArchive.psm1'
    ModuleVersion = '1.0.0'
    GUID = '9502beef-60ea-4bc8-9cf6-e66d8283f46a'
    PowerShellVersion = '7.0'
    FunctionsToExport = @('Get-JetEntry', 'Expand-JetArchive', 'New-JetArchive',
        'Add-JetEntry', 'Set-JetEntry', 'Remove-JetEntry', 'Test-JetArchive', 'Set-JetCatalog',
        'Set-JetEntryFilename')
    CmdletsToExport = @()
    VariablesToExport = @()
    AliasesToExport = @()
}
