# Blueprint Studio Beta 8.9 — interactive acceptance checklist

**Status: NOT RUN.** Use a backup or disposable copy of your projects. This checklist supplements the native automated tests; a successful build is not proof of correct rendering or physical hardware compatibility.

Record the package commit, operating system, GPU/driver, active graphics backend, display resolution, ray tracing on/off, project, and Pass/Fail/Not available for each ID. Capture screenshots or short videos, exact steps, crash logs, generated scripts and before/after FPS/memory when relevant. Do not share credentials or private project content.

## P0 — first launch and project safety (release blockers)

- [ ] P0-01: Extract a clean package. Launch Studio directly and from Nexgen Redux. Expect a single native editor and the project browser, no stray console window (unless --cmd), and working New/Open/Import.
- [ ] P0-02: Open a backed-up Beta 8.8 project. Verify its graph, scenes, widgets, assets and settings. Save as a new project, close/reopen; changes survive and original remains intact.
- [ ] P0-03: Open a stock Redux educational reference (Tiles/Forest/Melt where available). Confirm read-only original, no deletion, Save As produces an independent editable copy. Unsupported script import reports limitations instead of losing code or pretending conversion succeeded.
- [ ] P0-04: Play a first-person and third-person sample. Exit preview back to originating tab; compile and export a disposable game, then open exported game in Redux. Verify no startup/crash/data loss regressions.
- [ ] P0-05: Repeat launch, preview, project switch, save/reopen and export several times. Watch for crashes, resource leaks, missing assets, stale project references and blocked input. Any reproducible crash or destructive save is a release blocker.

## P1 — editor appearance and interaction

- [ ] UI-01: In editor settings, cycle Dark, Light, Neutral grey, Xbox green and High contrast. Inspect text, selection, popup menus, entry fields, tabs, graph background, Details, Outliner and UMG. Note panels that do not honour the palette or unreadable labels.
- [ ] UI-02: Try Standard, Protanopia-friendly, Deuteranopia-friendly, Tritanopia-friendly graph palettes, optional shape cues and wire weights 1–3. Verify connection types distinguishable, graph stays legible when zoomed, and exported game appearance does not change.
- [ ] UI-03: Set a custom accent, export appearance profile, change settings, import the profile, restart Studio. Verify appearance persisted; malformed profile rejects without changing settings.
- [ ] UI-04: Inspect compact dropdowns in collision, graph enum and UMG property controls. Open, select, dismiss, scroll, use keyboard, and test near screen edges. No button-like segmented replacement, overlap, or first-click loss.
- [ ] UI-05: Regression smoke: select/drag wires, edit text mid-string with caret, undo/redo, graph zoom, pin compatibility and collapsed graphs. In UMG move widgets between hierarchy items, use alignment, resize panels/selection, Float/Dock Palette and Hierarchy; check no stretching or text overlap.

- [ ] UI-06: Open modeless Editor Settings on Windows. Check the new dark property grid, category captions, concise labels, aligned value fields, checkbox toggles and dark choice popups with selected checkmarks. Search for a setting after scrolling; results should begin at the top. Resize and move to a second monitor if available.
- [ ] UI-07: Change theme, sky, FOV, speed, grid, graph accessibility, accent, wire weight/style, UI density, camera options, autosave and deletion confirmation. Use each available individual reset; confirm it restores only that preference, persists after closing/restarting Studio and never modifies the saved project. Action/preset/import/export rows do not need a reset.
- [ ] UI-08: Open the scene viewport dropdown by clicking the label and arrow separately. Confirm the shared Actor Details appearance, all 14 actions, selected state, dismissal and correct Perspective/Top/Front/Right/Four-view transitions. Test other compact property choices and ensure hierarchy expanders still behave normally.
- [ ] UI-09: On Linux, search for theme, sky and FOV in the native settings panel; exercise individual row resets, exact numeric input and live sliders. On macOS, confirm existing settings functionality and compilation; the new Windows property grid is not claimed as macOS visual parity.

## P1 — scenes, collision and lighting

