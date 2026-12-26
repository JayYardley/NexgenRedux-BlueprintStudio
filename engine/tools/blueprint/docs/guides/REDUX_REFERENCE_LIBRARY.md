# Permanent Redux reference library

Pinned media revision: `1a43e5a7b0e9f828ec38c4509c91c5896ab763f1`. All 121 folders containing showcase main.as are represented, including the showcase home and scene editor. The compiled catalogue is independent of user file lists; deleting a working copy never removes a reference. Opening a converted demo creates fresh private native assets and an editable document; save it under a user project name to keep modifications.

## Acceptance states

- Try original import: not certified; use strict importer, validate original and generated AngelScript.
- Editable adaptation: a documented implementation of the original behavior using existing native APIs (Tiles initially). Do not label this lossless.
- Direct import / compiled: original source imported and both compile. Behavioral comparison and editor authoring regression still required.
- Needs importer work / asset tooling / compile failed: keep the catalogue entry and source intact; record first blocker. No dummy graphs.

## Iteration

1. Run nativeReduxPermanentReferenceCatalogueAudit with the pinned media, retain REFERENCE AUDIT log rows per screen. Inventory all first failures, group by shared language/API/asset capability.
2. Implement the common capability in native importer/catalogue/editor, with exact types, execution semantics and understandable node names/pins. Prefer Unreal-style graph, construction, widget and scene authoring over project-specific substitutions.
3. Retest the original sources, then compare runtime output and input-driven state against original demos. Preserve original media and screen manifests. No claim of parity based only on compilation.
4. Add a reviewed adapted source only where necessary and document each difference, retire it when the original can be imported directly. Keep every reference permanent across releases.
5. When updating the media submodule, regenerate studio_reference_catalog.inc from the pinned Git tree and reconcile additions/removals; retain prior reference fixtures when a demo is retired upstream. Validate catalogue and asset paths.

The first pass does not implement all conversions or lossless mixed source. Cross-screen references and case-sensitive/uppercase asset paths remain explicit blockers. Original native demo dependencies are copied from pinned media into private roots; no runtime dependency on a separate game engine. 

The project browser reference folder has a title/ID/category/description search, and the native desktop regression opens Tiles by clicking where a normal project delete button would be: the permanent entry opens as a private copy instead, never producing a deletable managed project file automatically.


### Audit visibility and first shared fixes

Run #281 passed Windows/macOS runtime tests but did not expose successful CTest stdout. The workspace workflow now emits all 85 per-screen rows, checks unique coverage and groups the exact first diagnostics. Read the `Report all 85 native Redux reference import results` step, not just the test's pass/fail. Source inspection of 20 original pinned screens (not native conversion counts) found conditional expressions in arena, blend, blocks, cache, clip, gauges, input, moves, sounds, system, text, tweens, widgets and wireframe, and ordinary numeric field defaults throughout. Typed Select and exact numeric field defaults address those shared gaps; no complete demo conversion is claimed until the audit reruns. Asset-loading field initializers are still a separate priority and must preserve original construction semantics.


Run #283 logs exposed widespread field initializer blockers and a broken validation setup: the test called validateBlueprintSource before initializing Screens. Do not treat its 0 direct/0 adapted count as a valid baseline. A paused audit host now enables actual source validation. The first construction-default pass supports literal Font/Texture/Sound factories and typed sized/list array defaults. See FEATURE_REGISTER.md.


The next shared importer pass includes live-bound native int/uint loops, nested value-returning local function expressions and plain data-only classes mapped to Studio structures. These are bounded first implementations, not general AngelScript parity; user-authored live loops should be profiled on original Xbox. See FEATURE_REGISTER.md for precise limits.


The #283 macOS log contained 85 first-blocker rows: 43 lexer unsupported-character/directive, 31 field initializer, 1 array initializer, 3 expected-colon, 3 expected-parenthesis, 2 string escape, 1 unsupported declaration and 1 invalid validation-host diagnostic. Prioritize safe native language support (including reference parameter syntax and bitwise expressions where appropriate) after the corrected audit reruns. These counts are not complete conversion results.


