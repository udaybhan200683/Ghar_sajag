param([Parameter(Mandatory)][string]$Candidate)
$ErrorActionPreference = 'Stop'
$local = Join-Path $PSScriptRoot '..\..\tools\local'
$source = Get-Content (Join-Path $local 'gs179-maintain-tick.ps1') -Raw
# Substitute only host bindings. Execute the complete resulting command.
$tokens=$null; $errors=$null
$ast=[System.Management.Automation.Language.Parser]::ParseInput($source,[ref]$tokens,[ref]$errors)
if ($errors) { throw $errors[0] }
$changes = @{}
foreach ($statement in $ast.EndBlock.Statements) {
    if ($statement -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $statement.Name -eq 'Assert-ProtectedFile') {
        $changes[$statement.Extent.StartOffset] = @($statement.Extent.EndOffset, 'function Assert-ProtectedFile($Path,$OwnerSid) { if (!(Test-Path -LiteralPath $Path) -or $Path -eq $fixture.badAcl) { throw "fixture_acl" } }')
    }
    if ($statement -is [System.Management.Automation.Language.AssignmentStatementAst]) {
        $replacement = switch ($statement.Left.Extent.Text) {
            '$identity' { '$identity = @{User=@{Value=$fixture.sid}}' }
            '$principal' { '$principal = $fixture.principal' }
            '$base' { '$base = $fixture.base' }
            '$canonical' { '$canonical = $fixture.canonical' }
        }
        if ($replacement) { $changes[$statement.Extent.StartOffset] = @($statement.Extent.EndOffset,$replacement) }
    }
}
if ($changes.Count -ne 5) { throw 'fixture_bindings_changed' }
foreach ($offset in ($changes.Keys | Sort-Object -Descending)) {
    $end,$replacement = $changes[$offset]
    $source = $source.Substring(0,$offset) + $replacement + $source.Substring($end)
}
$nativeGuard = '& $wsl --distribution Ubuntu --user udaybhan --exec /usr/bin/python3 -I -S -c $guardCode'
if (!$source.Contains($nativeGuard)) { throw 'fixture_guard_binding_changed' }
$source = $source.Replace($nativeGuard,'Invoke-FixtureGuard $guardCode')
$command = [scriptblock]::Create($source)
function Get-ScheduledTask {
    param($TaskName,$TaskPath)
    if ($fixture.fault -eq 'inventory') { throw 'fixture_inventory' }
    if ($TaskName) { $fixture.task }
}
function Get-NetTCPConnection { param($State) if ($fixture.fault -eq 'tcp') { throw 'fixture_tcp' } }
function Get-NetUDPEndpoint { if ($fixture.fault -eq 'udp') { throw 'fixture_udp' } }
function netsh.exe {
    $global:LASTEXITCODE = if ($fixture.fault -eq 'forwarding') { 1 } else { 0 }
}
function Invoke-FixtureGuard($code) {
    if (!(Test-Path -LiteralPath $fixture.admission)) { throw 'missing_exclusion' }
    $global:LASTEXITCODE = if ($fixture.fault -eq 'controller') { 1 } else { 0 }
    'REVIEWED_TICK_GUARD_PASS'
}
function New-Object {
    param($ComObject)
    if ($ComObject -ne 'Schedule.Service') { throw 'unexpected_com' }
    $fixture.scheduler
}
function Export-ScheduledTask { param($TaskName,$TaskPath) '<Task/>' }
function Set-Acl { param($LiteralPath,$AclObject) }
function Get-Acl {
    param($LiteralPath)
    [pscustomobject]@{} | Add-Member ScriptMethod SetOwner { param($owner) } -PassThru
}
function Disable-ScheduledTask {
    param($TaskName,$TaskPath)
    if ($fixture.fault -ne 'disable') { $fixture.task.State = 'Disabled' }
}
function Enable-ScheduledTask {
    param($TaskName,$TaskPath)
    if ($fixture.fault -eq 'enable') { throw 'fixture_enable' }
    $fixture.task.State = 'Ready'
}
function Remove-Item {
    param($LiteralPath)
    if ($LiteralPath -eq $fixture.admission -and $fixture.fault -eq 'cleanup') { throw 'fixture_cleanup' }
    Microsoft.PowerShell.Management\Remove-Item -LiteralPath $LiteralPath
}
function Invoke-CommandFixture($operation,$expected) {
    $actual = $null
    try { & $command -Operation $operation -CandidateSha256 $candidateHash | Out-Null }
    catch { $actual = $_.Exception.Message }
    if ($actual -ne $expected) { throw "Expected '$expected' for $operation, got '$actual'" }
    $script:count++
}
function Assert-State($hash,$taskState,$pending,$admission) {
    foreach ($path in @($fixture.proxy,$fixture.source)) {
        if ((Get-FileHash $path).Hash -ne $hash) { throw 'proxy_state_mismatch' }
    }
    if ((Get-Content $fixture.manifest -Raw | ConvertFrom-Json).proxySha256 -ne $hash -or
        $fixture.task.State -ne $taskState -or
        (Test-Path $fixture.pending) -ne $pending -or
        (Test-Path $fixture.admission) -ne $admission) { throw 'transaction_state_mismatch' }
}
$root = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
$script:count = 0
try {
    $base = Join-Path $root installed
    $canonical = Join-Path $root canonical
    New-Item -ItemType Directory -Path $base,$canonical | Out-Null
    $name = 'gs179-windows-lan-proxy.ps1'
    $proxy = Join-Path $base $name
    $manifest = Join-Path $base 'installation.json'
    $sources = @{}
    foreach ($file in @($name,'gs179_engineering_validator.py','gs179_verified_endpoint.py','gs117_hil_authorization.py')) {
        Copy-Item (Join-Path $local $file) $base
        Copy-Item (Join-Path $local $file) $canonical
        $sources[$file] = (Get-FileHash (Join-Path $base $file)).Hash.ToLowerInvariant()
    }
    $baseline = $sources[$name]
    $candidateHash = (Get-FileHash $Candidate).Hash.ToLowerInvariant()
    $sid = 'S-1-5-21-111-222-333-1001'
    @{ schema='GS179_ENGINEERING_EXECUTOR_V1';ownerSid=$sid;authorityHash=('a'*64);proxySha256=$baseline;sources=$sources } |
        ConvertTo-Json | Set-Content $manifest
    $candidatePath = Join-Path $base 'gs179-reviewed-tick-candidate.ps1'
    Copy-Item $Candidate $candidatePath
    Copy-Item (Join-Path $local 'gs179-tick-maintenance-guard.py') $base
    $registered = [pscustomobject]@{}
    $registered | Add-Member ScriptMethod GetSecurityDescriptor { "D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGX;;;$($fixture.sid))" }
    $registered | Add-Member ScriptMethod GetInstances { if ($fixture.fault -eq 'instance') { 'running' } }
    $scheduler = [pscustomobject]@{}
    $scheduler | Add-Member ScriptMethod Connect {}
    $scheduler | Add-Member ScriptMethod GetFolder { $this }
    $scheduler | Add-Member ScriptMethod GetTask { $registered }
    $principal = [pscustomobject]@{}
    $principal | Add-Member ScriptMethod IsInRole { $fixture.admin }
    $fixture = @{
        base=$base;canonical=$canonical;proxy=$proxy;source=(Join-Path $canonical $name);manifest=$manifest
        sid=$sid;scheduler=$scheduler;principal=$principal;admin=$true;fault='';badAcl=''
        admission=(Join-Path $base 'reviewed-tick-admission')
        pending=(Join-Path $base 'reviewed-tick-baseline\pending')
        task=[pscustomobject]@{
            State='Ready';Triggers=@()
            Principal=@{UserId=$sid;LogonType='S4U';RunLevel='Highest'}
            Actions=@([pscustomobject]@{
                Execute=(Join-Path ([Environment]::SystemDirectory) 'WindowsPowerShell\v1.0\powershell.exe')
                Arguments=('-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "'+$proxy+'" -Action RunEngineeringExecutor -EndpointKind PhysicalHubIngress')
            })
            Settings=@{MultipleInstances='IgnoreNew';ExecutionTimeLimit='PT3M'}
        }
    }
    $fixture.admin=$false
    Invoke-CommandFixture InstallReviewedTick 'administrator_required'
    $fixture.admin=$true
    foreach ($item in @(@('inventory','fixture_inventory'),@('controller','controller_maintenance_guard_failed'),@('tcp','fixture_tcp'),@('udp','fixture_udp'),@('forwarding','portproxy_observation_failed'))) {
        $fixture.fault=$item[0]
        Invoke-CommandFixture InstallReviewedTick $item[1]
        $fixture.fault=''
        Invoke-CommandFixture RecoverBaselineAdmission $null
        Assert-State $baseline Ready $false $false
    }
    $guardPath = Join-Path $base 'gs179-tick-maintenance-guard.py'
    $guardBytes = [IO.File]::ReadAllBytes($guardPath)
    [IO.File]::WriteAllText($guardPath, 'changed')
    Invoke-CommandFixture InstallReviewedTick 'reviewed_guard_fingerprint_mismatch'
    [IO.File]::WriteAllBytes($guardPath,$guardBytes)
    Invoke-CommandFixture RecoverBaselineAdmission $null
    $argsBefore = $fixture.task.Actions[0].Arguments
    $fixture.task.Actions[0].Arguments = 'unexpected'
    Invoke-CommandFixture InstallReviewedTick 'executor_task_identity_invalid'
    $fixture.task.Actions[0].Arguments = $argsBefore
    $fixture.task.Settings.ExecutionTimeLimit = 'PT4M'
    Invoke-CommandFixture InstallReviewedTick 'executor_task_settings_invalid'
    $fixture.task.Settings.ExecutionTimeLimit = 'PT3M'
    foreach ($state in @('Running','Queued')) {
        $fixture.task.State = $state
        Invoke-CommandFixture InstallReviewedTick 'ingress_not_quiescent'
    }
    $fixture.task.State = 'Ready'
    Invoke-CommandFixture RecoverBaselineAdmission $null
    $lock = [IO.File]::Open((Join-Path $base 'reviewed-tick-maintenance.lock'),'Open','ReadWrite','None')
    try {
        $errorText = $null
        try { & $command -Operation InstallReviewedTick -CandidateSha256 $candidateHash | Out-Null }
        catch { $errorText = $_.Exception.Message }
        if (!$errorText -or (Test-Path $fixture.admission)) { throw 'conflicting_command_not_rejected' }
        $script:count++
    } finally { $lock.Dispose() }
    Assert-State $baseline Ready $false $false
    $fixture.badAcl=$candidatePath
    Invoke-CommandFixture InstallReviewedTick 'fixture_acl'
    $fixture.badAcl=''
    Invoke-CommandFixture RecoverBaselineAdmission $null
    $fixture.fault='disable'
    Invoke-CommandFixture InstallReviewedTick 'executor_disable_not_verified'
    Assert-State $baseline Ready $true $true
    $fixture.fault=''
    Invoke-CommandFixture RecoverBaselineAdmission 'baseline_admission_recovery_blocked'
    Invoke-CommandFixture RestoreReviewedBaseline $null
    Assert-State $baseline Ready $false $false
    $fixture.fault='instance'
    Invoke-CommandFixture InstallReviewedTick 'executor_in_flight'
    Assert-State $baseline Disabled $true $true
    $fixture.fault=''
    foreach ($boundary in @('proxy','manifest','canonical')) {
        if ($boundary -ne 'proxy') {
            $fixture.fault='instance'
            Invoke-CommandFixture InstallReviewedTick 'executor_in_flight'
            $fixture.fault=''
        }
        Copy-Item $candidatePath $proxy -Force
        if ($boundary -ne 'proxy') {
            $mixed = Get-Content $manifest -Raw | ConvertFrom-Json
            $mixed.proxySha256 = $candidateHash
            $mixed.sources.$name = $candidateHash
            $mixed | ConvertTo-Json | Set-Content $manifest
        }
        if ($boundary -eq 'canonical') { Copy-Item $candidatePath $fixture.source -Force }
        Invoke-CommandFixture RestoreReviewedBaseline $null
        Assert-State $baseline Ready $false $false
    }
    $fixture.fault='enable'
    Invoke-CommandFixture InstallReviewedTick 'fixture_enable'
    Assert-State $candidateHash Disabled $true $true
    $fixture.fault=''
    Invoke-CommandFixture RestoreReviewedBaseline $null
    $fixture.fault='cleanup'
    Invoke-CommandFixture InstallReviewedTick 'fixture_cleanup'
    Assert-State $candidateHash Ready $false $true
    $fixture.fault=''
    Invoke-CommandFixture RestoreReviewedBaseline $null
    Assert-State $baseline Ready $false $false
    Invoke-CommandFixture InstallReviewedTick $null
    Assert-State $candidateHash Ready $false $false
    Invoke-CommandFixture InstallReviewedTick 'installation_identity_invalid'
    Invoke-CommandFixture RestoreReviewedBaseline $null
    Assert-State $baseline Ready $false $false
    "TICK_COMMAND_FIXTURES_PASS command_invocations=$count"
} finally {
    if (Test-Path $root) { Microsoft.PowerShell.Management\Remove-Item -LiteralPath $root -Recurse -Force }
}