- [ ] SC-01: Place cube, sphere, capsule and a convex model. Select each; expect green wireframe matching actual engine collider, correct scale/rotation/position, disappears when deselected or visibility disabled. Play/export: no permanent debug wireframe in game.
- [ ] SC-02: Test transform gizmos (E cycles), Delete from viewport/Outliner, undo, drag ghost/reorder between actors, folders/layers, four-view RMB/wheel focusing, WASD flight and speed. Dragging ordinary geometry should not move actors accidentally.
- [ ] SC-03: Open Forest reference copy; inspect procedural preview/actor editing, identify procedural/unsupported elements accurately; verify original unchanged.
- [ ] LT-01: Build a small room with a floor, wall, rotated box, opaque model, camera and point/spot lights. Adjust scene lighting/sun/ambient and light colour/range/cone/shadows. Check immediate preview and persistence after reopening.
- [ ] LT-02: Compare perspective and orthographic/multi-view lighting; use available preview lighting controls. Toggle raster reflection independently of ray tracing, including on a non-RT GPU. Unsupported ray controls must be unavailable or degrade safely.
- [ ] LT-03: With a textured plane and box, enable baked lighting at available resolutions. Export/play, inspect all six faces and rotated geometry. Textures must retain original scale and orientation.
- [ ] LT-04: Enable indirect/bounce lighting. Put a coloured wall near a neutral floor. Compare on/off and check plausible colour bleed and occlusion rather than global tint; re-export after moving light/static geometry.

## P1 — raster reflections (all modern desktop backends)

Use the same room with a polished sphere, moderately rough sphere, matte sphere, bright emissive object, and differently coloured walls. Place one reflection probe; then a second with an overlapping influence volume. Compare without ray tracing first.

- [ ] RF-01: Check a probe captures the correct surrounding scene; reflected walls/objects move correctly with camera and roughness. No upside-down panorama, black texture, obvious seams or flicker.
- [ ] RF-02: Compare roughness from smooth to rough. Reflection should progressively blur; high-contrast edges should not show wrap/pole seams. HDR bright source remains bright rather than clipped at the probe texture.
- [ ] RF-03: Change probe radius/box and move camera near room walls. Box projection should appear anchored to room; crossing two probe volumes should blend rather than pop sharply. On the dual raster path, both probes retain their own box projection and weight by shaded surface position; keep the camera still and move a reflective object through the overlap. Compare ordinary and instanced meshes. Ray-traced and unsupported paths retain the old blended panorama.
- [ ] RF-04: Move an emissive object; check static probes retain captured appearance; timed refresh updates after configured interval. Check capture and blend stutter, repeated updates and memory usage. Post-8.9 staged capture: verify the previous complete probe stays visible throughout the six draw/read pairs, assembly and upload; compare assembly-stage CPU time before/after axis reuse, including HDR and LDR, and verify cancelling a capture by moving/deleting its owner or leaving the influence area does not publish stale data.
- [ ] RF-05: Repeat on D3D11, D3D12, OpenGL, Vulkan and Metal where available. Record actual active backend; test with RT disabled and enabled only where supported. Unsupported HDR formats must fall back safely; LDR render targets and ordinary rendering still work. Use graphics debug/validation layers if available.

## P1 — mesh lightmaps and PBR