Verification #285 passed every job and the corrected audit produced 1 direct (main), 1 adapted (tiles), 83 blocked. Custom object and handle arrays address first blockers in cases, memory, particles, embers, gallery, lights, loading and other demos; no complete conversion is asserted until the next audit.


Object graphs now include native constructors and member functions (typed instance target, self, execution and expression calls). The new object/array capabilities are exercised by document and native-runtime regression tests. The actual 85-demo audit must be checked after the new candidate; the #285 baseline is 1 direct / 1 adapted / 83 blocked.


Upstream 1.0.2 media delta changes only showcase/main/main.as (version display); no reference IDs were added or removed. All 85 entries remain permanent. Rerun the native import audit with the new pin; previous audit counts are historical.

### Upstream e1d3c6b / media 6f4235e audit
The new catalogue is generated from the pinned media tree: all 85 previous IDs and 237 assets remain, plus 15 new IDs and six assets (100 screens, 243 asset/shared paths). Original demos remain permanent educational references; open a private copy to edit. New demos: Bright (HDR and GPU particles), Cameras (orthographic/roll/debug drawing), Console and Disks (read-only Xbox system/storage), Copies (instanced geometry), Desktop (OS integration), Hulls (convex collision), Making (runtime-generated assets), Materials (physical shading), Microphone (audio capture), Ray Hills and Rays (capability-gated tracing), Spotlights, Surfaces (render targets) and Xbox 360 (platform features). The exact native import audit must report all 100 IDs; no conversion parity is assumed. Quat-based copies/debug-box APIs and new complex types require dedicated visual type support; no unsafe storage or microphone automation is added. Retain exact-source forest preview safety guard.

Workflow #32 (bc2ea2c, media 6f4235ee): all 100 entries were audited, 1 direct compile, 1 adapted (Tiles), 98 blocked. This is complete diagnostic coverage, not conversion parity. New Hulls, Cameras, Materials and Rays report parser `Expected '('`; Copies reports unsupported primitive/array declaration; Ray Hills reports no supported type-safe `Space::height` action signature. Forest remains blocked on direct import while its reviewed procedural preview remains separate. Retain originals and address shared importer capabilities in subsequent work.

### Windows direct imports of Tiles and Melt

The library imports each pinned original into editable Blueprint graphs. Tiles now opens directly from its original script. The historical adapted Tiles starter remains available under New project. Melt also imports directly. Its input switches between three native distance-field scenes.

The Windows audit uses a separate validation host under audit/main. The previous showcase/main host masked the real home script, so historical direct counts for main included a test fixture. The native playback regressions exercise both source and generated code, including painting at the brush boundary in Tiles and the field shapes, materials and camera across all three modes in Melt.

From the repository root, build the runtime test target once and run the exact audit or playback test by name in PowerShell.

```powershell
cmake --build build-studio-local --config Release --target nx_blueprint_tests --parallel
& '.\build-studio-local\Release\nx_blueprint_tests.exe' nativeReduxPermanentReferenceCatalogueAudit
& '.\build-studio-local\Release\nx_blueprint_tests.exe' nativeReduxTilesTemplateUsesRealShowcaseFiles
& '.\build-studio-local\Release\nx_blueprint_tests.exe' nativeReduxMeltReferenceModes
```

The local audit on media 6f4235ee found 2 direct imports (Tiles and Melt), 0 adapted imports and 98 blocked. Forest now gets through its vector defaults, target-specific count, initial random positions and terrain-height query. The first remaining diagnostic is line 24, where a random sample inside a model-selection expression chooses pine or oak. Preserve one native RNG draw at each original evaluation, including conditional branches.

### Direct Forest import

The Windows audit now records three direct graph imports (Forest, Melt and Tiles), zero adapted imports and 97 blocked entries. Forest supports its original procedural generator, numeric HUD and camera controls. Choose the Forest row for its editable project or Preview forest for temporary scene experiments. The focused Windows runtime test is named nativeReduxForestReferenceMatchesOriginal.

