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

## Beta 8.9 lighting and reflection acceptance (NOT RUN)

| Case | Acceptance on stock 64 MiB original Xbox |
|---|---|
| Static planar bake | Export the same constant scene with bake off, 16 and 32. Compare a plane with an opaque box casting a shadow and point light; check visible baked variation and orientation, not just successful loading. |
| Dynamic fallback | Move or rotate a baked receiver at runtime; confirm it returns to ordinary dynamic lighting. Verify unsupported mesh receivers retain their original appearance. |
| Probe and ray fallback | Place a Reflection Probe and select enhanced/automatic lighting. Confirm no probe capture, SSR or ray allocation on the console; normal raster rendering remains usable. |
| Resource budget | Record free/peak memory if available, load and frame times at 480p and supported 720p for each bake size; repeat scene transitions and compare against bake-off baseline. Check no texture leak, black screen or crash. |

Record exact commit, export checksum, resolution, console details, baseline/baked measurements and images. Desktop or emulator results cannot close these hardware cases.
- Textured planar bake (NOT RUN): compare the same patterned skin with bake off/16/32. Confirm texture detail and UV orientation are retained, lighting varies across it, and moving the plane restores dynamic lighting. Record the memory and frame-time delta for multiple textured planes on stock hardware.
- Oriented plane and box bake (NOT RUN): compare rotated receivers, rotated blockers, textured six-face UVs and runtime movement fallback; measure 16/32 box grid memory and load time against bake-off, including multiple boxes.
- Timed reflection probe fallback (NOT RUN): author a 2-second refresh and confirm stock Xbox remains on normal raster rendering with no repeated capture allocation; compare memory/frame time with static probe and no probe.
- Box-projected probe (NOT RUN): enable authored XYZ half extents and confirm original Xbox still uses ordinary raster rendering without capture or shader allocation. Desktop acceptance separately compare a reflective object moving inside/outside a room-sized probe on D3D11, D3D12 raster, OpenGL, Vulkan and Metal; verify static/refresh and unsupported fallback.
- Static imported model vertex bake (NOT RUN): use a small diffuse textured static model and rotated box occluder, compare bake off/on, texture/LOD/normal orientation, movement and replacement fallback, and measure load hitch and GPU memory for up to four models. Oversized/skinned/physical-material models must keep ordinary shading. No physical hardware result inferred from CI.
- Baked bounce (NOT RUN): compare off/on for a low-sun scene with a red box next to a neutral plane and diffuse model. Confirm local colour bleed, occlusion and original runtime memory/frame-time footprint; record model load time and repeat scene transitions.
- Two-probe overlap (NOT RUN): place two differently lit probes with overlapping radii; move camera across overlap, verify weighted transitions and refresh, then delete one probe and switch scenes. Confirm original Xbox does not allocate either cache or blend texture. Desktop record capture/upload hitch, peak memory and behaviour near projection-volume boundaries.

- HDR capture and untextured model atlas (NOT RUN): desktop D3D11 check intensity above white on floating-point targets, two-probe overlap, mip levels and fallback on unsupported devices; verify atlas seams, model movement/skin and LOD transitions. Original Xbox must retain RGBA8-free probe fallback and existing vertex bake without atlas allocation; record peak memory and frame timing.

- UV2 atlas (NOT RUN): D3D11 static textured GLB with repeating UVs, adjacent differently lit charts and multiple material parts/LODs. Compare source albedo, fog, lightmap seams, skin override, move/revert, asset release, and ordinary draws before/after. Force unavailable shader path and verify vertex fallback. Xbox unchanged vertex ABI; measure hardware memory before/after.

- Geometry-aware atlas (NOT RUN): static model with an overhang and uneven triangle areas, compare same-mesh shadow, point-light range, indirect bounce visibility and chart density; check simplified LODs do not cast overlapping duplicate geometry. Measure maximum bake time and scratch memory, especially for a 1024-triangle model. Original Xbox continues vertex fallback.

- Inter-mesh export (NOT RUN): export scene with local opaque GLB overhang above plane/box and second model; compare direct and indirect shadowing, shadow-disabled flag, moving light/caster then re-export, missing/animated/translucent model fallback. Verify Xbox uses precomputed vertex colours and primitive lighting without any neighbouring mesh BVH allocation.

- Connected planar pairs (NOT RUN): export a quad and tiled wall/floor meshes; compare shared-edge UV and lighting seam, folds and material boundaries, atlas size, and precomputed vertex fallback on Xbox.

- Offline formats (NOT RUN): compare local/shared GLB, embedded and external-buffer glTF, OBJ+MTL+texture, STL, PLY and desktop FBX export; verify missing dependencies and invalid references fall back. Check cooked geometry fingerprint and precomputed vertex fallback on Xbox; FBX requires cooking or conversion.

- PBR UV2 (NOT RUN): D3D11 GLB with roughness/metallic and normal/AO/emissive maps, point highlights and raster probe reflections; compare normal-map response, diffuse shadow and indirect bounce, metallic reflection, independent emissive and no double diffuse. Verify fallback on Xbox or unavailable UV2 is dynamically lit rather than flattened. Non-directional diffuse bake limitation intentional.

- Reflection mips (NOT RUN): inspect captured LDR/HDR and blended probes at low/high roughness, near longitude seam and poles, bright source energy, refresh/blend CPU cost and D3D11 texture accounting. Xbox still skips raster capture.

- D3D12 HDR probe (NOT RUN): force D3D12 without DXR, capture bright emissive source, compare float radiance above one, mip roughness and blend, readback orientation and standard LDR targets, check resource barriers/descriptor lifecycle with debug layer. Original Xbox remains unchanged.

- OpenGL HDR probes (NOT RUN): verify float FBO completeness, >1 radiance readback, vertical orientation, spherical mip seams/poles, LDR fallback and target lifecycle on Linux/macOS GL 3.3. No Xbox change.

- Vulkan HDR (NOT RUN): verify RGBA16F capture with ray queries disabled, half-float radiance and orientation, all mip levels and barriers with validation layers, LDR fallback and ordinary target lifecycle.

- Metal HDR (NOT RUN): native macOS build, RGBA16F capture with ray tracing disabled, compare above-white values, mip filtering, aligned row readback and upload, target lifecycle and command buffer validation. Xbox unchanged.

- D3D12 UV2 (NOT RUN): compare textured/PBR static models with D3D11, atlas edges, normal maps, roughness, emissive, live raster specular; toggle DXR and inspect unrelated meshes, custom effects, shadow draws and descriptor lifetime. Check fallback on unavailable shader/PSO; Xbox remains vertex/dynamic.
