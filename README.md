# Iris
**See beneath the surface.** A native Windows 11 x64 process monitor by Dolores.

![Jellyfish emblem](Iris.png)

## Build and run
Use a Visual Studio 2022 developer shell with Desktop development with C++, a Windows SDK and CMake 3.21 or newer.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\build\Release\Iris.exe
```

Use Debug in place of Release for a debug build. On Linux only the portable model tests are built by CMake.

Search by executable or partial PID. Click a header to sort, drag to reorder, or use View to show columns, adjust sampling and change the accent. Double-click for process details. The Process menu also offers close, forced termination and priority changes. Save work first. Forced termination skips cleanup. Test only with disposable processes.

A dash indicates missing data or an unavailable sampling baseline. I/O includes non-disk transfers. CPU uses system time deltas and may be inaccurate across multiple processor groups. The process limit is 8192. Settings last for this session. See PROGRESS.md for scope and validation.
