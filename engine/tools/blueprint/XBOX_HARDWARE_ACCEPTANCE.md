# Beta 8.2 original Xbox hardware acceptance

Status: NOT RUN — needs a physical original Xbox and a desktop Studio host. CI builds and xemu are separate evidence, not certification. Use a known-good Xbox installation and an exported test game; keep backups. Never expose the debugger to the internet.

## Record each run

- Exact release commit, asset checksum, console revision, RAM (64/128 MiB), CPU stock/upgraded, dashboard, video cable/region, display mode, network topology, host OS.
- For each case record pass/fail/not run, measured frame times and memory if available, logs/screenshots, reproduction steps and test date. Use stock 64 MiB / 733 MHz as the required baseline; upgrades do not substitute for baseline.
- Keep emulator results labeled separately. Do not infer physical RAM headroom from a PC run.

| Case | Acceptance |
|---|---|
| Cold launch | Export and launch the blank and first-person projects from the XBE folder; verify repeated launch and return to dashboard. |
| Scene and collision | Run first-/third-person and Bouncing Sphere; verify camera, movement, collision and sustained rebound. |
| UMG | Confirm 640x480, 720x480 anamorphic and 1280x720 if supported; verify anchors, centering, text, safe areas and controller focus. Test 1080i separately only on supported hardware. |
| Cinematic | Trigger camera sequence, check events and cuts, play/rewind behavior, return to player control. |
| Asset loading | Verify shared media, native scene files, sounds and packaged dependencies load on the exported game. |
| Debugger LAN | Connect via explicit IP and auto-scan on local subnet; check source identity, breakpoint, step in/over/out, watches, trace, resume and disconnect. |
| Direct/ICS network | Connect through a direct Ethernet or Internet Connection Sharing interface; verify correct adapter selection, scan cancellation and manual fallback. |
| Budget | Record cold/steady memory and frame times at target modes, watch for spikes and out-of-memory; run a representative scene for at least 30 minutes. |
| Stability | Repeatedly transition scenes, pause/resume, load and save, disconnect debugger, then verify no corrupted save or lingering connection. |

## Report

| Console | Commit | Case | Result | Metrics and evidence |
|---|---|---|---|---|
| Stock 64 MiB | Pending | All | NOT RUN | Physical hardware unavailable in development environment |

Do not mark hardware acceptance complete until results from the exact candidate are recorded.

Beta 8.2.1 additional cases (NOT RUN): Browse Python/helper/cooker files and extracted runtime folder on Windows with audio active; cancel picker; verify Python registry/PATH discovery and missing-only download link; scan a dashboard FTP server via router LAN and direct/ICS; confirm no credentials sent by scan; retry failed build with unchanged password; install a fresh game.json export using bundled helper. Manually enter IP for unrecognised greetings.
