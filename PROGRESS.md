# Iris 0.2 preview
C17 handles monitoring, settings, layout, security checks and native controls. The C-compatible visual.cpp bridge owns Direct2D, DirectWrite, DXGI and WIC COM resources. The sampler owns PDH and IP Helper data. The UI consumes immutable double-buffered samples and keeps up to 600 history points per chart.

Local Windows x64 cross-build and Linux model and theme tests passed. Windows CI records build and installer results separately. Windows 11 interactive acceptance, assistive technology, hardware-specific counters and device-loss recovery require further validation.

Current limits include 8192 process rows, 48 tree levels, four named layouts, three gradient stops, five font choices, local image previews and current-user Run string entries. The graphics chart displays peak process-engine utilization. GPU temperature, per-adapter usage histories, process command lines, arbitrary font selection, native backdrops and a complete accessibility audit are outstanding. No automatic elevation, network theme assets, analytics or update service.
