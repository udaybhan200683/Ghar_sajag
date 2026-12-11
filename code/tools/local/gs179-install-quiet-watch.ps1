# Run under the existing Windows administrator procedure.
$ErrorActionPreference = 'Stop'
$name = 'Ghar Sajag GS-179 Trusted Wi-Fi Reconnect'
$task = Get-ScheduledTask -TaskName $name -TaskPath '\'
if (@($task.Actions).Count -ne 1) { throw 'Unexpected watcher action count' }

$hostPath = Join-Path ([Environment]::SystemDirectory) 'wscript.exe'
$destination = Join-Path ([Environment]::GetFolderPath('ProgramFiles')) 'GharSajagQuietWatch'
$wrapper = Join-Path $destination 'gs179-quiet-watch.vbs'
$arguments = '//B //NoLogo "' + $wrapper + '"'
$expected = '3abb46cc7cd623a379f32c91b23f78f2be897d571983fb0d33e40bd623253287'
$old = $task.Actions[0]
$installed = $old.Execute -eq $hostPath -and $old.Arguments -eq $arguments
$proxy = '\\wsl.localhost\Ubuntu\home\udaybhan\projects\Ghar_sajag_r1\code\tools\local\gs179-windows-lan-proxy.ps1'
$linux = '/home/udaybhan/projects/Ghar_sajag_r1/code/tools/local/gs179-laptop-server.sh'
if (!$installed -and ($old.Execute -ne (Join-Path ([Environment]::SystemDirectory) 'WindowsPowerShell\v1.0\powershell.exe') -or
    $old.Arguments -notmatch ('^-NoProfile (?:-WindowStyle Hidden )?-ExecutionPolicy Bypass -File "' + [regex]::Escape($proxy) + '" -Action Watch -LinuxScriptPath "' + [regex]::Escape($linux) + '"$') -or
    $old.WorkingDirectory)) { throw 'Unexpected watcher action' }

if (!(Test-Path -LiteralPath $destination)) {
    New-Item -Path $destination -ItemType Directory | Out-Null
}
foreach ($path in @($destination, $wrapper)) {
    if ((Test-Path -LiteralPath $path) -and ((Get-Item -LiteralPath $path).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Quiet watcher installation cannot use a reparse point'
    }
}
if (!(Test-Path -LiteralPath $wrapper)) {
    $source = Join-Path $PSScriptRoot 'gs179-quiet-watch.vbs'
    if ((Get-FileHash -LiteralPath $source).Hash -ne $expected) { throw 'Reviewed wrapper fingerprint mismatch' }
    Copy-Item -LiteralPath $source -Destination $wrapper
}
if ((Get-FileHash -LiteralPath $wrapper).Hash -ne $expected) { throw 'Installed wrapper fingerprint mismatch' }

if (!$installed) {
    $action = New-ScheduledTaskAction -Execute $hostPath -Argument $arguments
    Set-ScheduledTask -TaskName $name -TaskPath $task.TaskPath -Action $action | Out-Null
}
$actual = (Get-ScheduledTask -TaskName $name -TaskPath $task.TaskPath).Actions
if (@($actual).Count -ne 1 -or $actual.Execute -ne $hostPath -or $actual.Arguments -ne $arguments) {
    throw 'Quiet watcher action readback failed'
}
Write-Output 'QUIET_WATCH_ACTION_VERIFIED'
