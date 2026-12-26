# Upstream 1.0.4 integration staging — NOT BUILD READY

Beta 9 base: 120fb6e661a5c28ed4664d88312a4055eb87147a
Upstream: e583a07b224f39614eaee3b00f72cbf9ae4b5ca3
Common ancestor: 672542dd1e16eba6698584a61fd732fa4d0d95a0

Stage 1: 102 paths changed solely upstream copied verbatim by Git object ID, including removals. This staging branch deliberately has no upstream merge parent until every overlapping change is reconciled. Engine headers, build system and dependencies are temporarily inconsistent; do not promote or publish.

## Remaining overlapping paths (105)

- [x] `.github/workflows/engine.yml` — retained established Studio workflow, upstream web/Android packaging not yet promoted; compile pending
- [x] `NexgenRedux-Media` — all 100 demo IDs and 243 asset paths verified identical; pin advanced, native audit pending
- [x] `README.md` — retained canonical Studio README; updated exact upstream archive
- [x] `docs/Guide.md` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `docs/ScriptReference.md` — baseline-aware native three-way text merge succeeded; semantic review and compile pending
- [x] `engine/CMakeLists.txt` — manually reconciled conflict hunks against bbe4102; compile pending
- [x] `engine/README.md` — baseline-aware native three-way text merge succeeded; semantic review and compile pending
- [x] `engine/app/main.cpp` — manually reconciled conflict hunks against bbe4102; compile pending
- [x] `engine/assets/assets.cpp` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/assets/assets.h` — non-overlapping line changes combined; compile pending
- [x] `engine/audio/audio.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/audio/audio.h` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/audio/decoder.cpp` — upstream frame cap and explicit existing byte cap; compile pending
- [x] `engine/audio/decoder.h` — reviewed conflict hunks; compile pending
- [x] `engine/audio/output_desktop.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/audio/output_miniaudio.c` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/audio/output_xbox360.cpp` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/bindings/bind_data.cpp` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/bindings/bind_machines.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/bindings/bind_space.cpp` — baseline-aware native three-way text merge succeeded; semantic review and compile pending
- [x] `engine/bindings/bind_ui.cpp` — reviewed conflict hunks; compile pending
- [x] `engine/bindings/bind_xbox.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/bindings/bindings.cpp` — reviewed conflict hunks; compile pending
- [x] `engine/bindings/bindings.h` — reviewed conflict hunks; compile pending
- [x] `engine/canvas/canvas.cpp` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/canvas/canvas.h` — non-overlapping line changes combined; compile pending
- [x] `engine/cmake/CheckSelfContained.cmake` — manually reconciled conflict hunks against bbe4102; compile pending
- [x] `engine/cmake/Xbox360.cmake` — upstream xcam library added to existing link list; compile pending
- [x] `engine/gpu/d3d11/d3d11_device.cpp` — baseline-aware native three-way text merge succeeded; semantic review and compile pending
- [x] `engine/gpu/d3d11/shaders/mesh.hlsl` — upstream unchanged since bbe4102; retain Studio blob
- [x] `engine/gpu/d3d11/shaders/mesh_source.h` — upstream unchanged since bbe4102; retain Studio blob
- [x] `engine/gpu/d3d8/d3d8_device.cpp` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/gpu/d3d9/d3d9_device.cpp` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/gpu/effect_source.h` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/gpu/gl/gl_device.cpp` — baseline-aware native three-way text merge succeeded; semantic review and compile pending
- [x] `engine/gpu/gl/gl_window.h` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/gpu/gl/mesh_shaders.h` — upstream unchanged since bbe4102; retain Studio blob
- [x] `engine/gpu/gpu.h` — manually reconciled conflict hunks against bbe4102; compile pending
- [x] `engine/gpu/mesh_uniforms.h` — baseline-aware native three-way text merge succeeded; semantic review and compile pending
- [x] `engine/gpu/null/null_device.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/input/input.cpp` — baseline-aware native three-way text merge succeeded; semantic review and compile pending
- [x] `engine/input/input.h` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/net/socket.cpp` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/net/socket.h` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/platform/console.h` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/platform/console_none.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/platform/linux/platform_linux.cpp` — baseline-aware native three-way text merge succeeded; semantic review and compile pending
- [x] `engine/platform/machines.h` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/platform/macos/platform_macos.mm` — manually reconciled conflict hunks against bbe4102; compile pending
- [x] `engine/platform/platform.h` — baseline-aware native three-way text merge succeeded; semantic review and compile pending
- [x] `engine/platform/posix/platform_posix.cpp` — baseline-aware native three-way text merge succeeded; semantic review and compile pending
- [x] `engine/platform/posix/platform_posix.h` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/platform/stubs/xbox360.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/platform/uwp/platform_uwp.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/platform/win32/platform_win32.cpp` — manually reconciled conflict hunks against bbe4102; compile pending
- [x] `engine/platform/windows/platform_windows.cpp` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/platform/windows/platform_windows.h` — non-overlapping line changes combined; compile pending
- [x] `engine/platform/xbox360/machine_xbox360.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/platform/xbox360/platform_xbox360.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/platform/xboxog/console_xboxog.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/platform/xboxog/platform_xboxog.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/scene/land.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/scene/nav.cpp` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/scene/physics3.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/scene/prefab.cpp` — reviewed conflict hunks; compile pending
- [x] `engine/scene/space.cpp` — retain Studio probes/grid with upstream owned fields/water/particles; compile pending
- [x] `engine/scene/space.h` — reviewed conflict hunks; compile pending
- [x] `engine/scene/space_load.cpp` — baseline-aware native three-way text merge succeeded; semantic review and compile pending
- [x] `engine/scene/voxels.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/scene/world.h` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/screens/screens.cpp` — manually reconciled conflict hunks against bbe4102; compile pending
- [x] `engine/screens/screens.h` — baseline-aware native three-way text merge succeeded; semantic review and compile pending
- [x] `engine/script/script_host.cpp` — manually reconciled conflict hunks against bbe4102; compile pending
- [x] `engine/script/script_host.h` — manually reconciled conflict hunks against bbe4102; compile pending
- [x] `engine/tests/rig.h` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/tests/test_audio.cpp` — reviewed conflict hunks; compile pending
- [x] `engine/tests/test_engine.cpp` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/tests/test_json.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/tests/test_net.cpp` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/tests/test_services.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/tests/test_space.cpp` — baseline-aware native three-way text merge succeeded; semantic review and compile pending
- [x] `engine/tools/cook-ui/MainWindow.axaml` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/tools/cook-ui/MusicWindow.axaml.cs` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/tools/cook-ui/README.md` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/tools/cook/cook.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/tools/cook/midi.cpp` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/tools/cook/music.cpp` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/ui/draw.cpp` — native Git merge did not report a textual conflict; semantic review and compile pending
- [x] `engine/ui/theme.cpp` — reviewed conflict hunks; compile pending
- [x] `engine/ui/ui.cpp` — manually reconciled conflict hunks against bbe4102; compile pending
- [x] `engine/ui/ui.h` — manually reconciled conflict hunks against bbe4102; compile pending
- [x] `engine/video/video.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/video/video.h` — non-overlapping line changes combined; compile pending
- [x] `engine/gpu/d3d12/d3d12_device.cpp` — manually reconciled conflict hunks against bbe4102; compile pending
- [x] `engine/gpu/metal/metal_device.mm` — baseline-aware native three-way text merge succeeded; semantic review and compile pending
- [x] `engine/gpu/spirv/shader_compiler.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/gpu/spirv/shader_compiler.h` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/gpu/vulkan/vulkan_device.cpp` — baseline-aware native three-way text merge succeeded; semantic review and compile pending
- [x] `engine/platform/console_none_files.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/platform/xbox360/console_xbox360.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/platform/xbox360/natives.h` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/scene/convex.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/third_party` — verified fast-forward from c6b1c377 to 440a46f2; compile pending
- [x] `engine/tools/cook-ui/Remaker.cs` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob
- [x] `engine/tools/cook/remake.cpp` — Beta 9 blob matches previously integrated upstream bbe4102 exactly; advance to latest upstream blob

## Acceptance before promotion

Reconcile submodule ancestry and CMake; retain Studio renderer/lighting, native editor, branding, beta CI and all template behavior. Update the generated native API catalogue and reference media inventory, preserving permanent educational originals and private Save As copies. Run Quick and Windows development verification on exact integrated candidate, including native reference audit and template regressions. No numbered release. Compare upstream ancestry after a genuine two-parent merge.

Decoder conflict: Studio `decodeAll` caps bytes (`size_t maxBytes`); upstream 1.0.4 caps frames (`u32 most`). Reconcile implementation and all call sites before selecting an API; do not silently reinterpret byte caps as frame counts.

Known clean baseline: Beta 9 120fb6e6 Quick 47259067035 and Windows Development 47259067063 both passed. This is not verification of the integration branch.

Media: documented prior pin 6f4235ee and upstream bd51a2a4 diverge (42 incoming / 28 prior commits). Do not advance blindly; inspect actual pinned media and preserve all historical educational fixtures. Upstream includes web showcase changes.

## Native Git merge conflict inventory

Remaining conflicted paths or held media pin:

- `.github/workflows/engine.yml`
- `NexgenRedux-Media`
- `README.md`
- `docs/Guide.md`
- `docs/ScriptReference.md`
- `engine/CMakeLists.txt`
- `engine/README.md`
- `engine/app/main.cpp`
- `engine/audio/audio.cpp`
- `engine/audio/audio.h`
- `engine/audio/decoder.cpp`
- `engine/audio/decoder.h`
- `engine/audio/output_desktop.cpp`
- `engine/audio/output_miniaudio.c`
- `engine/bindings/bind_machines.cpp`
- `engine/bindings/bind_space.cpp`
- `engine/bindings/bind_ui.cpp`
- `engine/bindings/bind_xbox.cpp`
- `engine/bindings/bindings.cpp`
- `engine/bindings/bindings.h`
- `engine/cmake/CheckSelfContained.cmake`
- `engine/gpu/d3d11/d3d11_device.cpp`
- `engine/gpu/d3d11/shaders/mesh.hlsl`
- `engine/gpu/d3d11/shaders/mesh_source.h`
- `engine/gpu/d3d12/d3d12_device.cpp`
- `engine/gpu/gl/gl_device.cpp`
- `engine/gpu/gl/gl_window.h`
- `engine/gpu/gl/mesh_shaders.h`
- `engine/gpu/gpu.h`
- `engine/gpu/mesh_uniforms.h`
- `engine/gpu/metal/metal_device.mm`
- `engine/gpu/null/null_device.cpp`
- `engine/gpu/spirv/shader_compiler.cpp`
- `engine/gpu/spirv/shader_compiler.h`
- `engine/gpu/vulkan/vulkan_device.cpp`
- `engine/input/input.cpp`
- `engine/input/input.h`
- `engine/platform/console.h`
- `engine/platform/console_none.cpp`
- `engine/platform/console_none_files.cpp`
- `engine/platform/linux/platform_linux.cpp`
- `engine/platform/machines.h`
- `engine/platform/macos/platform_macos.mm`
- `engine/platform/platform.h`
- `engine/platform/posix/platform_posix.cpp`
- `engine/platform/stubs/xbox360.cpp`
- `engine/platform/uwp/platform_uwp.cpp`
- `engine/platform/win32/platform_win32.cpp`
- `engine/platform/xbox360/console_xbox360.cpp`
- `engine/platform/xbox360/machine_xbox360.cpp`
- `engine/platform/xbox360/natives.h`
- `engine/platform/xbox360/platform_xbox360.cpp`
- `engine/platform/xboxog/console_xboxog.cpp`
- `engine/platform/xboxog/platform_xboxog.cpp`
- `engine/scene/convex.cpp`
- `engine/scene/land.cpp`
- `engine/scene/physics3.cpp`
- `engine/scene/prefab.cpp`
- `engine/scene/space.cpp`
- `engine/scene/space.h`
- `engine/scene/space_load.cpp`
- `engine/scene/voxels.cpp`
- `engine/screens/screens.cpp`
- `engine/screens/screens.h`
- `engine/script/script_host.cpp`
- `engine/script/script_host.h`
- `engine/tests/test_audio.cpp`
- `engine/tests/test_json.cpp`
- `engine/tests/test_services.cpp`
- `engine/tests/test_space.cpp`
- `engine/tools/cook-ui/Remaker.cs`
- `engine/tools/cook/cook.cpp`
- `engine/tools/cook/remake.cpp`
- `engine/ui/theme.cpp`
- `engine/ui/ui.cpp`
- `engine/ui/ui.h`
- `engine/video/video.cpp`

Unmerged paths retained from the staging branch. This is not an upstream merge commit and is not build-ready. Review any automatically combined files, including renames and build interfaces, before a true two-parent merge.

## Previously integrated upstream baseline

Compare exact blob IDs against documented bbe4102. 34 pending paths match the old upstream baseline with no Studio delta, and 3 upstream paths are unchanged since that baseline. Staged those exact updates/retentions; no claim of build or semantic verification. Actual unresolved checklist above takes precedence over historical native Git conflict inventory.

## Baseline-aware native text merge

Previously integrated upstream baseline bbe4102 is an ancestor of e583a07b. Nonconflicting text merges against this baseline applied to pending paths; manual conflicts retained unchanged.

- `docs/ScriptReference.md`
- `engine/README.md`
- `engine/bindings/bind_space.cpp`
- `engine/gpu/d3d11/d3d11_device.cpp`
- `engine/gpu/gl/gl_device.cpp`
- `engine/gpu/mesh_uniforms.h`
- `engine/input/input.cpp`
- `engine/platform/linux/platform_linux.cpp`
- `engine/platform/platform.h`
- `engine/platform/posix/platform_posix.cpp`
- `engine/scene/space_load.cpp`
- `engine/screens/screens.h`
- `engine/tests/test_space.cpp`
- `engine/gpu/metal/metal_device.mm`
- `engine/gpu/vulkan/vulkan_device.cpp`

Media reconciliation: the prior pin is historical and remains recoverable at 6f4235eec315a32f4bb4f7eee2f7a6805360a819. All 100 permanent IDs and all 243 catalogued assets exist at bd51a2a45aa57558f651600d5bf2297c1567ba4b; 14 demo scripts differ, so behavioral/import certification requires the new native audit. Original upstream demos stay read-only; private editable templates and Save As policy unchanged.

Reviewed interfaces: preserve Windows discovery, native Studio launch and preview overlays, screen fingerprinting, lightmap meshes and descriptor capacity; integrate web fetch flags, quick input press semantics, touch overlay, native cleanup, UI keyboard lift, and shared GPU helpers. Exact build and interactive verification still pending.

Remaining engine overlaps have explicit reviewed resolutions. Review generated graph compatibility and compile/runtime results before recording upstream ancestry or promoting this branch.

## Saved graph compatibility

Preserved original convex ID with native follow=false default, legacy global Tray/XboxText types and read-only Xbox360 information properties. Legacy tray nodes call explicitly named compatibility accessors instead of the new scoped enum APIs. Native audio preview keeps the byte budget through decodeAllBytes. Scoped console enum authoring remains a future capability; regenerate catalogue and run native checks before claiming compatibility.

## Merge candidate

All tracked source conflict resolutions are staged. Record the real upstream parent in the isolated integration branch, then regenerate catalogues and run verification. Neither production branch is to be promoted before verification; the historical native conflict inventory is not an outstanding checklist.

## Native verification follow-up

Catalogue regeneration at 37513318 passed 53 compiler tests, 1448 API nodes and 2025 total native catalogue entries. First native run 47262915280 exposed relocated formats/formats.h (fixed bcc08625) and MSVC C2360/C2361: scoped WM_SYSKEYDOWN/UP handler now prevents jumps across altKey initialization. Reverification required; no release or production promotion.

The original sanitizer run also failed on the relocated formats header, already corrected. Integration verification was queued behind the obsolete run; enable same-branch supersession for upstream integration pushes only, retaining all jobs and release gates.

## Verification corrections

Run 47264247856: eight of ten jobs passed. The engine unit suite reported 221 tests and 29075 checks with zero assertion failures, then LeakSanitizer found a 237-byte allocation from addPadMappings. Fix registry ownership without invalidating live pad pointers or bypassing tagged allocation accounting; regression covers replacement and addition. The first-person GUI shard created the expanded starter successfully but stopped on stale Beta 8-era graph and actor counts. Update its checks to 15 graphs, 26 placed actors, weapon functions and named expanded arena actors; preserve interaction and export checks. All release gates remain enabled. Reverification required before promotion.

Run 47267248009 passed the corrected sanitizer and nine of ten jobs. Interaction reached the exit-four-viewports menu but repeated stream exhaustion prevented it from being painted. Desktop-only stream capacity is expanded, with a multi-pane draw regression and preserved overflow guard. Console/mobile/web limits unchanged; GUI revalidation outstanding.

Run 47268712377: 9/10 passed, no frame stream overflow in interaction. The scene drag was previewed and the scene rebuilt, but the short save pulse was not observed on disk. Add explicit commit acknowledgement and hold save until the persisted transform changes. No relaxed assertions or disabled jobs.

### December 4 upstream follow-up (0ff0fec)
- Previous integration f22f198 passed all ten verification jobs in run 47270419699 and was promoted to Beta 9 development and main. Reconcile six subsequent upstream commits: 32 effect values and typed setters, corrected exposure/bloom array sizes, script-sourced endless terrain with per-element Color reads, spatial copy culling/optional per-copy LOD, UWP taskbar icons. Retain Studio's verified equivalent pad registry owner and pointer-stability tests; preserve desktop stream budget, lightmap/probe rendering, editor orthographic projection and Studio script reference extensions. Native callback authoring and real hardware performance are not certified; regenerate catalogue and run exact-revision integration verification before promotion. No numbered release.

Follow-up 17898c4 passed all ten verification jobs in run 47275893382; main and Beta 9 development were fast-forwarded and both compared zero behind upstream. Native catalogue 1452 API / 2029 total before subsequent Studio-specific nodes.
