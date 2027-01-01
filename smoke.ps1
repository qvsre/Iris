# Run only on an isolated Windows CI worker.
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true') { throw 'Requires an isolated Actions runner' }
$dir = Join-Path $env:LOCALAPPDATA 'Programs\Dolores\Iris'
$link = Join-Path ([Environment]::GetFolderPath('Programs')) 'Iris.lnk'
$key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Dolores.Iris'
if ((Test-Path $dir) -or (Test-Path $link) -or (Test-Path $key)) { throw 'Existing installation' }
$setup = Start-Process .\IrisSetup.exe -ArgumentList '/S' -PassThru
if (!$setup.WaitForExit(60000) -or $setup.ExitCode) { throw 'Installation failed' }
if (!(Test-Path $link) -or !(Test-Path $key)) { throw 'Missing shortcut or registration' }
if ((Get-FileHash "$dir\Iris.exe").Hash -ne (Get-FileHash .\Iris.exe).Hash) { throw 'Payload mismatch' }
Write-Host 'Installation, shortcut, registration and binary comparison passed'
Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class IrisUI {
 [DllImport("user32.dll", CharSet=CharSet.Unicode)]
 public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string cls, IntPtr title);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)]
 public static extern IntPtr SendMessage(IntPtr hwnd, int msg, IntPtr wp, StringBuilder lp);
}
'@
$app = Start-Process "$dir\Iris.exe" -PassThru
try {
  for ($i=0; $i -lt 30; $i++) {
    Start-Sleep -Seconds 1
    $app.Refresh()
    if ($app.HasExited) { throw "Iris exited: $($app.ExitCode)" }
    $win = $app.MainWindowHandle
    Write-Host "Window handle: $win"
    if (!$win.ToInt64()) { continue }
    $list = [IrisUI]::FindWindowEx($win,0,'SysListView32',[IntPtr]::Zero)
    $status = [IrisUI]::FindWindowEx($win,0,'Static',[IntPtr]::Zero)
    Write-Host "Process list: $list. Summary: $status"
    if (!$list.ToInt64() -or !$status.ToInt64()) { continue }
    $count = [IrisUI]::SendMessage($list,0x1004,0,$null).ToInt32()
    $text = [Text.StringBuilder]::new(512)
    [void][IrisUI]::SendMessage($status,13,512,$text)
    Write-Host "$count rows / $text"
    if ($count -gt 0 -and $text.ToString() -match 'CPU\s+\d+\.\d+%' -and $app.Responding) { break }
  }
  if ($i -ge 30) { throw 'No live process list and CPU reading' }
  if (!$app.CloseMainWindow() -or !$app.WaitForExit(15000) -or $app.ExitCode) { throw 'Shutdown failed' }
} finally {
  if (!$app.HasExited) { $app.Kill() }
}
Start-Process "$dir\Uninstall.exe" -ArgumentList '/S' -Wait
if ((Test-Path "$dir\Iris.exe") -or (Test-Path $link) -or (Test-Path $key)) { throw 'Incomplete uninstall' }
Write-Host 'Launch, live sampling, clean shutdown and uninstall passed'