- [ ] LM-01: Import static diffuse mesh (GLB first), with repeating texture, flat adjacent triangles, a sharp fold and irregular mesh. Bake and export. Compare lightmap seams, UV preservation, LOD transitions and surface appearance against unbaked version. Post-8.9: compare large joined planar islands, gently curved and moderately folded patches (check stretch and overlap), duplicated smooth material-UV seam vertices, sharp creases and disconnected oblique/skinny triangles (verify metric proportions and lighting); verify higher-detail islands, narrow rectangular chart padding, geometric-angle alignment of diagonal islands, quarter-turn packing with asymmetric lighting, antialiased diagonal shadow boundaries, finite angular sun disk and point/spot source radius penumbrae at different caster heights (shadow casting enabled), all four bake quality presets (save/reload, export, cache invalidation, same texture budget), one to four diffuse bounce orders with coloured facing boxes and blocked transfer, imported diffuse mesh emitters, linear-space textured colour bleeding, metallic/roughness mapped diffuse patches (rough dielectric colours only, no glossy/fully metallic bounce), bounded multi-bounce transfer and emissive patches in darkness, and patch-cap fallback, lighting-aware detail on equal-area lit/unlit charts without atlas growth, and graceful resolution reduction at the 256-square atlas cap.
- [ ] LM-02: Put an opaque overhang above a floor and another mesh. Verify baked self-shadow and inter-mesh shadow after export. Disable caster shadow; re-export and compare. Inspect indirect shadowing and moving static geometry/rebake behavior.
- [ ] LM-03: D3D11/D3D12: use a model with metallic/roughness, normal, AO and emissive maps; compare static baked lighting with live raster specular highlights and reflection roughness. Material textures and emission must survive baking; no doubled diffuse lighting. Toggle DXR on D3D12 and confirm other geometry still follows the ordinary ray path; baked receivers use raster specular.
- [ ] LM-04: OpenGL/Vulkan/Metal: verify ordinary textured/complex materials render correctly without UV2 support. Eligible diffuse receivers may use the bounded vertex/ordinary atlas fallback; complex receivers retain dynamic shading.
- [ ] LM-05: Check skinned/animated, translucent, two-sided and oversized models. Unsupported bakes must fail safely, not damage the material or crash. Move a baked actor and verify stale baked appearance is not forced.
- [ ] LM-06: Export local/shared GLB, glTF (with companion buffer), OBJ+MTL+texture, STL, PLY and desktop FBX samples. Check dependencies and texture mapping; a missing dependency should fall back safely. FBX on Xbox requires appropriate conversion/cooking.
- [ ] LM-07: In disposable export verify bp-lightmap-*.bin files appear for eligible static mesh receivers. Relaunch exported game; compare to original. On a copy, remove/corrupt a sidecar or change source geometry/transform and confirm cache rejection/fallback rather than crash. Re-export after lighting changes.
- [ ] LM-09 (post-8.9 development): Test a normal-mapped receiver under differently coloured point/spot lights, sunlight and indirect patches. Compare flat normal maps, rotated normals and shadows; verify legacy and version 3 caches, non-UV2 fallback, and texture budget. Actual directional response is approximate.
- [ ] LM-08: Check repeated export/reload, scene transitions and probe updates for memory growth or severe frame spikes. Record FPS and tracked texture/buffer bytes before/after where available.

## P1 — original Xbox hardware (separate acceptance; not certified by CI)

- [ ] XB-01: Back up saves and existing installs. Use the original Xbox target and deploy to a NEW title folder; verify FTP discovery/manual IP and custom path. Confirm export opens on an actual 64 MB Xbox (report console revision, RAM/CPU mods, video mode).
- [ ] XB-02: Play the same small static lit scene at 480p, then 720p if supported and enabled. Compare baked plane/box and imported diffuse vertex fallback; textures and geometry correct. Complex PBR assets must degrade without corrupting appearance or crashing.
- [ ] XB-03: Confirm no desktop HDR capture, UV2 shader or ray tracing requirement. Compare FPS, load time and tracked memory with lighting off/on; no black screen or out-of-memory failures. Test several reloads.
- [ ] XB-04: Test physical controller, playtest/debug telemetry, install and launch, and existing gameplay/UI at supported resolutions. Compare xemu separately: emulation is not hardware signoff.

## Release gates and disclosed limitations

- Quick, strict MSVC Windows development, full native verification (sanitizers and native GUI), and the existing complete platform package/checksum gate must pass on the release revision; never move an already published tag.
- P0 regressions, repeatable renderer crashes, save/export corruption, and failures of required build/package jobs block publication. Record remaining manual checks as not run, not as passed; retain explicit beta warning and physical console caveat.
- Current implementation scope: HDR raster probes on D3D11/D3D12/OpenGL/Vulkan/Metal; PBR UV2 on D3D11/D3D12 only; bounded static bakes and diffuse vertex fallback on low-memory hardware. Development adds bounded planar islands (up to eight triangles), directional RGB gradient lightmaps on D3D11/D3D12, approximate 24-tap GGX prefiltering and dual-probe independent projection with surface-local weights on all five desktop backends. These post-8.9 changes require separate acceptance and are not claims about the published 8.9 package. Two camera-selected probes only; custom effects and ray-traced views retain their documented limitations. No new game accessibility settings. Unsupported materials/backends retain fallback. Full docking, arbitrary script/scene conversion and complete cross-platform GUI parity remain partial.
- Detailed console checks: [Xbox hardware acceptance register](XBOX_HARDWARE_ACCEPTANCE.md). Implementation history: [feature register](FEATURE_REGISTER.md).
