# Upstream 1.0.5 integration staging — NOT BUILD READY

Beta 9 base: 43019ff91ce4d5c2355316bb06263f6962f05172
Upstream target: d1e0f9b484db317c487d04dd28a02b90108d3267
Actual common ancestor: 0ff0fec888fd0908768f6beccd661d889f1dc782

81 incoming commits, 106 changed paths. Partial staging only; do not promote or publish until all overlaps and media pins are reconciled, actual merge parent recorded and exact verification passes.

## Exact upstream-only blob changes (71)

- VERSION
- docs/Guide.md
- engine/assets/geometry.cpp
- engine/assets/geometry.h
- engine/assets/import.cpp
- engine/assets/import.h
- engine/assets/import_fbx.cpp
- engine/assets/model.cpp
- engine/assets/model.h
- engine/base/curve.cpp
- engine/base/math.cpp
- engine/base/math.h
- engine/base/utf8.h
- engine/canvas/canvas.cpp
- engine/cmake/CheckCookModel.cmake
- engine/cmake/CheckCookSettings.cmake
- engine/gpu/common.h
- engine/gpu/d3d11/shaders/mesh_shaders.h
- engine/gpu/d3d11/shaders/post.hlsl
- engine/gpu/d3d11/shaders/post_shaders.h
- engine/gpu/d3d12/d3d12_shaders.h
- engine/gpu/d3d9/d3d9_device.cpp
- engine/gpu/d3d9/d3d9_shaders.h
- engine/gpu/d3d9/space_shaders360.h
- engine/gpu/gl/space_shaders.h
- engine/gpu/null/null_device.cpp
- engine/gpu/spirv/shader_compiler.cpp
- engine/gpu/spirv/shader_compiler.h
- engine/gpu/windows_display.h
- engine/platform/android/AndroidManifest.xml
- engine/platform/android/platform_android.cpp
- engine/scene/cards.cpp
- engine/scene/cloth.cpp
- engine/scene/convex.cpp
- engine/scene/fields.cpp
- engine/scene/hulls.cpp
- engine/scene/land_shape.cpp
- engine/scene/light_bake.cpp
- engine/scene/light_probes.cpp
- engine/scene/light_probes.h
- engine/scene/mist.cpp
- engine/scene/nav_grid.cpp
- engine/scene/nav_grid.h
- engine/scene/particles3.cpp
- engine/scene/paths2d.cpp
- engine/scene/physics.cpp
- engine/scene/physics3.cpp
- engine/scene/planet.cpp
- engine/scene/planet.h
- engine/scene/sculpt.cpp
- engine/scene/sharing.cpp
- engine/scene/soft.cpp
- engine/scene/touch.h
- engine/scene/voxels.cpp
- engine/scene/water.cpp
- engine/scene/water.h
- engine/tests/test_base.cpp
- engine/tests/test_import.cpp
- engine/tests/test_json.cpp
- engine/tools/build_shaders.py
- engine/tools/cook-ui/Cooker.cs
- engine/tools/cook-ui/MainWindow.axaml
- engine/tools/cook-ui/MainWindow.axaml.cs
- engine/tools/cook-ui/ModelWindow.axaml
- engine/tools/cook-ui/ModelWindow.axaml.cs
- engine/tools/cook-ui/README.md
- engine/tools/cook/cook.cpp
- engine/tools/cook/model.cpp
- engine/tools/make_media.py
- engine/tools/make_models.py
- engine/tools/record/record.py

## Pending overlaps (33)

