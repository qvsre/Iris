# Iris
**See beneath the surface.** A native Windows x64 system monitor by Dolores.

<img src="Iris.png" width="120" alt="Lavender jellyfish">

[Download a preview](https://github.com/qvsre/Iris/releases) and open IrisSetup.exe. Close an older copy first. The installer is unsigned. It creates a per-user Start menu shortcut and an Installed apps entry.

## Make it yours
Open **Appearance** to choose a palette or adjust individual colors, gradient, font, density, spacing, image placement and graph history. Changes preview behind the movable editor. Apply saves them. Cancel discards the preview. Use Installed fonts to choose a local typeface. Window material requests Mica or acrylic on supported desktops. Import and export share colors and presentation settings without sharing image files or paths.

**Layouts** stores four workspaces. Choose a widget and select Hidden, one or two columns, or a full row. Drag cards to exchange them, drag their bottom-right corner horizontally to resize, or use the layout controls. Right-click the dashboard to open Layouts. A GPU or disk chart can be unavailable while counters warm up or if a driver does not expose them. System lists per-adapter totals, logical CPU readings, volumes and memory. Network totals include active hardware interfaces, and GPU shows the busiest reported process engine.

## Processes and management
Filter by name or PID. Click a column to sort. Press Space on a tree row to fold or expand it. Double-click for a snapshot and offline file signature details. Command lines can contain secrets. Hide the inspector before sharing your screen. A missing signature alone says nothing about safety. View changes sampling and columns. Pause freezes collection after any pending sample. Process I/O includes non-disk transfers. Forced termination can lose work.

Services requests Windows permissions without elevation. Startup handles current-user Run strings and preserves disabled entries under the current user's Software\\Dolores\\Iris\\DisabledStartup key. Restore them before uninstalling if desired. Windows policy and other startup controls can override Run. Uninstall preserves user settings in %LOCALAPPDATA%\\Iris and disabled entries.

## Development
Use Visual Studio 2022 with Desktop development with C++, a Windows SDK and CMake 3.21 or later.

```powershell
cmake --preset windows
cmake --build --preset release
ctest --preset release --output-on-failure
.\build\Release\Iris.exe
```

Use the debug preset for debug builds. With NSIS 3 installed, copy build/Release/Iris.exe into the source root and run makensis setup.nsi to package. On Linux use cmake -S . -B build, cmake --build build and ctest --test-dir build for portable tests. The isolated CI script installs and removes a disposable copy. See PROGRESS.md for limitations.
