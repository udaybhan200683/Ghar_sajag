$ErrorActionPreference = 'Stop'
$source = Join-Path $PSScriptRoot '..\..\tools\local\gs179-maintain-tick.ps1'
$tokens = $null; $errors = $null
$ast = [System.Management.Automation.Language.Parser]::ParseFile($source,[ref]$tokens,[ref]$errors)
if ($errors) { throw $errors[0] }
foreach ($statement in $ast.EndBlock.Statements) {
    if ($statement -is [System.Management.Automation.Language.FunctionDefinitionAst]) {
        . ([scriptblock]::Create($statement.Extent.Text))
    }
}
function Assert-Throws([scriptblock]$Body,[string]$Expected) {
    try { & $Body; throw 'expected_rejection' }
    catch { if ($_.Exception.Message -ne $Expected) { throw } }
}
$sid = 'S-1-5-21-111-222-333-1001'
Assert-ExecutorDacl "D:(A;;FA;;;SY)(A;;FA;;;BA)(A;;0x1200a9;;;$sid)(A;;FR;;;$sid)" $sid
Assert-ExecutorDacl "D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGX;;;$sid)" $sid
Assert-Throws { Assert-ExecutorDacl "D:(A;;FA;;;SY)(A;;FA;;;BA)(A;;FA;;;$sid)" $sid } 'executor_task_dacl_invalid'
Assert-Throws { Assert-ExecutorDacl 'D:(A;;FA;;;SY)(A;;FA;;;BA)' $sid } 'executor_task_dacl_invalid'
$root = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
try {
    $installed = Join-Path $root installed
    $canonical = Join-Path $root canonical
    New-Item -ItemType Directory -Path $installed,$canonical | Out-Null
    $names = @('gs179-windows-lan-proxy.ps1','gs179_engineering_validator.py','gs179_verified_endpoint.py','gs117_hil_authorization.py')
    $manifest = [pscustomobject]@{schema='GS179_ENGINEERING_EXECUTOR_V1';ownerSid='fixture';authorityHash=('a'*64);sources=[pscustomobject]@{}}
    foreach ($name in $names) {
        $path = Join-Path $installed $name
        [IO.File]::WriteAllText($path,$name)
        Copy-Item $path $canonical
        $manifest.sources | Add-Member NoteProperty $name (Get-ReviewedHash $path)
    }
    $hash = $manifest.sources.($names[0])
    $manifest | Add-Member NoteProperty proxySha256 $hash
    Assert-ReviewedState $manifest fixture $installed $canonical $hash
    Assert-Throws { Assert-ReviewedState $manifest wrong $installed $canonical $hash } 'installation_identity_invalid'
    $path = Join-Path $installed $names[0]
    $backup = Join-Path $root backup.ps1
    Copy-Item $path $backup
    $old = [IO.File]::ReadAllBytes($path)
    $new = [Text.Encoding]::UTF8.GetBytes('new')
    Invoke-ReviewedWrite @(@{Path=$path;Before=$old;After=$new})
    if ([IO.File]::ReadAllText($path) -ne 'new') { throw 'write_missing' }
    Assert-Throws { Assert-ReviewedState $manifest fixture $installed $canonical $hash } 'reviewed_snapshot_mismatch'
    Assert-ReviewedState $manifest fixture $installed $canonical $hash $backup
    Invoke-ReviewedWrite @(@{Path=$path;Before=$new;After=$old})
    Assert-ReviewedState $manifest fixture $installed $canonical $hash
    # Inject failure on the second write to exercise reverse rollback.
    $second = Join-Path $installed $names[1]
    $secondOld = [IO.File]::ReadAllBytes($second)
    $writer = ${function:Write-ExistingBytes}
    $script:failed = $false
    function Write-ExistingBytes($Path,$Bytes) {
        if ($Path -eq $second -and !$script:failed) { $script:failed=$true; throw 'injected_write_failure' }
        & $writer $Path $Bytes
    }
    Assert-Throws { Invoke-ReviewedWrite @(
        @{Path=$path;Before=$old;After=$new},
        @{Path=$second;Before=$secondOld;After=$new}
    ) } 'maintenance_write_failed_rolled_back'
    Assert-ReviewedState $manifest fixture $installed $canonical $hash
    function Write-ExistingBytes($Path,$Bytes) { throw 'injected_write_and_restore_failure' }
    Assert-Throws { Invoke-ReviewedWrite @(@{Path=$path;Before=$old;After=$new}) } 'maintenance_rollback_failed_executor_remains_disabled'
    'TICK_MAINTENANCE_FIXTURES_PASS'
} finally {
    if (Test-Path $root) { Remove-Item -LiteralPath $root -Recurse -Force }
}
