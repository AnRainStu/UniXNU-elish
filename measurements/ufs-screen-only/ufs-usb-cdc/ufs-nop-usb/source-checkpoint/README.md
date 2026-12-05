# Elish bring-up checkpoint (2026-12-06)

This captures the experimental iPadOS 17.7.11 (21H461) board and diagnostic sources. It is not a release or a standalone build bundle.

Observed on the tablet: original launchd runs as PID 1, SpringBoard, backboardd and budd execute, and USB framebuffer capture returns a CRC-verified 1600 × 2560 image. The image still shows the Apple logo; Setup has not been observed starting. LaunchServices (`lsd`) repeatedly aborts. The next candidate adds missing empty Data container directories and extends process tracing; it has built successfully but has not yet been tested on hardware.

External source baselines for the saved patches and board files:

- UniXNU: `fdf81eaa832ce5c850d3c53c698407aa722a4653`
- AdrenoMetal: `85832c3afdbc289f95b1939cd47ef8c33d87d0d5`
- uefi-pipa: `1f6a1520f84c699a6f748e7b0b0ee72b79c7997b`

The measurement scripts were used with local firmware, SDK, driver archives, and RAM Data inputs. Those inputs, the generated `package/GpuFirmwareA650.c` vendor firmware arrays, build outputs and raw device logs are not included. The `device` directory also uses local links to the board's configs, drivers, kits, package and patches directories.