### Beta 9 reference-driven coverage
Windows development exposes the existing 100-screen audit from CTest's LastTest.log, validates coverage and reports grouped first blockers on the Actions summary. Previous documented baseline remains Forest, Melt and Tiles; the next exact audit determines current counts. Native vector arithmetic, zero constructors and Vec3 geometry methods are shared capabilities useful to Lights, Physics, Shooter, Topple and camera/navigation examples, not a claim that these demos now import. Remaining known gaps include readonly reference-parameter representation, chained member access, typed enum and vector array initializers, nested loops, effectful calls and general object/behaviour interactions. Bundled source and media remain read-only; any authored copy is saved separately under a new project name.

The new Lighting Lab starter is an independently authored project, not a replacement or conversion of the permanent Materials, Lights, Probe, Solids or Rays screens. Its native material and light graphs can be edited immediately; reference demos continue to require a private named Save As copy.

Beta 9 pure expression chaining addresses pinned Topple (Input::padTriggers(0).x), Shooter (nested position/color reads), and geometry calculations in other demos. Chained writes, arbitrary effectful receivers and out parameters are not implemented. No direct-import count claimed until audit completes.

### Windows development audit 47257392205 (318c02e6)
All 100 exact pinned screens reported; 3 direct, 0 adapted, 97 blocked. Top grouped first diagnostics:
- 47: Unsupported character or directive; source was not converted.
- 13: Expected '('.
- 12: Only unique supported primitive or array declarations are supported.
- 3: Unsupported function return type.
- 2: Unsupported string escape.
Source checks for Arena, Blend, Gauges, Contraptions, Physics, Platformer, Rally, Shooter and Topple show const &in parameter syntax at the first lexer blocker. Priority: represent read-only reference parameters in the actual graph signature and generated AngelScript (including arrays), retaining alias semantics; do not silently substitute pass-by-value. The remaining lexer group must be inspected individually. The Windows job failed only operator test fixtures (four native runtime and six document assertions); Bouncing Sphere, vector playback, Lighting Lab and the audit itself passed. Both suites' Vec2 inputs corrected in subsequent commits. No change to original media or reference policy.

Beta 9 read-only reference parameters now have a native signature representation (constRef metadata) and generated const Type &in, not a by-value approximation. Supported types are native numeric/bool/string/Vec2/Vec3/Color and existing arrays of value types; mutable/out/inout and handle reference parameters remain explicitly unsupported. The Windows audit must be rerun to determine the next blockers; originals are untouched.

### Upstream 1.0.4 media reconciliation (staging)
All 100 permanent reference IDs and 243 asset paths were compared against the complete new pinned Git tree; no additions/removals. Fourteen demo script blobs changed. Prior pin `6f4235eec315a32f4bb4f7eee2f7a6805360a819` remains recorded for historical reproducibility. Rerun original/generated native reference audit on the exact integrated candidate; no import or behavioral parity claimed.

### Beta 9 quaternion importer
Native quaternion constructors, literal identity/XYZW defaults, value variables and read-only function parameters, pure rotation methods and typed multiplication now have graph mappings. Arbitrary initializer expressions, quaternion component mutation, compound assignment and unsupported native APIs remain explicit diagnostics. The permanent media and educational reference policy are unchanged. The exact audit and original/generated runtime comparison must pass before claiming demo conversion improvements.

### Upstream 1.0.5 media staging

All 100 previous educational IDs and 243 assets are preserved. New catalogue contains 121 screens and 266 asset/shared paths. Added screens: animator, bounce, cloth, crowds, cutscene, daylight, face, floors, fracture, graph, haze, jelly, manylights, mirror, morphs, ocean, planet, retarget, smooth, tessellation, wet. Media pin is 37 commits ahead with no removed files; docs pin is 31 commits ahead. Regenerated from the exact pinned tree, not assumptions. Original media remains read-only; run exact native import and behavioral audits before acceptance. No parity claim.
