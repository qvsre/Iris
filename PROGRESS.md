# Validation and limits

See the [Windows workflow](https://github.com/qvsre/Iris/actions/workflows/windows.yml) for Debug and Release results and the [installer workflow](https://github.com/qvsre/Iris/actions/workflows/preview.yml) for packaged runtime checks.

| Coverage | Method |
| --- | --- |
| Process identity, counter deltas | Portable C fixtures |
| JSON import, migration and layout persistence | Portable round trips, invalid inputs and allocation failure |
| GPU temperatures and adapter histories | Controlled driver values, changing adapter order, missing counters and ring-buffer rollover |
| Windows rendering and accessibility | Direct2D render target recreation, chart bounds and accessible name lookup |
| Installation and recovery | Disposable Windows Server 2022 runner, live process list, navigation, widget changes, relaunch, damaged settings and uninstall |

A hosted server does not substitute for physical GPU or Windows 11 desktop testing. Verify driver temperature values, linked adapters, Narrator, NVDA, mixed-DPI monitors, Mica and acrylic on appropriate devices. Hardware counters can be unavailable. No destructive service or startup tests run against user systems.

The process view supports 8,192 rows and up to 48 tree levels. GPU history supports 16 hardware adapters, physical index zero and up to 128 engines per adapter. Settings retain four named layouts. Installed-app startup control is limited to supported current-user Run strings.

## Performance reference

The [0.2 Preview 2 run](https://github.com/qvsre/Iris/actions/runs/53199910299) measured 0.63% total CPU and 42.7 MiB working set with 126 rows, then 0.00% CPU and 42.7 MiB paused. These were five-second samples on four logical processors. Compare like environments and consult the latest installer run for newer measurements.