- [x] .github/workflows/engine.yml — retain Studio workflow unchanged: upstream changes only optional Android APK signing, and Studio has no Android packaging job; revisit if Android packaging is enabled
- [x] README.md — retain canonical Studio README, archive exact upstream source
- [x] docs/ScriptReference.md — complete upstream patch applied with unique exact contexts; compile/semantic review pending
- [x] engine/CMakeLists.txt — complete upstream patch applied with unique exact contexts; compile/semantic review pending
- [x] engine/README.md — complete upstream patch applied with unique exact contexts; compile/semantic review pending
- [x] engine/bindings/bind_json.cpp — reviewed conflict resolution; compile/semantic review pending
- [x] engine/bindings/bind_machines.cpp — complete upstream patch applied with unique exact contexts; compile/semantic review pending
- [x] engine/bindings/bind_space.cpp — 41 upstream and 6 Studio disjoint line edit ranges; native registration/compile pending
- [x] engine/bindings/bind_ui.cpp — complete upstream patch applied with unique exact contexts; compile/semantic review pending
- [x] engine/cmake/CheckSelfContained.cmake — reviewed conflict resolution; compile/semantic review pending
- [x] engine/gpu/d3d11/d3d11_device.cpp — reviewed backend source reconciliation; exact build and GPU tests pending
- [x] engine/gpu/d3d11/shaders/mesh.hlsl — upstream layout and Studio projection source combined; backend binding and GPU verification pending
- [x] engine/gpu/d3d11/shaders/mesh_source.h — upstream layout and Studio projection source combined; backend binding and GPU verification pending
- [x] engine/gpu/d3d12/d3d12_device.cpp — reviewed source reconciliation; exact Windows and GPU validation pending
- [x] engine/gpu/d3d8/d3d8_device.cpp — complete upstream patch applied with unique exact contexts; compile/semantic review pending
- [x] engine/gpu/gl/gl_device.cpp — reviewed backend source reconciliation; exact build and GPU tests pending
- [x] engine/gpu/gl/mesh_shaders.h — upstream layout and Studio projection source combined; backend binding and GPU verification pending
- [x] engine/gpu/gpu.h — combine tessellation fields and Studio lightmap member; semantic/compile review pending
- [x] engine/gpu/mesh_uniforms.h — upstream layout and Studio projection source combined; backend binding and GPU verification pending
- [x] engine/gpu/metal/metal_device.mm — reviewed backend source reconciliation; exact build and GPU tests pending
- [x] engine/gpu/vulkan/vulkan_device.cpp — reviewed backend source reconciliation; exact build and GPU tests pending
- [x] engine/platform/posix/platform_posix.cpp — nonoverlapping three-way line edits; compile/semantic review pending
- [x] engine/platform/windows/platform_windows.cpp — reviewed conflict resolution; compile/semantic review pending
- [x] engine/scene/land.cpp — complete upstream patch applied with unique exact contexts; compile/semantic review pending
- [x] engine/scene/nav.cpp — complete upstream patch applied with unique exact contexts; compile/semantic review pending
- [x] engine/scene/space.cpp — reviewed three-way source reconciliation; native and runtime verification pending
- [x] engine/scene/space.h — combined distinct tessellation/baked-lightmap fields and morph/pose resolver declarations; runtime implementation pending
- [x] engine/scene/world.cpp — complete upstream patch applied with unique exact contexts; compile/semantic review pending
- [x] engine/tests/rig.h — reviewed conflict resolution; compile/semantic review pending
- [x] engine/tests/test_space.cpp — complete upstream patch applied with unique exact contexts; compile/semantic review pending
- [x] engine/tests/test_ui.cpp — complete upstream patch applied with unique exact contexts; compile/semantic review pending
- [x] engine/ui/ui.cpp — nonoverlapping three-way line edits; compile/semantic review pending
- [x] engine/ui/ui.h — nonoverlapping three-way line edits; compile/semantic review pending

## Held submodules (2)

- [x] NexgenRedux-Docs: 0d3bead9710922a429c10c03941f2c0c34e8f1b7 -> 0ac34e8980630fd2664200100b4d7f45acf5d0d8
- [x] NexgenRedux-Media: bd51a2a45aa57558f651600d5bf2297c1567ba4b -> 1a43e5a7b0e9f828ec38c4509c91c5896ab763f1

Verify permanent educational IDs and asset inventory against new media; regenerate reference catalogue, API catalogues and fixtures. Preserve read-only originals, Studio README policy, release workflows, native pose graph/controller, Studio editor, rendering and lighting functionality. Upstream adds native animation graphs, blend spaces, marks, retargeting, morphs, cloth, soft bodies, ocean/planet, lighting/reflections, tessellation and HDR. Reconcile APIs without removing saved-project compatibility. No numbered release.

## Context-exact reconciliation batch 1

All upstream hunk addition/deletion counts matched the compare result; each complete original hunk matched exactly once in Studio text. 9 paths combined; 5 remain from this batch. No partial hunk changes written to unresolved files. No compile claims.

## Context-exact reconciliation batch 2

All upstream hunk addition/deletion counts matched the compare result; each complete original hunk matched exactly once in Studio text. 2 paths combined; 13 remain from this batch. No partial hunk changes written to unresolved files. No compile claims.

