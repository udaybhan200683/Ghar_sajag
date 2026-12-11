# One-time reviewed maintenance for the registered Engineering executor.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('InstallReviewedTick','RestoreReviewedBaseline','RecoverBaselineAdmission')][string]$Operation,
    [Parameter(Mandatory)][string]$CandidateSha256
)
$ErrorActionPreference = 'Stop'

function Get-ReviewedHash([string]$Path) {
    (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Assert-ProtectedFile([string]$Path, [string]$OwnerSid) {
    $item = Get-Item -LiteralPath $Path
    $acl = Get-Acl -LiteralPath $Path
    $owner = $acl.GetOwner([Security.Principal.SecurityIdentifier]).Value
    if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint -or
        $owner -notin @('S-1-5-18','S-1-5-32-544')) { throw 'protected_owner_or_path_invalid' }
    foreach ($rule in $acl.GetAccessRules($true,$true,[Security.Principal.SecurityIdentifier])) {
        if ($rule.IdentityReference.Value -notin @('S-1-5-18','S-1-5-32-544',$OwnerSid) -or
            $rule.AccessControlType -ne 'Allow' -or
            ($rule.IdentityReference.Value -eq $OwnerSid -and
             ($rule.FileSystemRights -band [Security.AccessControl.FileSystemRights]'Write,Delete,ChangePermissions,TakeOwnership,DeleteSubdirectoriesAndFiles'))) {
            throw 'protected_acl_invalid'
        }
    }
}

function Assert-ReviewedState($Manifest, [string]$OwnerSid, [string]$Installed, [string]$Canonical, [string]$Expected, [string]$BackupProxy) {
    $names = @('gs179-windows-lan-proxy.ps1','gs179_engineering_validator.py','gs179_verified_endpoint.py','gs117_hil_authorization.py')
    if ($Manifest.schema -ne 'GS179_ENGINEERING_EXECUTOR_V1' -or $Manifest.ownerSid -ne $OwnerSid -or
        $Manifest.authorityHash -cnotmatch '^[a-f0-9]{64}$' -or
        @($Manifest.sources.PSObject.Properties).Count -ne $names.Count -or $Manifest.proxySha256 -ne $Expected) {
        throw 'installation_identity_invalid'
    }
    foreach ($name in $names) {
        $hash = $Manifest.sources.$name
        $installedPath = Join-Path $Installed $name
        $checkCanonical = $name -ne 'gs117_hil_authorization.py'
        if ($BackupProxy -and $name -eq 'gs179-windows-lan-proxy.ps1') {
            $installedPath = $BackupProxy
            $checkCanonical = $false
        }
        if ($hash -cnotmatch '^[a-f0-9]{64}$' -or
            (Get-ReviewedHash $installedPath) -ne $hash -or
            ($checkCanonical -and (Get-ReviewedHash (Join-Path $Canonical $name)) -ne $hash)) {
            throw 'reviewed_snapshot_mismatch'
        }
    }
    if ($Manifest.sources.'gs179-windows-lan-proxy.ps1' -ne $Expected) { throw 'reviewed_proxy_mismatch' }
}

function Assert-ExecutorDacl([string]$Descriptor, [string]$OwnerSid) {
    $dacl = [Security.AccessControl.RawSecurityDescriptor]::new($Descriptor).DiscretionaryAcl
    if ($null -eq $dacl) { throw 'executor_task_dacl_invalid' }
    $rights = @{}
    foreach ($ace in $dacl) {
        if ($ace -isnot [Security.AccessControl.CommonAce] -or $ace.AceType -ne 'AccessAllowed' -or
            $ace.AceFlags -ne 'None' -or $ace.IsCallback) { throw 'executor_task_dacl_invalid' }
        $sid = $ace.SecurityIdentifier.Value
        $mask = $ace.AccessMask
        if ($mask -eq 268435456) { $mask = 2032127 } # GA to FA
        if ($mask -eq -1610612736) { $mask = 1179817 } # GR/GX to FR/FX
        $rights[$sid] = $rights[$sid] -bor $mask
    }
    if ($rights.Count -ne 3 -or $rights['S-1-5-18'] -ne 2032127 -or
        $rights['S-1-5-32-544'] -ne 2032127 -or $rights[$OwnerSid] -ne 1179817) {
        throw 'executor_task_dacl_invalid'
    }
}

function Write-ExistingBytes([string]$Path, [byte[]]$Bytes) {
    # Preserve the original file's owner and DACL. The disabled task and
    # persistent journal cover even an interrupted in-place write.
    $stream = [IO.File]::Open($Path, 'Truncate', 'Write', 'None')
    try { $stream.Write($Bytes, 0, $Bytes.Length); $stream.Flush($true) }
    finally { $stream.Dispose() }
}

function Invoke-ReviewedWrite($Writes) {
    $attempted = @()
    try {
        foreach ($write in $Writes) {
            $attempted += $write
            Write-ExistingBytes $write.Path $write.After
        }
    } catch {
        try {
            for ($i = $attempted.Count - 1; $i -ge 0; $i--) {
                $entry = $attempted[$i]
                Write-ExistingBytes $entry.Path $entry.Before
                if ([Convert]::ToBase64String([IO.File]::ReadAllBytes($entry.Path)) -cne
                    [Convert]::ToBase64String($entry.Before)) { throw 'rollback_readback_mismatch' }
            }
        } catch { throw 'maintenance_rollback_failed_executor_remains_disabled' }
        throw 'maintenance_write_failed_rolled_back'
    }
}

function Assert-WindowsQuiescent($TaskState, $SessionTasks, $Tcp, $Udp, $Mappings) {
    if ($TaskState -notin @('Ready','Disabled') -or @($SessionTasks).Count -or
        @($Tcp).Count -or @($Udp).Count -or ($Mappings -match '^\s*\S+\s+8445\s+')) {
        throw 'ingress_not_quiescent'
    }
}

function Complete-ReviewedTransaction($Verify, $Enable, $RemovePending, $RemoveAdmission) {
    & $Verify
    & $Enable
    & $RemovePending
    & $RemoveAdmission
}

function Recover-BaselineAdmission($Pending, $TaskState, $Verify, $RemoveAdmission) {
    if ($Pending -or $TaskState -ne 'Ready') { throw 'baseline_admission_recovery_blocked' }
    & $Verify
    & $RemoveAdmission
}

$baseline = '8c3f3ecd83e5bf854a5188028fa87fe8cc823b49d0638e1b806d7307c5ff9056'
$reviewed = '52dd8f71092b90f7699672a389da5ad2eb31dd96b2ccd9a549d9a0f62f37fbb1'
if ($CandidateSha256 -cne $reviewed) { throw 'candidate_not_reviewed' }
$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = [Security.Principal.WindowsPrincipal]::new($identity)
if (!$principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { throw 'administrator_required' }

$base = 'C:\ProgramData\GharSajagEngineeringIngress'
$canonical = '\\wsl.localhost\Ubuntu\home\udaybhan\projects\Ghar_sajag_r1\code\tools\local'
$name = 'gs179-windows-lan-proxy.ps1'
$proxy = Join-Path $base $name
$source = Join-Path $canonical $name
$manifestPath = Join-Path $base 'installation.json'
$backup = Join-Path $base 'reviewed-tick-baseline'
$pending = Join-Path $backup 'pending'
$taskName = 'GharSajag-Engineering-Ingress'
$sid = $identity.User.Value
foreach ($path in @($base,$manifestPath,$proxy) + @(Get-ChildItem -LiteralPath $base -Filter '*.py' | ForEach-Object FullName)) {
    Assert-ProtectedFile $path $sid
}
$lockPath = Join-Path $base 'reviewed-tick-maintenance.lock'
if ((Test-Path -LiteralPath $lockPath) -and ((Get-Item -LiteralPath $lockPath).Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'maintenance_lock_path_invalid' }
$transactionLock = [IO.File]::Open($lockPath, 'OpenOrCreate', 'ReadWrite', 'None')
try {
    $task = Get-ScheduledTask -TaskName $taskName -TaskPath '\'
    $exe = Join-Path ([Environment]::SystemDirectory) 'WindowsPowerShell\v1.0\powershell.exe'
    if ($task.Principal.UserId -match '^S-1-') { $taskSid = $task.Principal.UserId }
    else { $taskSid = ([Security.Principal.NTAccount]::new($task.Principal.UserId)).Translate([Security.Principal.SecurityIdentifier]).Value }
    $expectedArgs = '-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "' + $proxy + '" -Action RunEngineeringExecutor -EndpointKind PhysicalHubIngress'
    $hiddenArgs = '-WindowStyle Hidden ' + $expectedArgs
    if (@($task.Actions).Count -ne 1 -or $task.Actions.Execute -ne $exe -or
        $task.Actions.Arguments -notin @($expectedArgs,$hiddenArgs) -or $task.Actions.WorkingDirectory -or
        $taskSid -ne $sid -or $task.Principal.LogonType -ne 'S4U' -or $task.Principal.RunLevel -ne 'Highest') {
        throw 'executor_task_identity_invalid'
    }
    $scheduler = New-Object -ComObject 'Schedule.Service'
    $scheduler.Connect()
    $registered = $scheduler.GetFolder('\').GetTask($taskName)
    $descriptor = $registered.GetSecurityDescriptor(7)
    Assert-ExecutorDacl $descriptor $sid
    if (@($task.Triggers | Where-Object { $_ }).Count -ne 0 -or
        $task.Settings.MultipleInstances -ne 'IgnoreNew' -or
        $task.Settings.ExecutionTimeLimit -ne 'PT3M' -or
        $task.Settings.DisallowStartIfOnBatteries -or $task.Settings.StopIfGoingOnBatteries) {
        throw 'executor_task_settings_invalid'
    }

    # Publish exclusion before observing controller locks. Startup checks
    # this marker after taking its per-directory lock.
    $admission = Join-Path $base 'reviewed-tick-admission'
    if (!(Test-Path -LiteralPath $admission)) {
        New-Item -Path $admission -ItemType File | Out-Null
        Set-Acl -LiteralPath $admission -AclObject (Get-Acl -LiteralPath $manifestPath)
    }
    Assert-ProtectedFile $admission $sid
    $guard = Join-Path $base 'gs179-tick-maintenance-guard.py'
    Assert-ProtectedFile $guard $sid
    $guardBytes = [IO.File]::ReadAllBytes($guard)
    $guardHash = [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash($guardBytes)).Replace('-','').ToLowerInvariant()
    if ($guardHash -cne 'bf3b91113af3cf467272de2c57c5bcdd72e27bad9b5813f9cf78984c47a19635') { throw 'reviewed_guard_fingerprint_mismatch' }
    $guardCode = "import base64;exec(compile(base64.b64decode('" + [Convert]::ToBase64String($guardBytes) + "'),'<reviewed guard>','exec'))"
    $wsl = Join-Path ([Environment]::SystemDirectory) 'wsl.exe'
    $proof = & $wsl --distribution Ubuntu --user udaybhan --exec /usr/bin/python3 -I -S -c $guardCode
    if ($LASTEXITCODE -ne 0 -or @($proof).Count -ne 1 -or $proof -cne 'REVIEWED_TICK_GUARD_PASS') {
        throw 'controller_maintenance_guard_failed'
    }
    $tcp = @(Get-NetTCPConnection -State Listen -ErrorAction Stop | Where-Object LocalPort -eq 8445)
    $udp = @(Get-NetUDPEndpoint -ErrorAction Stop | Where-Object LocalPort -eq 4468)
    $mappings = & netsh.exe interface portproxy show all
    if ($LASTEXITCODE -ne 0) { throw 'portproxy_observation_failed' }
    Assert-WindowsQuiescent $task.State @(Get-ScheduledTask | Where-Object TaskName -like 'GharSajag-PhysicalIngress-*') $tcp $udp $mappings

    if ($Operation -eq 'RecoverBaselineAdmission') {
        Recover-BaselineAdmission (Test-Path -LiteralPath $pending) $task.State {
            Assert-ReviewedState (Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json) $sid $base $canonical $baseline
        } {
            Remove-Item -LiteralPath $admission
        }
        Write-Output 'REVIEWED_BASELINE_ADMISSION_RECOVERED'
        return
    }

    if ($Operation -eq 'InstallReviewedTick') {
        if ($task.State -ne 'Ready' -or (Test-Path -LiteralPath $pending)) { throw 'maintenance_already_started' }
        if (Test-Path -LiteralPath $backup) {
            Assert-ProtectedFile $backup $sid
            # Only archive preparation evidence after the reviewed baseline
            # is revalidated below. Preserve the prior attempt verbatim.
            $archive = Join-Path $base ('reviewed-tick-preparation-' + [guid]::NewGuid().ToString('N'))
        }
        $candidate = Join-Path $base 'gs179-reviewed-tick-candidate.ps1'
        Assert-ProtectedFile $candidate $sid
        if ((Get-ReviewedHash $candidate) -ne $reviewed) { throw 'candidate_fingerprint_mismatch' }
        $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
        Assert-ReviewedState $manifest $sid $base $canonical $baseline
        if ($archive) { Move-Item -LiteralPath $backup -Destination $archive }
        New-Item -Path $backup -ItemType Directory | Out-Null
        $acl = Get-Acl -LiteralPath $backup
        $acl.SetOwner([Security.Principal.SecurityIdentifier]::new('S-1-5-32-544'))
        Set-Acl -LiteralPath $backup -AclObject $acl
        Assert-ProtectedFile $backup $sid
        foreach ($path in @($proxy,$manifestPath)) {
            $target = Join-Path $backup (Split-Path $path -Leaf)
            Copy-Item -LiteralPath $path -Destination $target
            Set-Acl -LiteralPath $target -AclObject (Get-Acl -LiteralPath $path)
            Assert-ProtectedFile $target $sid
            if ((Get-ReviewedHash $target) -ne (Get-ReviewedHash $path)) { throw 'backup_fingerprint_mismatch' }
        }
        # Preserve the review evidence independently of mutable Scheduler state.
        $taskXml = Export-ScheduledTask -TaskName $taskName -TaskPath '\'
        foreach ($entry in @{ 'task.xml'=$taskXml; 'task.sddl'=$descriptor; 'baseline-manifest.sha256'=(Get-ReviewedHash $manifestPath) }.GetEnumerator()) {
            $evidence = Join-Path $backup $entry.Key
            [IO.File]::WriteAllText($evidence, $entry.Value)
            Set-Acl -LiteralPath $evidence -AclObject (Get-Acl -LiteralPath $manifestPath)
            Assert-ProtectedFile $evidence $sid
        }
        $manifest.proxySha256 = $reviewed
        $manifest.sources.$name = $reviewed
        $newProxy = [IO.File]::ReadAllBytes($candidate)
        if ([BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash($newProxy)).Replace('-','').ToLowerInvariant() -ne $reviewed) { throw 'candidate_changed_during_read' }
        $newManifest = [Text.Encoding]::UTF8.GetBytes(($manifest | ConvertTo-Json -Depth 5))
        $targetHash = $reviewed
    } else {
        foreach ($path in @($backup,(Join-Path $backup $name),(Join-Path $backup 'installation.json'))) {
            Assert-ProtectedFile $path $sid
        }
        foreach ($file in @('task.xml','task.sddl','baseline-manifest.sha256')) {
            Assert-ProtectedFile (Join-Path $backup $file) $sid
        }
        if ((Get-Content (Join-Path $backup 'task.sddl') -Raw) -ne $descriptor -or
            (Get-Content (Join-Path $backup 'baseline-manifest.sha256') -Raw) -ne
            (Get-ReviewedHash (Join-Path $backup 'installation.json'))) { throw 'rollback_evidence_mismatch' }
        $oldManifest = Get-Content -LiteralPath (Join-Path $backup 'installation.json') -Raw | ConvertFrom-Json
        # Validate baseline backups and every unchanged protected module.
        Assert-ReviewedState $oldManifest $sid $base $canonical $baseline (Join-Path $backup $name)
        if (!(Test-Path -LiteralPath $pending)) {
            Assert-ReviewedState (Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json) $sid $base $canonical $reviewed
        } else {
            Assert-ProtectedFile $pending $sid
                if ($task.State -ne 'Disabled') {
                # Before task disable or after enable, only coherent artifacts
                # can be recovered under an interrupted marker.
                $live = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
                if ($live.proxySha256 -notin @($baseline,$reviewed)) { throw 'interrupted_transaction_incoherent' }
                Assert-ReviewedState $live $sid $base $canonical $live.proxySha256
            }
        }
        $newProxy = [IO.File]::ReadAllBytes((Join-Path $backup $name))
        $newManifest = [IO.File]::ReadAllBytes((Join-Path $backup 'installation.json'))
        $targetHash = $baseline
    }
    if (!(Test-Path -LiteralPath $pending)) {
        New-Item -Path $pending -ItemType File | Out-Null
        Set-Acl -LiteralPath $pending -AclObject (Get-Acl -LiteralPath $manifestPath)
    }
    Assert-ProtectedFile $pending $sid
    Write-ExistingBytes $pending ([Text.Encoding]::UTF8.GetBytes($Operation))
    Disable-ScheduledTask -TaskName $taskName -TaskPath '\' | Out-Null
    if ((Get-ScheduledTask -TaskName $taskName -TaskPath '\').State -ne 'Disabled') { throw 'executor_disable_not_verified' }
    if ($registered.GetInstances(0).Count) { throw 'executor_in_flight' }
    $writes = @(
        @{Path=$proxy; After=$newProxy},
        @{Path=$manifestPath; After=$newManifest},
        @{Path=$source; After=$newProxy}
    )
    foreach ($write in $writes) { $write.Before = [IO.File]::ReadAllBytes($write.Path) }
    Invoke-ReviewedWrite $writes
    Complete-ReviewedTransaction {
        Assert-ReviewedState (Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json) $sid $base $canonical $targetHash
        foreach ($path in @($proxy,$manifestPath)) { Assert-ProtectedFile $path $sid }
        $afterDescriptor = $registered.GetSecurityDescriptor(7)
        Assert-ExecutorDacl $afterDescriptor $sid
        if ($afterDescriptor -ne $descriptor) { throw 'executor_task_security_changed' }
    } {
        Enable-ScheduledTask -TaskName $taskName -TaskPath '\' | Out-Null
        if ((Get-ScheduledTask -TaskName $taskName -TaskPath '\').State -ne 'Ready') {
            throw 'executor_enable_not_verified'
        }
    } {
        Remove-Item -LiteralPath $pending
    } {
        Remove-Item -LiteralPath $admission
    }
    Write-Output 'REVIEWED_TICK_MAINTENANCE_VERIFIED'
} finally { $transactionLock.Dispose() }
