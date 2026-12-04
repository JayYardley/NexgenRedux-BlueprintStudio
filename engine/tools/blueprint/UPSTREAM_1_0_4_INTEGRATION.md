# Upstream 1.0.4 integration staging — NOT BUILD READY

Beta 9 base: 120fb6e661a5c28ed4664d88312a4055eb87147a
Upstream: e583a07b224f39614eaee3b00f72cbf9ae4b5ca3
Common ancestor: 672542dd1e16eba6698584a61fd732fa4d0d95a0

Stage 1: 102 paths changed solely upstream copied verbatim by Git object ID, including removals. This staging branch deliberately has no upstream merge parent until every overlapping change is reconciled. Engine headers, build system and dependencies are temporarily inconsistent; do not promote or publish.

## Remaining overlapping paths (105)

- [ ] `.github/workflows/engine.yml`
- [ ] `NexgenRedux-Media`
- [ ] `README.md`
- [ ] `docs/Guide.md`
- [ ] `docs/ScriptReference.md`
- [ ] `engine/CMakeLists.txt`
- [ ] `engine/README.md`
- [ ] `engine/app/main.cpp`
- [ ] `engine/assets/assets.cpp`
- [x] `engine/assets/assets.h` — non-overlapping line changes combined; compile pending
- [ ] `engine/audio/audio.cpp`
- [ ] `engine/audio/audio.h`
- [ ] `engine/audio/decoder.cpp`
- [ ] `engine/audio/decoder.h`
- [ ] `engine/audio/output_desktop.cpp`
- [ ] `engine/audio/output_miniaudio.c`
- [ ] `engine/audio/output_xbox360.cpp`
- [ ] `engine/bindings/bind_data.cpp`
- [ ] `engine/bindings/bind_machines.cpp`
- [ ] `engine/bindings/bind_space.cpp`
- [ ] `engine/bindings/bind_ui.cpp`
- [ ] `engine/bindings/bind_xbox.cpp`
- [ ] `engine/bindings/bindings.cpp`
- [ ] `engine/bindings/bindings.h`
- [ ] `engine/canvas/canvas.cpp`
- [x] `engine/canvas/canvas.h` — non-overlapping line changes combined; compile pending
- [ ] `engine/cmake/CheckSelfContained.cmake`
- [x] `engine/cmake/Xbox360.cmake` — upstream xcam library added to existing link list; compile pending
- [ ] `engine/gpu/d3d11/d3d11_device.cpp`
- [ ] `engine/gpu/d3d11/shaders/mesh.hlsl`
- [ ] `engine/gpu/d3d11/shaders/mesh_source.h`
- [ ] `engine/gpu/d3d8/d3d8_device.cpp`
- [ ] `engine/gpu/d3d9/d3d9_device.cpp`
- [ ] `engine/gpu/effect_source.h`
- [ ] `engine/gpu/gl/gl_device.cpp`
- [ ] `engine/gpu/gl/gl_window.h`
- [ ] `engine/gpu/gl/mesh_shaders.h`
- [ ] `engine/gpu/gpu.h`
- [ ] `engine/gpu/mesh_uniforms.h`
- [ ] `engine/gpu/null/null_device.cpp`
- [ ] `engine/input/input.cpp`
- [ ] `engine/input/input.h`
- [ ] `engine/net/socket.cpp`
- [ ] `engine/net/socket.h`
- [ ] `engine/platform/console.h`
- [ ] `engine/platform/console_none.cpp`
- [ ] `engine/platform/linux/platform_linux.cpp`
- [ ] `engine/platform/machines.h`
- [ ] `engine/platform/macos/platform_macos.mm`
- [ ] `engine/platform/platform.h`
- [ ] `engine/platform/posix/platform_posix.cpp`
- [ ] `engine/platform/posix/platform_posix.h`
- [ ] `engine/platform/stubs/xbox360.cpp`
- [ ] `engine/platform/uwp/platform_uwp.cpp`
- [ ] `engine/platform/win32/platform_win32.cpp`
- [ ] `engine/platform/windows/platform_windows.cpp`
- [x] `engine/platform/windows/platform_windows.h` — non-overlapping line changes combined; compile pending
- [ ] `engine/platform/xbox360/machine_xbox360.cpp`
- [ ] `engine/platform/xbox360/platform_xbox360.cpp`
- [ ] `engine/platform/xboxog/console_xboxog.cpp`
- [ ] `engine/platform/xboxog/platform_xboxog.cpp`
- [ ] `engine/scene/land.cpp`
- [ ] `engine/scene/nav.cpp`
- [ ] `engine/scene/physics3.cpp`
- [ ] `engine/scene/prefab.cpp`
- [ ] `engine/scene/space.cpp`
- [ ] `engine/scene/space.h`
- [ ] `engine/scene/space_load.cpp`
- [ ] `engine/scene/voxels.cpp`
- [ ] `engine/scene/world.h`
- [ ] `engine/screens/screens.cpp`
- [ ] `engine/screens/screens.h`
- [ ] `engine/script/script_host.cpp`
- [ ] `engine/script/script_host.h`
- [ ] `engine/tests/rig.h`
- [ ] `engine/tests/test_audio.cpp`
- [ ] `engine/tests/test_engine.cpp`
- [ ] `engine/tests/test_json.cpp`
- [ ] `engine/tests/test_net.cpp`
- [ ] `engine/tests/test_services.cpp`
- [ ] `engine/tests/test_space.cpp`
- [ ] `engine/tools/cook-ui/MainWindow.axaml`
- [ ] `engine/tools/cook-ui/MusicWindow.axaml.cs`
- [ ] `engine/tools/cook-ui/README.md`
- [ ] `engine/tools/cook/cook.cpp`
- [ ] `engine/tools/cook/midi.cpp`
- [ ] `engine/tools/cook/music.cpp`
- [ ] `engine/ui/draw.cpp`
- [ ] `engine/ui/theme.cpp`
- [ ] `engine/ui/ui.cpp`
- [ ] `engine/ui/ui.h`
- [ ] `engine/video/video.cpp`
- [x] `engine/video/video.h` — non-overlapping line changes combined; compile pending
- [ ] `engine/gpu/d3d12/d3d12_device.cpp`
- [ ] `engine/gpu/metal/metal_device.mm`
- [ ] `engine/gpu/spirv/shader_compiler.cpp`
- [ ] `engine/gpu/spirv/shader_compiler.h`
- [ ] `engine/gpu/vulkan/vulkan_device.cpp`
- [ ] `engine/platform/console_none_files.cpp`
- [ ] `engine/platform/xbox360/console_xbox360.cpp`
- [ ] `engine/platform/xbox360/natives.h`
- [ ] `engine/scene/convex.cpp`
- [x] `engine/third_party` — verified fast-forward from c6b1c377 to 440a46f2; compile pending
- [ ] `engine/tools/cook-ui/Remaker.cs`
- [ ] `engine/tools/cook/remake.cpp`

## Acceptance before promotion

Reconcile submodule ancestry and CMake; retain Studio renderer/lighting, native editor, branding, beta CI and all template behavior. Update the generated native API catalogue and reference media inventory, preserving permanent educational originals and private Save As copies. Run Quick and Windows development verification on exact integrated candidate, including native reference audit and template regressions. No numbered release. Compare upstream ancestry after a genuine two-parent merge.

Decoder conflict: Studio `decodeAll` caps bytes (`size_t maxBytes`); upstream 1.0.4 caps frames (`u32 most`). Reconcile implementation and all call sites before selecting an API; do not silently reinterpret byte caps as frame counts.

Known clean baseline: Beta 9 120fb6e6 Quick 47259067035 and Windows Development 47259067063 both passed. This is not verification of the integration branch.

Media: documented prior pin 6f4235ee and upstream bd51a2a4 diverge (42 incoming / 28 prior commits). Do not advance blindly; inspect actual pinned media and preserve all historical educational fixtures. Upstream includes web showcase changes.
