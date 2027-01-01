## Iris 0.3.0 for Windows x64

Download **IrisSetup.exe** below. Close Iris before updating, run the installer and launch Iris from Start. This per-user installer is unsigned, so Windows may display a SmartScreen warning.

### New in this release

- Open **Graphics** with **Ctrl+G** to switch GPUs. Each adapter keeps its own history for engine utilization, sensor temperature, dedicated memory and shared memory.
- Open **Readings** with **Ctrl+R** for a stable text snapshot of current values and ranges. Use **Alt+R** in that dialog to refresh it.
- Use **Ctrl+F** to find processes. Keyboard focus, chart labels and native accessibility annotations make navigation easier.
- Iris is now distributed under the MIT license.

Temperature requires a driver that reports Windows graphics performance data. Missing readings appear as unavailable. Windows Server 2022 automation covers installation, graphics rendering, accessible labels and removal. GPU sensor conversion and multi-adapter behavior use test fixtures. Physical GPU readings and Windows 11 desktop behavior still need hardware validation.

[Usage and build guide](https://github.com/qvsre/Iris#readme) · [Report an issue](https://github.com/qvsre/Iris/issues/new)