## Media and docs reconciliation

Both pins are fast-forward (media +37, docs +31). No prior reference IDs or asset paths removed. Catalogue regenerated to 121 IDs and 266 media paths; native audit count updated. No original demo edits. Native import and behavior verification pending.

## Three-way reconciliation batch 3

Validated base-to-branch line diff reconstruction on both sides and combined only disjoint or identical edit ranges. Resolved: engine/platform/posix/platform_posix.cpp. No changes written to conflicted files.

## Reviewed file and platform conflicts

Native Assets::write permits upstream's flat own: JSON export, preserving existing scene-editor asset permission checks, preview read-only isolation, byte cap and reserved managed/recovery names (case-insensitive). Windows creates missing save ancestors and retains checked atomic replacement. Test rig now persists ordinary own: exports while retaining workspace failure injection. Self-contained checker allows compiler SSE header only for base/math.h. Added export and scene-editor isolation tests. Exact CI pending.

## Three-way reconciliation batch 4

Validated base-to-branch line diff reconstruction on both sides and combined only disjoint or identical edit ranges. Resolved: engine/ui/ui.h, engine/ui/ui.cpp. Conflicted files untouched.

## GPU interface and README policy

Preserve Studio lightmap texture member alongside upstream tessellation and height map fields; combine all other disjoint changes. Root README matches canonical Studio source, exact upstream README archived. Shader constant layouts and all backend implementations still require coordinated reconciliation.

## Three-way reconciliation batch 5

Reconstructed both sides from the actual common ancestor before merging. Space bindings retain the Studio pose-control methods alongside upstream script bindings. Space header retains both upstream tessellation/morph declarations and Studio bake/pose declarations; the corresponding space.cpp implementation is still unresolved. Shader constant layout must put all upstream fields before Studio-only appended probe fields to preserve the new precompiled prefix; reconcile all backend/source variants together, including upstream local reflection selection versus Studio parallax correction. No shader changes in this batch. Workflow delta is optional Android signing; current Studio engine workflow has no Android job, so retain pending disposition rather than replacing release gates. 95 of 106 paths reconciled; 11 remain. Exact CI is pending, staging remains NOT BUILD READY.

## Shader source reconciliation batch 6

Four overlapping paths reconciled against the exact upstream target. Preserve complete upstream View/Object constant layouts (including 128 desktop lights, haze, clustered lights and shadow tiles) before appending Studio primary probe constants and the existing 48-byte dual-probe extension. Restore Studio box-exit projection in the fallback of upstream mirroredAt; upstream per-object reflection boxes take precedence, while the fallback keeps Studio surface-local dual-probe blending. Both HLSL source forms and GLSL updated; runtime shader specialization moves second probe to t14 (upstream height t12 and cluster t13), changes insertion anchor and routes UV2 specialization through mirroredAt. Updated native source-transformation assertions for layout, precedence, slot and extension; raw literal lengths checked below 16,000 characters. Generated upstream bytecode retained. Source checks do not establish GPU compile success.

Remaining backend work: bind t14 in D3D11/12 without disturbing height/cluster slots and D3D12 root SRVs; ensure draw-local upstream reflection overrides restore the primary sky; preserve UV2 and HDR float readback; adapt Vulkan/Metal dynamic uniform sizing and Vulkan descriptor range to ProbeViewUniforms (the old 2 KiB assertions cannot hold the enlarged upstream view); check GL texture units and tessellated variant fallback. Scene runtime remains unresolved, especially animation ownership and both bake/capture paths, temporal history and editor isolation. No workflow change or numbered release. 99/106 upstream paths reconciled (source level); staging remains NOT BUILD READY.

## Backend reconciliation batch 7

Reconstructed both source sides from the common ancestor before merging four backends. D3D11 binds Studio second probe on PS t14, upstream clusters on t13 and tessellation height on DS t12 (cleared after draw). UV2 uses the common mirroredAt helper with upstream local-reflection precedence and keeps its non-tessellated baked geometry path. OpenGL keeps its ordinary/instanced dual-probe variants and restores unit 15 and the active mesh program after tessellation uses that unit for height. Tessellated GL draws use the primary projection rather than the optional dual-probe variant; full simultaneous dual-probe tessellation is not claimed. Metal and Vulkan retain the separate second probe effect-extra binding, upstream cluster/height bindings and upstream dynamic uniform allocation; reserve the full ProbeViewUniforms tail and extend Vulkan view descriptor range. Existing 2 KiB small-block budget remains. Cluster flags are assigned before packing the extended view. All four source changes retain existing HDR capture and upstream renderer changes. No compile or GPU acceptance claims. Direct3D 12 still needs distinct root descriptor ranges, HDR readback reconciliation and UV2 handling. Space runtime and workflow disposition remain. 103/106 source paths reconciled; staging remains NOT BUILD READY.

