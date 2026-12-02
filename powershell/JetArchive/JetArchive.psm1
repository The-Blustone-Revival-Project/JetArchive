# SPDX-License-Identifier: GPL-3.0-only
function Invoke-JetNative {
    param([string[]] $ArgumentList)
    $exe = if ($env:JETARC_PATH) {
        (Get-Item -LiteralPath $env:JETARC_PATH -ErrorAction Stop).FullName
    } else {
        (Get-Command jetarc -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
    }
    $start = [System.Diagnostics.ProcessStartInfo]::new($exe)
    $start.WorkingDirectory = $PWD.ProviderPath
    $start.UseShellExecute = $false
    $start.CreateNoWindow = $true
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    $start.StandardOutputEncoding = [System.Text.Encoding]::UTF8
    $start.StandardErrorEncoding = [System.Text.Encoding]::UTF8
    foreach ($arg in $ArgumentList) { $start.ArgumentList.Add($arg) }
    $process = [System.Diagnostics.Process]::Start($start)
    try {
        $stdout = $process.StandardOutput.ReadToEndAsync()
        $stderr = $process.StandardError.ReadToEndAsync()
        $process.WaitForExit()
        if ($process.ExitCode) { throw $stderr.GetAwaiter().GetResult().Trim() }
        $stdout.GetAwaiter().GetResult()
    } finally {
        $process.Dispose()
    }
}

function Get-JetEntry {
    [CmdletBinding()]
    param([Parameter(Mandatory, ValueFromPipeline, Position=0)][string] $Archive)
    process { Invoke-JetNative @('list', $Archive, '--json') | ConvertFrom-Json }
}

function Expand-JetArchive {
    [CmdletBinding(SupportsShouldProcess)]
    param([Parameter(Mandatory, Position=0)][string] $Archive,
          [Parameter(Position=1)][string] $Destination,
          [string] $Selector)
    if (!$Selector -and !$Destination) { throw 'Specify -Destination for bulk extraction.' }
    $target = if ($Destination) { $Destination } else { "$Selector from $Archive" }
    if ($PSCmdlet.ShouldProcess($target, 'Extract JET resources')) {
        $arguments = if ($Selector) {
            @('extract', $Archive, $Selector)
            if ($Destination) { $Destination }
        } else { @('extract-all', $Archive, $Destination) }
        $null = Invoke-JetNative $arguments
    }
}

function New-JetArchive {
    [CmdletBinding(SupportsShouldProcess)]
    param([Parameter(Mandatory, Position=0)][string] $Archive, [switch] $Catalog)
    if ($PSCmdlet.ShouldProcess($Archive, 'Create JET archive')) {
        $arguments = @('create', $Archive)
        if ($Catalog) { $arguments += '--catalog' }
        $null = Invoke-JetNative $arguments
    }
}

function Add-JetEntry {
    [CmdletBinding(SupportsShouldProcess)]
    param([Parameter(Mandatory, Position=0)][string] $Archive,
          [Parameter(Mandatory, Position=1)][string] $InputFile,
          [string] $NativeName,
          [string] $Filename)
    if ($PSCmdlet.ShouldProcess($Archive, "Add resource from $InputFile")) {
        $arguments = @('add', $Archive, $InputFile)
        if ($NativeName) { $arguments += @('--native', $NativeName) }
        if ($Filename) { $arguments += @('--filename', $Filename) }
        $null = Invoke-JetNative $arguments
    }
}

function Set-JetEntry {
    [CmdletBinding(SupportsShouldProcess)]
    param([Parameter(Mandatory, Position=0)][string] $Archive,
          [Parameter(Mandatory, Position=1)][string] $Selector,
          [Parameter(Mandatory, Position=2)][string] $InputFile)
    if ($PSCmdlet.ShouldProcess($Archive, "Replace resource $Selector")) {
        $null = Invoke-JetNative @('replace', $Archive, $Selector, $InputFile)
    }
}

function Remove-JetEntry {
    [CmdletBinding(SupportsShouldProcess, ConfirmImpact='High')]
    param([Parameter(Mandatory, Position=0)][string] $Archive,
          [Parameter(Mandatory, Position=1)][string] $Selector)
    if ($PSCmdlet.ShouldProcess($Archive, "Delete resource $Selector")) {
        $null = Invoke-JetNative @('delete', $Archive, $Selector)
    }
}

function Test-JetArchive {
    [CmdletBinding()]
    param([Parameter(Mandatory, ValueFromPipeline, Position=0)][string] $Archive)
    process {
        $message = Invoke-JetNative @('verify', $Archive)
        [pscustomobject]@{ Archive = $Archive; Valid = $true; Message = $message.Trim() }
    }
}

function Set-JetCatalog {
    [CmdletBinding(SupportsShouldProcess)]
    param([Parameter(Mandatory, Position=0)][string] $Archive, [switch] $Remove)
    $mode = if ($Remove) { 'remove' } else { 'enable' }
    if ($PSCmdlet.ShouldProcess($Archive, "$mode embedded catalog")) {
        $null = Invoke-JetNative @('catalog', $Archive, $mode)
    }
}

function Set-JetEntryFilename {
    [CmdletBinding(SupportsShouldProcess)]
    param([Parameter(Mandatory, Position=0)][string] $Archive,
          [Parameter(Mandatory, Position=1)][string] $Selector,
          [Parameter(Mandatory, Position=2)][AllowEmptyString()][string] $Filename)
    if ($PSCmdlet.ShouldProcess($Archive, "Set catalog filename for $Selector")) {
        $null = Invoke-JetNative @('filename', $Archive, $Selector, $Filename)
    }
}
