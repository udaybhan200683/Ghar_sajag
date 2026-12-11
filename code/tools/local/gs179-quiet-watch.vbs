' Windowless Task Scheduler entry point for the existing trusted Wi-Fi watcher.
Option Explicit
Dim shell, root, proxy, launcher, powershell, command
Set shell = CreateObject("WScript.Shell")
root = "\\wsl.localhost\Ubuntu\home\udaybhan\projects\Ghar_sajag_r1\code\tools\local\"
proxy = root & "gs179-windows-lan-proxy.ps1"
launcher = "/home/udaybhan/projects/Ghar_sajag_r1/code/tools/local/gs179-laptop-server.sh"
powershell = shell.ExpandEnvironmentStrings("%SystemRoot%") & "\System32\WindowsPowerShell\v1.0\powershell.exe"
command = Quote(powershell) & " -NoProfile -NonInteractive -WindowStyle Hidden -ExecutionPolicy Bypass -File " & Quote(proxy) & " -Action Watch -LinuxScriptPath " & Quote(launcher)
WScript.Quit shell.Run(command, 0, True)

Function Quote(value)
    Quote = Chr(34) & value & Chr(34)
End Function