## Backend and workflow reconciliation batch 8

D3D12 reconciled against the actual ancestor, preserving the upstream domain-only t12 height map, pixel-only t13 cluster table, and DXR t10/t11 root SRVs. Studio t14 is the eleventh descriptor in the picture table; the existing 220,000 descriptor ring remains. Keep full-float RGBA32 probe readback separate from RGBA8 and HDR half-float screenshot conversion, validate formats, preserve target-format MSAA and new HDR10 screen handling. Baked UV2 uses mirroredAt for both shader variants and excludes tessellation, retaining authored atlas geometry. Exact GPU and compile validation pending.

Upstream advanced one commit to 94f73986cd9d7322c7d190369d3600471458d670 (82 commits since 0ff0fec; same 106 paths). Integrated its dxgi1_6 SDK header audit fix without loosening the existing Studio audit. The other upstream change normalizes whitespace in the optional Android signing secret; both Android-only workflow deltas are intentionally not applied because Studio engine.yml has no Android job. Preserve existing release gates and workflow timing policy; if Android packaging is introduced, use the latest upstream signing implementation. Final merge parent must be the updated target (94f73986), not the earlier d1e0f9b. All five renderer sources reconciled, not GPU-certified. 105/106 paths dispositioned; only engine/scene/space.cpp remains. It must reconcile native blend-space/shape sampling with Studio pose ownership and isolate both bake/capture paths from temporal history, camera state, postprocessing and editor overlays. Staging remains NOT BUILD READY; no numbered release.

## Scene runtime reconciliation batch 9

Reconstructed both source sides against 0ff0fec before combining the final overlap, including the upstream blend-space changes, morphs, tessellation, many lights, planet, and temporal rendering. Studio pose graph/state remains the exclusive base skeletal pose when bound; explicit successful native blend/play switches ownership. Native morph tracks, layer morphs and manual overrides remain; Studio graph-driven morph curves are not implemented. Renamed Studio reflection cache to m_studioReflectionProbes, preserving upstream LightProbes m_probes and removing duplicate m_cameraUp. Both capture paths bypass actor-camera refresh, nested capture scheduling, Studio reflection blending while upstream bakes, temporal jitter/history changes, HDR/post effects, editor-only sky/grid/colliders and dynamic particles/mists. Upstream bake saves/restores actor camera and editor orthographic settings. Preserve bake shadow reuse via m_lastView, upstream native reflection-box precedence, and perspective/orthographic picking fields. Planet atmospheric postpass is intentionally skipped during captures pending capture-specific validation. Source inspection found no old blendCount/blendAt/blendBy fields or conflict markers. No runtime acceptance claim.

106/106 incoming paths dispositioned at source level; both submodule pins previously reconciled. This is not yet a build-ready claim. Next gates: record actual upstream merge ancestry at 94f73986, regenerate and verify native API catalogues/fixtures against the integrated sources, run Quick and Windows Development for exact candidate, then resolve any failures before promotion. Verify actual GPU/animation/capture behavior and platform release gates separately. Existing beta development remains untouched. No numbered release.

## Actual merge and verification candidate

Merge cf458e3ca19ac1dd117a5a0a0a36ceb0de07c7e7 has parents e0a692efef200dc0dd741432cfc80fc4056457d4 and 94f73986cd9d7322c7d190369d3600471458d670, with tree 865d02afad1cef2669c5c2e35e6f206ad32744c4 identical to the reviewed staging tree. Comparison against Team-Resurgent:main returned zero incoming commits. Created blueprint/integration-upstream-1.0.5 at the exact merge commit to use the existing integration regeneration and native/Windows verification workflow, run 47788077295 in progress at inspection. No workflow modifications, no production/development promotion, no numbered release. This documentation-only staging update does not alter the tested candidate; use the integration branch and its generated revision for subsequent CI fixes.

## First integration CI repair

