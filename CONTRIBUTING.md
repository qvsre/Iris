# Contributing to Iris

Start with a small change and a reproducible example. Search [existing issues](https://github.com/qvsre/Iris/issues) before filing a bug. Redact account names, paths, command lines and tokens.

## Code map

| Files | Responsibility |
| --- | --- |
| Iris.c, Iris.rc, access.c | Win32 lifecycle, controls, dialogs, navigation and accessibility annotations |
| monitor.c, model.h, extra.c | Background sampling, process identity and Windows management |
| gpu.c, gpu.h | Driver value validation, performance counter matching and independent GPU histories |
| visual.cpp, visual.h | C-compatible Direct2D, DirectWrite, DXGI and WIC bridge |
| studio.c, theme.c | Appearance previews, layout editing and validated local JSON |
| setup.nsi, smoke.ps1 | Per-user installer and isolated Windows acceptance tests |

Keep portable logic in C17. Close Windows handles on every exit path. Use the existing C interface for graphics. Preserve the Winsock header order. Avoid changing vendored cJSON in unrelated patches.

## Verify a change

Follow the [Windows build instructions](README.md#build-from-source) for both debug and release. On Linux or macOS, run the portable suites with CMake.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Use clang-format on changed first-party C and C++ files. Add regression tests to the relevant suite. Use controlled fixtures for PID reuse, process actions, GPU readings and unavailable counters. Never stop unrelated processes or services during testing.

For UI changes, try Tab and Shift+Tab, high contrast, increased scaling and reduced motion. Check Readings with a screen reader. For GPU changes, include the driver and Windows versions and distinguish fixture results from hardware measurements.

## Package locally

Build Release first. Install NSIS 3, then run the following in the repository root.

```powershell
Copy-Item build\Release\Iris.exe .
makensis setup.nsi
Get-FileHash .\IrisSetup.exe -Algorithm SHA256
```

The installer smoke test is intended only for a disposable Windows runner. It installs Iris, drives its windows, alters test settings and uninstalls the app. Do not run it in your personal profile.

Submit a pull request with the user-visible effect, test results, limitations and any new dependencies. Do not commit binaries, private diagnostics or signing material.
