<div align="center">
  <img src="Iris.png" alt="Iris lavender jellyfish" width="104">
  <h1>Iris</h1>
  <p><strong>See beneath the surface.</strong></p>
  <p>A native Windows system monitor with per-GPU history, a customizable dashboard and keyboard-accessible readings.</p>
  <p>
    <a href="https://github.com/qvsre/Iris/actions/workflows/windows.yml"><img alt="Windows build and tests" src="https://github.com/qvsre/Iris/actions/workflows/windows.yml/badge.svg"></a>
    <a href="https://github.com/qvsre/Iris/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/qvsre/Iris?color=9873df"></a>
    <a href="LICENSE"><img alt="MIT license" src="https://img.shields.io/badge/license-MIT-40786c"></a>
  </p>
  <p><strong><a href="https://github.com/qvsre/Iris/releases/latest/download/IrisSetup.exe">Download for Windows x64</a></strong> · <a href="https://github.com/qvsre/Iris/releases/latest">Release notes and checksum</a> · <a href="CONTRIBUTING.md">Contribute</a></p>
</div>

## Get started

1. Close any running copy of Iris. Download and run **IrisSetup.exe** for Windows 11 x64.
2. Open **Iris** from Start. Installation is per user. Windows may show a SmartScreen warning because the installer is unsigned.
3. Open **Graphics** to choose an adapter, or **Appearance** to preview a palette. Select **Apply** to save or **Cancel** to discard changes.

To verify a download, compare the output of `Get-FileHash .\IrisSetup.exe -Algorithm SHA256` with the checksum on the release page. Uninstall through **Settings → Apps → Installed apps**. Preferences and disabled startup entries are retained.

## Explore your system

| View | What you can do |
| --- | --- |
| Overview | Follow CPU, memory, disk, network, GPU and process counts. Drag cards to swap them or resize from a lower corner. |
| Graphics | Switch adapters without losing their histories. Compare utilization, temperature, dedicated memory and shared memory. |
| Processes | Filter by name or PID, sort columns, expand the process tree and inspect a process before requesting changes. |
| System | Check logical processor activity, memory and commit limits, storage volumes, adapter totals and battery information. |
| Services and Startup | Inspect a service or manage current-user Run entries. Changes require confirmation and Windows permissions. |
| Appearance and Layouts | Adjust fonts, gradients, backgrounds and motion. Save four named layouts and choose line, area or bar charts. |

## Keyboard and accessibility

| Shortcut | Action |
| --- | --- |
| Ctrl + 1, 2 or 3 | Overview, Processes or System |
| Ctrl + G | Graphics |
| Ctrl + R | Open a stable text snapshot of chart values and ranges |
| Alt + R in Readings | Refresh the snapshot |
| Ctrl + F | Focus process search |
| Arrow keys on a chart | Move among visible charts |
| Ctrl + Arrow on Overview | Swap widgets |
| Space | Open Layouts on Overview or toggle a branch in the process tree |
| Enter on a process | Inspect the selected process |

Iris uses native Windows controls and accessibility labels. It follows system high contrast and reduced motion preferences. Use Readings to review text without the values changing as you read.

## Reading the graphs

Windows driver support varies. Missing values appear as unavailable. The Graphics view tracks up to 16 DXGI hardware adapters by locally unique identifier. It sums process activity per engine and displays the busiest engine, not a sum across unrelated engines. Linked adapters use physical index zero. Temperature comes from the Windows driver performance interface, without an added kernel driver. Charts keep up to 600 samples in memory.

Network throughput totals active hardware interfaces. Process I/O includes transfers other than disk access. An unsigned executable alone is not evidence of malicious activity.

## Privacy and safety

Iris runs locally without an analytics service. Settings and a bounded diagnostic log reside in `%LOCALAPPDATA%\Iris`. Exported themes omit local background paths. Command lines can contain secrets. Close the inspector before sharing screenshots.

Save work before terminating processes or stopping services. Restore startup entries before uninstalling if you want them to run again. See [Security](SECURITY.md) for access boundaries and reporting guidance.

## Build from source

Use Visual Studio 2022 with Desktop development with C++, the Windows SDK and CMake 3.21 or later.

```powershell
cmake --preset windows
cmake --build --preset release
ctest --preset release --output-on-failure
.\build\Release\Iris.exe
```

[Development and packaging](CONTRIBUTING.md) · [Change log](CHANGELOG.md) · [Validation and limits](PROGRESS.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)

Copyright © 2027 Dolores. Distributed under the [MIT License](LICENSE).