Run 47788077295: catalogue regeneration succeeded (generated commit 73ba4a90d8a262fa6be84e526336391b19dd0aab) and native document tests passed. Runtime sanitizer, workspace, Windows native and Windows development builds failed on the same stale Studio animation-preview accesses to removed Moves::blendCount/blendAt/blendBy/ blend fields; macOS was cancelled. Integration commit a54aa55183dc58126104776b836d0fe42430cba3 updates the line editor to Moves::blends, explicitly excludes planar and outgoing blend tracks, and adds regression assertions for nonmutating planar rejection. Verified old field accesses absent in preview and reviewed workspace callers. Run 47791889226 started; no compile success yet. Preserve generated integration branch for further repairs; no Beta 9 promotion or release.

## Second integration CI repair

Run 47791889226: refresh and document passed, Windows Development, Windows native, Linux workspace and sanitizer builds succeeded but all reported the same one failing runtime test (238 tests, 4896 checks, 1 failure): nativeLightingLabTemplateUsesNativeMaterialsAndMovingLight, Cannot add this node. macOS remained queued at inspection. Compared original Beta 9 API catalogue (1452 API IDs) with integrated catalogue (1550): the only removed ID is api:Space:Space::reflections:float, replaced by float,float with optional sky fallback default zero. Fixed template and saved-document migration, added regression covering the serialized legacy node, linked execution, strength value and identical generated source after migration. Checked every API ID in native_assets.cpp against generated catalogue; no missing IDs. Commit b3b85980c1b174f1ae58c40440ed3d009413d106, run 47793663318 started. Reference importer blockers remain reported independently, not hidden or modified. No Beta 9 promotion or release.

## Third integration CI repair

Run 47793663318 passed catalogue refresh, document, runtime sanitizer, Windows Development, Windows native and Linux workspace. macOS was cancelled; desktop orbit/timed/interaction shards failed. All orbit variants had passing native exact position/projection/endpoint assertions, but desktop wall-clock captures did not reliably align with capped simulation dt on software rendering. Added opt-in preview simulation clock and camera-position evidence; capture at simulated 2/4/6/9/10 seconds, assert exact return and stationary camera plus visible geometry and motion, allow only minor raster count variation, and record through the actual endpoint. Interaction log showed a successful transform commit but no observed disk change; route Save on drag-release frame, log successful verified saves, and re-arm fresh shortcut edges while checking the same persisted actor ID. The missed-save root cause is not yet proven, and GUI behavior must be reverified. Commit b4996d4df02fea0954820d2f63ab71c4d302ea4e, run 47797158389 started. No gates disabled, no promotion or numbered release.

## Integration accepted for Beta 9 development

Exact integration revision b4996d4df02fea0954820d2f63ab71c4d302ea4e passed all ten jobs in run 47797158389: refresh, Windows Development, Windows native, macOS ARM64, Linux workspace, document, sanitizer, interaction, orbit and timed. All 106 paths reconciled and actual upstream ancestry retained; comparison to Team-Resurgent:main at promotion showed zero incoming commits. Beta 9 development was still at 43019ff9, an ancestor (123 ahead, zero behind in comparison). Fast-forwarded blueprint/beta-9-development without force to the exact verified candidate, confirmed remote head. Branch-specific Quick/Development checks remain to be confirmed. No numbered release; GPU/backend-specific behavior, physical Xbox hardware and previously documented feature limitations remain distinct from CI acceptance. Preserve staging history and integration candidate.

## Default branch synchronization

User reported 82 commits behind after Beta 9 development promotion. Verified upstream unchanged at 94f73986, default main at 17898c46 was 82 behind upstream and an ancestor of the exact green integration b4996d4 (173 commits ahead of main, zero behind). The default branch already contained Studio work and was not a clean upstream mirror. At user's merge request fast-forwarded main without force to b4996d4, matching Beta 9 development; verified zero incoming upstream commits on both branches. This intentionally updates default source to the verified development candidate, not a numbered release. Older DEVELOPMENT.md clean-mirror guidance conflicts with the existing branch history; do not reset or force-push main. Preserve exact verified tree. Useful next Studio exposure priorities: planar blend editor and graph morph curves; animation retarget/marks; material tessellation and wet surfaces; clustered lights, HDR and native reflections; terrain/ocean/planet authoring; cloth and soft-body workflows. These are candidate authoring improvements, not claimed implemented UI features. Keep hardware validation separate.
