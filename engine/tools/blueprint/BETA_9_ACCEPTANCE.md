# Blueprint Studio Beta 9 — interactive acceptance

Status: NOT RUN. Use disposable projects and independently backed-up installations. This extends BETA_8_9_ACCEPTANCE.md and ANIMATION_STATE_MACHINE.md; it does not replace their checks.

## Automated evidence and promotion

- Main 7ccb61f2: upstream 94f73986, 0 behind, integration run 48262343857 (10/10).
- Reconciled candidate 8e233788: Quick 48272157878 passed; Windows Development 48272115076 passed at source revision ff6c022c. Documentation-only follow-up 5437908d also passed Quick 48272998791.
- Merge 64a92677 records both histories and preserves the exact reviewed tree at 5437908d (comparison: zero changed files); verified main is an ancestor. Original development and main branches remain untouched; no forced updates.
- Run complete Native Blueprint verification on the exact merged candidate. Only then consider a numbered publication branch. Existing full release gates remain mandatory.

- Corrected source candidate `b62a596d8bf7ac1c957e46b2e0d5061bf63a0245` passed all eight Native Blueprint jobs in [48278781003](https://github.com/JayYardley/NexgenRedux-BlueprintStudio/actions/runs/48278781003), including the retried macOS ARM64 job 148265411604. Reconciled merge `5f61d1e7bf2df7f4385fdaf1591a40a6cbfdffda` passed [Quick 48293961844](https://github.com/JayYardley/NexgenRedux-BlueprintStudio/actions/runs/48293961844). Comparison to the native candidate has only four Markdown files changed; main and upstream ancestry are complete (zero behind). Advance the nonpublishing candidate to the documentation-complete merge and require exact-revision native verification before publication. No numbered release or manual/hardware acceptance.

## P0 — project safety and existing behavior

- [ ] B9-01 Clean launch, Redux menu launch, save/reopen backed-up Beta 8.95 projects; verify editable copies of original read-only demos.
- [ ] B9-02 Create and play first-person, third-person, flight and bouncing-ball templates; export and run disposable copies. Record which templates actually exist and work.
- [ ] B9-03 Drag selected actor gizmo, verify saved exact actor ID, undo/redo, both Outliner reorder directions; folder/layer edits must not change runtime graph.
- [ ] B9-04 Open content drawer, wait for native widget thumbnail, close, play linked UI, stop and return to originating tab.
- [ ] B9-05 Repeat project switch/close during animation preview, recovery and export; no stale worlds, failed saves or destructive changes.

## Template coverage audit (candidate de7c79d7)

The following are assertions present in the candidate's native runtime tests, not additional manual acceptance results. Corrected candidate b62a596d passed all eight jobs in 48278781003; the older 48276248843 run is superseded.

| Starter | Existing automated coverage | Remaining interactive checks |
|---|---|---|
| First person | nativeFirstPersonTemplateCompilesAndRuns: actual F hit changes target color, movement, jump, collision stop, eye offset, package round trip | Aim FOV, fire/alternate controller input, HUD, art, complete traversal |
| Third person | nativeAdditionalProjectTemplatesCompileAndRun: live player and camera offset, compile/export/import | Movement, weapon targeting, aiming and camera obstruction |
| Flight | nativeAdditionalProjectTemplatesCompileAndRun: course geometry, aircraft parts, generated course functions, W movement and Shift reset, package round trip | Ordered checkpoints, timer, finish, boost, repeated reset |
| Rolling ball | Same test: course geometry, actual collider, W movement and Shift reset, package round trip | Grounded jump, ordered checkpoints, timer, finish, actual obstacle contact |
| Bouncing sphere | beta31BouncingSphereEditableProject: historical fixture load/compile; desktop starter, sphere/box collider, falling/rebound and Space reset | Visual presentation, repeated reset, performance; no changes to historical fixture |
| Terrain Lab | nativeTerrainLabTemplateStreamsAndInstances: 144 real copies, height/color and LOD availability, package round trip | Visible streaming, camera, LOD changes, frame time/memory on actual target |

Do not infer complete course or third-person weapon gameplay merely from generated-function presence or a compile pass. Record screenshots, input device, exact starter ID and target runtime for each check. Preserve read-only references and existing release gates. Simplified adjustable-polygon collision was explicitly deferred to upstream in the Beta 8.7 feature register and remains outside this acceptance scope.

## P1 — animation, rigging and derived media

- [ ] B9-06 Import a real skinned model; compare ordinary native clip, line/planar blend and pose graph. Check shared clip browser, search, native indices and explicit Apply semantics.
- [ ] B9-07 State transitions (parameter, request and phase), independent clip rates/restart, layer masks, multiple independent actors, bound/pending model behavior. Verify legacy graph playback and undo.
- [ ] B9-08 Two-bone IK target/pole, reachable/unreachable poses, preview drag, gameplay targets and invalid inputs. Observe actual limb orientation and unaffected bones. Test nonuniform scale fallback.
- [ ] B9-09 Test native morph tracks, Studio graph/controller morph curves and exported playback with a compatible mesh. Record unsupported cases separately.
- [ ] B9-10 Retarget between different rigs: mapping, named profile save/browse/load, donor/destination side-by-side, frame stepping and range loop. Compare skeleton and skinned preview.
- [ ] B9-11 Export full/range/named clip copies; reload, sample fractional endpoints and inspect clip duration. Assign model or model+startup clip, verify inherited overrides and undo. Original model and existing clips must survive.
- [ ] B9-12 Media inventory, skeleton playback, isolate/rename/remove in copies, collisions and invalid input; verify original GLB/glTF/FBX and existing actor references are unchanged. Do not claim skinned Media preview.

## P1 — updater and platform compatibility

- [ ] B9-13 Check for updates from Help and Project Library on a numbered build and a development build. Test timeout, cancel, offline/rate-limit response, no matching host package and older compatible fallback.
- [ ] B9-14 Confirm browser download prompt and decline path; verify correct official fork asset URL and no automatic installed-file changes. Existing browser-based updater only. Separate downloader stage 6 is not part of this candidate.
- [ ] B9-15 Repeat earlier renderer acceptance on D3D11, D3D12, OpenGL, Vulkan and Metal as available; record actual backend, GPU, driver, ray tracing, HDR/capture, tessellation and probe behavior. Known simultaneous GL dual-probe tessellation limitation remains.
- [ ] B9-16 Export representative scenes and animations to supported targets. Test stock original Xbox separately (64 MiB/733 MHz); measure memory, frame time, startup and stability. No emulator or desktop result substitutes for physical hardware.

Record exact commit, package, OS, GPU/driver, backend, project/model, test ID, Pass/Fail/Not available, screenshots and reproducible steps. No credentials or private project data. Any crash, data loss, wrong asset overwrite or invalid package publication blocks release.

## Beta 9 publication scope exception

User authorized omitting macOS from Beta 9 after repeated hosted runner cancellations (final candidate 39d3097, Native 48296454346: all seven non-Mac jobs passed, macOS retry 148313059368 cancelled; Quick 48296448667 passed). Scope exception to exact Beta 9 release and its candidate branch. Skip both macOS runtime and Cook architectures; retain Windows x64/ARM64, Linux x64 desktop, Xbox ZIP/XISO, UWP x64, four Windows/Linux Cook builds and VS Code (11 assets plus checksums). Native Windows and Linux document/sanitizer/workspace/GUI gates, all remaining engine builds/tests, README protection, archive checks and immutable tag gates remain mandatory. Source/platform code unchanged; future releases default to full coverage. Exact release CI and physical hardware/manual acceptance not yet confirmed.

## Published verification

Beta 9 published from exact `d8ced44ba27f66aa6b78b83f2168fdab89a4f753` via [release #95](https://github.com/JayYardley/NexgenRedux-BlueprintStudio/actions/runs/48321458632): all 21 required jobs passed, including native first-person interaction, runtime sanitizer, Linux full desktop rendering, four Cook packages, Windows Defender checks, and publication with 11 packages and SHA256SUMS.txt. Upstream-only publication job skipped as intended. Quick 48321434873 and Windows Development 48321434961 passed. [Published tag](https://github.com/JayYardley/NexgenRedux-BlueprintStudio/releases/tag/blueprint-studio-beta.9) resolves to the exact verified commit; main fast-forwarded to that revision, zero incoming upstream commits. macOS exception remains limited to Beta 9. Manual interactive/GPU/physical Xbox acceptance remains unverified. Keep the numbered release branch and tag immutable.
