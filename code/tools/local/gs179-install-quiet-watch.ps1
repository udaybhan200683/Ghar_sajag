$ErrorActionPreference='Stop'
$name='Ghar Sajag GS-179 Trusted Wi-Fi Reconnect'
$task=Get-ScheduledTask -TaskName $name
if (@($task.Actions).Count -eq 1 -and $task.Actions.Execute -match '\\wscript\.exe$' -and $task.Actions.Arguments -match 'gs179-quiet-watch\.vbs"$') { return }
if (@($task.Actions).Count -ne 1 -or $task.Actions.Arguments -notmatch ' -Action Watch ' -or $task.Actions.Execute -notmatch '\\powershell\.exe$') { throw 'Unexpected watcher action' }
$wrapper='\\wsl.localhost\Ubuntu\home\udaybhan\projects\Ghar_sajag_r1\code\tools\local\gs179-quiet-watch.vbs'
$action=New-ScheduledTaskAction -Execute "$env:WINDIR\System32\wscript.exe" -Argument ('//B //NoLogo "' + $wrapper + '"')
Set-ScheduledTask -TaskName $name -TaskPath $task.TaskPath -Action $action | Out-Null
(Get-ScheduledTask -TaskName $name).Actions.Execute
