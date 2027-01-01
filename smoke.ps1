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
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr w,int id);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr GetProp(IntPtr w,string name);
 [DllImport("user32.dll")] public static extern IntPtr GetWindow(IntPtr w,int cmd);
 [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr w);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern bool PostMessage(IntPtr w,int msg,IntPtr a,IntPtr b);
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
  $chart = [IrisUI]::GetDlgItem($win,76)
  if (![IrisUI]::GetProp($chart,'Iris.Rendered').ToInt64()) { throw 'Direct2D dashboard failed' }
  function Invoke-IrisControl($id) {
    $child = [IrisUI]::GetDlgItem($win,$id)
    if (!$child.ToInt64()) { throw "Missing control $id" }
    [void][IrisUI]::SendMessage($child,245,0,$null)
  }
  function Open-IrisDialog($id) {
    [void][IrisUI]::PostMessage($win,273,$id,0)
    for ($attempt=0; $attempt -lt 60; $attempt++) {
      Start-Sleep -Milliseconds 100
      $popup=[IrisUI]::GetWindow($win,6)
      if ($popup.ToInt64() -and $popup -ne $win) { return $popup }
    }
    throw "Dialog $id failed to open"
  }
  function Exit-IrisDialog($popup,$id) {
    [void][IrisUI]::PostMessage($popup,273,$id,0)
    for ($attempt=0; $attempt -lt 50; $attempt++) {
      Start-Sleep -Milliseconds 100
      if (![IrisUI]::IsWindow($popup)) { return }
    }
    throw "Dialog failed to close"
  }
  $search=[IrisUI]::GetDlgItem($win,10)
  [void][IrisUI]::SendMessage($search,12,0,[Text.StringBuilder]::new('Iris.exe'))
  $matches=[IrisUI]::SendMessage($list,0x1004,0,$null).ToInt32()
  if ($matches -lt 1 -or $matches -ge $count) { throw 'Search failed' }
  [void][IrisUI]::SendMessage($search,12,0,[Text.StringBuilder]::new(1))
  Invoke-IrisControl 77
  Invoke-IrisControl 77
  Invoke-IrisControl 102
  $details=[Text.StringBuilder]::new(32768)
  [void][IrisUI]::SendMessage([IrisUI]::GetDlgItem($win,75),13,32768,$details)
  if ($details.ToString() -notmatch 'NETWORK' -or $details.ToString() -notmatch 'STORAGE') { throw 'No system report' }
  Invoke-IrisControl 100
  Invoke-IrisControl 108
  $adapter = [IrisUI]::GetDlgItem($win,78)
  if (!$adapter.ToInt64() -or [IrisUI]::SendMessage($adapter,0x146,0,$null).ToInt32() -lt 1) { throw 'Missing GPU picker or no-adapter fallback' }
  $gpuReport=[Text.StringBuilder]::new(2048)
  [void][IrisUI]::SendMessage([IrisUI]::GetDlgItem($win,75),13,2048,$gpuReport)
  if ($gpuReport.ToString() -notmatch 'Temperature|Graphics unavailable') { throw 'Missing temperature or unavailable state' }
  if ($gpuReport.ToString() -match 'Graphics unavailable') { Write-Host 'DXGI reports no hardware GPU on this runner' }
  $snapshot=Open-IrisDialog 35
  $values=[Text.StringBuilder]::new(16384)
  [void][IrisUI]::SendMessage([IrisUI]::GetDlgItem($snapshot,262),13,16384,$values)
  if ($values.ToString() -notmatch 'Processor' -or $values.ToString() -notmatch 'GPU') { throw 'Missing chart text alternative' }
  Exit-IrisDialog $snapshot 2
  Write-Host 'GPU navigation and readable chart values passed'
  Invoke-IrisControl 100
  foreach ($id in 103,104,106) {
    $dlg=Open-IrisDialog $id
    $item = if ($id -eq 106) {223} else {242}
    if (![IrisUI]::GetDlgItem($dlg,$item).ToInt64()) { throw "Missing list in dialog $id" }
    Exit-IrisDialog $dlg 2
  }
  $cfg=Join-Path $env:LOCALAPPDATA 'Iris\config.json'
  foreach ($button in 2,1) {
    $dlg=Open-IrisDialog 105
    $combo=[IrisUI]::GetDlgItem($dlg,201)
    if (!$combo.ToInt64()) { throw 'No palette selector' }
    [void][IrisUI]::SendMessage($combo,0x14e,2,$null)
    [void][IrisUI]::SendMessage($dlg,273,65737,$null)
    [void][IrisUI]::SendMessage($dlg,273,202,$null)
    [void][IrisUI]::SendMessage($dlg,273,203,$null)
    Exit-IrisDialog $dlg $button
    if ($button -eq 2 -and (Test-Path $cfg)) { throw 'Cancel wrote a configuration' }
  }
  if ((Get-Content $cfg -Raw | ConvertFrom-Json).theme.background -ne 0x041418) { throw 'Palette did not persist' }
  $dlg=Open-IrisDialog 106
  $width=[IrisUI]::GetDlgItem($dlg,224)
  [void][IrisUI]::SendMessage($width,0x14e,2,$null)
  [void][IrisUI]::SendMessage($dlg,273,65760,$null)
  Exit-IrisDialog $dlg 1
  $saved=Get-Content $cfg -Raw | ConvertFrom-Json
  if ($saved.layouts[0].width[0] -ne 2 -or $saved.columnOrder.Count -ne 13) { throw 'Layout persistence failed' }
  Write-Host 'Widget resizing and column order persistence passed'
  Write-Host 'Rendering, search, navigation, editor cancellation and theme apply passed'
  foreach ($state in 'active','paused') {
    if ($state -eq 'paused') { Invoke-IrisControl 11 }
    $app.Refresh()
    $startCPU=$app.TotalProcessorTime.TotalSeconds
    $timer=[Diagnostics.Stopwatch]::StartNew()
    Start-Sleep -Seconds 5
    $app.Refresh()
    $load=100*($app.TotalProcessorTime.TotalSeconds-$startCPU)/$timer.Elapsed.TotalSeconds/[Environment]::ProcessorCount
    Write-Host ("{0}: CPU {1:F2}% of machine, working set {2:F1} MiB, {3} logical processors" -f $state,$load,($app.WorkingSet64/1MB),[Environment]::ProcessorCount)
  }
  if (!$app.CloseMainWindow() -or !$app.WaitForExit(15000) -or $app.ExitCode) { throw 'Shutdown failed' }
} finally {
  if (!$app.HasExited) { $app.Kill() }
}
foreach ($corrupt in $false,$true) {
  if ($corrupt) { Set-Content -Path $cfg -Value '{broken' }
  $again=Start-Process "$dir\Iris.exe" -PassThru
  try {
    Start-Sleep -Seconds 4
    $again.Refresh()
    if (!$again.Responding -or !$again.CloseMainWindow() -or !$again.WaitForExit(15000)) { throw 'Relaunch failed' }
    if ((Get-Content $cfg -Raw | ConvertFrom-Json).theme.background -ne 0x041418) { throw 'Theme restore failed' }
  } finally { if (!$again.HasExited) { $again.Kill() } }
}
Write-Host 'Restart and damaged configuration recovery passed'
Start-Process "$dir\Uninstall.exe" -ArgumentList '/S' -Wait
if ((Test-Path "$dir\Iris.exe") -or (Test-Path $link) -or (Test-Path $key)) { throw 'Incomplete uninstall' }
Write-Host 'Launch, live sampling, clean shutdown and uninstall passed'
