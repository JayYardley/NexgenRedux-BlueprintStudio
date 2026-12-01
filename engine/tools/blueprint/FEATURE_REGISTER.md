# Blueprint Studio feature register

Baseline: published Beta 8 (324c5a3f890aeb8634a9a8c86572a35113b6d0b7).
Reconciliation source: blueprint/integrated-workspaces (7e081b0759bec7d4e57533f5d7f6a6a920dd83e7), including blueprint/node-parity, and blueprint/test-bouncing-sphere.
The old workflow definitions are intentionally not restored; current numbered beta publication gates remain authoritative.

| Feature | Integration state | Required verification |
|---|---|---|
| Standalone project library, template picker, deletion and recovery | Restored / updated in development | Native X11 startup, create, reopen, cancel delete, delete, recover |
| Graph / Scene / UMG workspace navigation | Restored in development | Native X11 interaction |
| Scene primitive palette, placement, outliner and details | Restored in development | Native X11 placement and document compile |
| Editable first- and third-person arena geometry | Restored in development | Runtime character movement, collisions, camera |
| Launchpad and component overlap event graph | Restored in development | Real World collision and launch test |
| Safe literal conversion, pure pin promotion, vector defaults and private collapsed graphs | Restored in development | Document and runtime regression |
| UMG drag/drop, wrap/replace and extra widgets | Reconciled with Beta 8 Size/Scale Box and resolution support | Native GUI insertion and document regression |
| Bouncing Sphere starter and example | Restored in development | Load, roundtrip, compile, native physics rebound |
| Multi-adapter Xbox debugger and shared-media migration | Retained from Beta 8 | Platform compilation and physical Xbox verification |
| Universal docking, cross-platform detachable tools and full native scene-file editing | Partial, not claimed complete | New design and native platform interaction testing |
| Full UMG and Sequencer visual redesign | Partial; initial icon and palette improvements | User review and broader interaction coverage |

Before publishing a beta, compare active feature branches to the proposed release SHA, review unmerged functional commits, verify each recovered feature in the current code and record CI evidence. Successful packaging alone does not prove feature completeness.

## Beta 8.1 consolidation

Candidate base: c46fcba2929055929023ea4d918f38bbc8969bb1. Compared every existing repository branch against this base. The historical review, upstream-integration, audio, portable-project and numbered beta branches are ancestors except for the following divergent histories.

| Divergent source | Reconciliation |
|---|---|
| integrated-workspaces / node-parity | Eight historical commits: restored source and regression coverage in ad7c917 and c46fcba; keep the current UMG palette layout, widget types, shared-media handling and current native catalogue. |
| test-bouncing-sphere | Example matches the historical blob 79837a2a0df7e6ebb54dd3ef75f7f63506fa9b37 exactly; restored template and runtime physics coverage in 7a8d90f. |
| integration-d77c22e | Historical Packed readI64/writeI64 definitions present in the current generated catalogue; preserve newer generated fixtures. |
| beta-3 | Historical release/workflow edits superseded by the current numbered beta and native verification workflows. Do not restore old CI. |
| main | Historical Cook Defender and checksum gate retained in current engine workflow. |

Verification at base: run 275 passed document, debugger and platform-file tests, plus native X11 project-library, integrated scene and widget, template preview/export, deletion and recovery interaction. Runtime CTest failed two tests that still navigated the pre-three-view project browser. Beta 8.1 updates those tests to explicitly select Import & recover; all original data/manifest/recovery assertions retained. Exact candidate must pass all native and platform publication checks before release. No hardware or full Unreal-equivalent UI claim.

Incomplete work remains tracked above: universal docking, detachable tools on all desktop platforms, arbitrary native scene-file authoring, UMG/Sequencer visual parity. See POST_BETA_2_ROADMAP.md for longer-term runtime and authoring scope.

## Beta 8.2 development — first implementation slice

- Scene workspace: independently resizable placement palette, outliner/details widths, content height and outliner/details split; layout saved with existing editor preferences. Exposes the native Redux scene-file editor directly from the integrated Scene workspace, with existing save/return behavior. Arbitrary native scene entities are still not directly editable inside the Blueprint placement viewport.
- Sequencer: colored position/target/FOV/event lanes, diamond keys, cursor-centered wheel zoom and Shift+wheel pan; existing timeline data and authoring operations retained. Complete dockable track/curve/viewport redesign remains outstanding.
- UMG: hierarchy heading, drag target hint and active palette selection feedback. Further redesign required.
- Reverse import: sequential initialized local declarators in one statement; original strict failure/transaction semantics retained. New document regression test. Complete AngelScript coverage remains outstanding.
- Hardware validation: requires an actual console; do not certify hardware based on CI or emulator output.

Exact development revision needs native CI and desktop interaction tests before promotion.

### Native detached tools

Added Linux X11 and macOS Cocoa modeless tool-window implementations of StudioPanelView/StudioPanelCommand, retaining Win32's existing implementation. Tools share the active document and workspace validation; they do not open a duplicate Studio project. Linux currently uses a basic ASCII editor and X11-native list; macOS uses native table and text controls. Separate Xbox debugger windows on Linux/macOS, independent graphical viewport windows, arbitrary docking positions and interaction coverage are still pending.

### Acceptance coverage

Added X11 interaction regression for the scene divider and separate graph tool window (open, resize, close, retain project). See [original Xbox hardware acceptance](XBOX_HARDWARE_ACCEPTANCE.md) for the required physical test matrix. Hardware is explicitly NOT RUN. The release branch should not be created until the intended 8.2 scope is completed and verified.

### Real Redux project editing: Tiles

Added **Redux Tiles** under New project. It imports an adapted version of the actual pinned Redux Tiles showcase into normal editable nodes and preserves its original scene JSON, terrain sheet, source and manifest in the new project's private media. The original showcase is never overwritten. The source adaptation moves asset loads into onEnter, makes numeric and colour types explicit, expresses clamped brush movement with branches, and captures the position before the tile actions. The original and generated scripts are exercised against identical native media by the runtime regression. New importer coverage includes comma-separated member/module field declarations and existing Vec2 component and sine/cosine nodes.

Remaining tooling exposed by this exercise: direct tile-map painting in the native Studio scene workspace; expression-based field initializers with construction semantics; automatic unambiguous typed conversions; nested effectful calls with evaluation-order preservation; source-to-node mapping and lossless mixed source editing; named colour constants. These are not marked complete. See REDUX_PROJECT_EDIT_AUDIT.md.

### Xbox debugger — integrated deployment and discovery

Windows detached debugger now includes a Build / install page with native file/folder browsing for Python, helper, runtime and cooker, start screen selection, and build/install/update/launch actions through the existing validated workspace deployment pipeline. FTP password is masked and not included in view state. New dark title decoration and dark controls use native Win32 painting. Platform test exercises page switch and build command transfer without executing FTP. Native macOS/Linux debugger implementation remains open; their legacy in-workspace deployment is retained. Discovery now sends adapter-directed and bounded local unicast UDP, reports interface addresses and failures, and supports a typed IP hint. Actual Xbox discovery still needs hardware validation.

### 8.2 contextual import pass

Added conservative contextual numeric casts and overload ranking in the importer, plus default alpha for three-component Color constructors. Exact overloads are preferred, ties and unsafe conversions rejected. Regression coverage added; verify exact candidate before release. Full expression and initializer coverage remains open.

### 8.2 native tile authoring pass

Added a native letter-grid tile painting workspace accessible from Scene, with layer/brush selection, dot-brush erase, bounded per-edit undo, draft save, external-file conflict checking and preservation of unrelated scene JSON values. The grid is an editor visualization, not a texture/autotile preview; arbitrary native entity editing and tile map file selection beyond scene.json remain open. Regression coverage added; verify the exact candidate before release.

### 8.2 cross-platform debugger first pass

Linux X11 and macOS Cocoa now expose a modeless native debugger panel with address editing, discovery/cancel, connection and execution controls, watches and diagnostic rows, using the same shared workspace connection. Windows and in-workspace discovery also expose Cancel scan. Native deployment file pickers and a richer dedicated deployment page on Linux/macOS are still outstanding; their Build / install action uses the existing workspace. Added command-gating regression coverage. Platform compilation and physical hardware acceptance required.

### 8.2 tool layout and UMG palette

Floating tools can be individually docked from Window / Floating panels, or docked together. The active floating tool set is persisted in editor-only preferences and restored after the project browser is dismissed. Arbitrary in-client panel docking, persisted OS window coordinates and native graphical viewport detachment remain open. UMG palette gains All / Layout / Controls / Visual / Reusable filtering while retaining existing drag and drop coordinates and widget definitions. Full UMG redesign remains open.

### 8.2 camera curve editor

Sequencer now switches its path preview to one of seven editable scalar curves (camera XYZ, target XYZ and FOV). Dragging a key vertically modifies the existing native sequence draft using the same strict key validation as typed edits; Apply retains the existing undoable asset/node transaction. Preview samples the actual interpolation and cuts. Independent per-property key times, tangent handles, track docking and rendered scene camera preview remain outstanding. Added document regression tests for valid and rejected curve edits.

Verification #279 (4869079): document and macOS native jobs passed; Linux compilation reported -Werror=misleading-indentation in the shared debugger panel. Corrected the line rather than weakening the build flags. Later layout/curve changes require the next exact-revision verification. Hardware acceptance remains NOT RUN.

### Permanent Redux reference projects

Project browser includes a default-collapsed Redux demos folder with 85 pinned showcase screen entries, including home and scene editor. Immutable reference catalogue is separate from managed user project files; no delete action. Each successful open creates a new private asset root and editable graph copy; originals remain bundled. Strict original source import is tried first, with reviewed Tiles adaptation as the only fallback. Unsupported entries stay visible and show a precise importer/asset diagnostic, not a fake empty project. Native runtime audit attempts all entries, reports first blocking reason and distinguishes direct compilation from adapted conversion; physical behavioral parity is not inferred. See REDUX_REFERENCE_LIBRARY.md for iteration policy.

Verification #280 (8e1c995) completed successfully on all five jobs before the reference-library changes. The new exact revision requires fresh verification, including permanent-folder protection and catalogue audit.


### 8.2 native named colour nodes

The importer and native node library now expose the nine documented Redux Color constants (White, Black, Red, Orange, Yellow, Green, Blue, Purple, Gray). Each is a typed pure node under Values / Colors, generated as the original engine symbol rather than a baked approximation. Local, parameter, member and module variable names take precedence on import. Added document save/reopen, rejection, local-shadow and native draw regression coverage; exact-revision CI remains required. Tiles is still an adaptation until its remaining original-source blockers are resolved.


### 8.2 showcase-driven Select and field defaults

Native CI #281's successful Windows/macOS runtime jobs suppressed audit rows because CTest uses --output-on-failure. The Linux workspace now explicitly extracts all 85 native audit rows and totals from LastTest.log and groups exact first-blocker diagnostics; a missing or duplicate row fails the audit-report step. No conversions are counted from a green test alone.

A direct inspection of 20 pinned source files found recurring conditional values and integer-initialized float/uint fields. Added typed Select nodes (11 value types), preserving short-circuit evaluation and right-associative nesting in the original script runtime; mixed branch types remain rejected. Exact ordinary signed integer defaults for float and nonnegative int defaults for uint now retain the field's declared type and construction timing. Added source round-trip, rejection and original/generated runtime checks, including unselected division by zero. Asset constructors, arrays and arbitrary nested effectful expressions remain outstanding. Exact revision requires CI.


### 8.2 construction defaults and audit repair

Run #283 exposed two runtime regression failures caused by calling Screens::validateBlueprintSource before Screens::init, including the catalogue audit's false compile-blocked result. Runtime tests now initialise their actual screen, and the catalogue starts a paused validation host before checking source. Audit reporting is retained even if the preceding runtime test fails. Added native construction-time Font, Texture and Sound defaults, bounded typed array list and sized defaults, and an editable variable-initial-value control with syntax hints. Native class field emission retains explicit declaration order. Original asset factory calls execute in the original construction phase, not On Enter. Asset path portability is enforced. General object constructors and object arrays still require further work. Runtime and document regressions added; exact revision verification pending.


### 8.2 live loops, expression calls and custom data

Added native zero-based int/uint For loop nodes whose bound is evaluated on every iteration, preserving original mutations to the bound. Existing bounded Repeat remains unchanged; dynamic <=, break/continue, index reassignment and nonzero start remain unsupported. Live loops use native script statement limits, not a hidden iteration clamp. Added Evaluate function (each use) nodes for nested value-returning local function calls, retaining native argument evaluation and lazy branch semantics instead of eager hoisting. Ordinary execution calls still capture once; expression nodes reevaluate per downstream use. Nested action APIs and arbitrary receiver chains remain outstanding. Data-only classes with up to eight primitive/vector/colour members map to existing editable structures; native member read and stored-variable write nodes are included. Custom constructors, methods, handles, object arrays and larger/custom nested structures remain outstanding. Added document and runtime comparison regression tests. Exact revision CI pending.


Verification #284 compiled native document tests with sanitizers and ran 152 tests / 2210 checks; four failed assertions in two old regressions expected nested arithmetic calls to be rejected. Replaced obsolete assertions with positive checks and retained transaction, explicit-instance and unknown-method rejection checks. Added Model@ to typed variables, capture, null and native construction asset defaults. The previous source audit log contained 43 unsupported-character/directive diagnostics, 31 unsupported field initializer diagnostics, 1 array initializer, 3 expected-colon, 3 expected-parenthesis, 2 string escape, 1 unsupported declaration and 1 invalid validation-host diagnostic. These were first blockers, not complete capability counts. Exact head still requires native verification.


### 8.2 native custom object references and arrays

Verification #285 passed all five jobs; corrected audit recorded 1 direct (main), 1 adapted (tiles), 83 blocked. Custom type nodes now include native new reference, null, capture/reassign, read/write members, value arrays and reference arrays with typed operations. Added arrays for Entity, Texture, Model, Sound, Font and Widget handles. Custom data members support up to 32 fields, typed engine handles, self references and literal defaults. Explicitly reject recursive value members; reference cycles retain native AngelScript GC semantics. Variables UI exposes custom value/reference/array types. New tests compare original and generated object state and lifetime semantics. Exact revision verification required.


### 8.2 custom object construction and methods

Custom object declaration graphs now support native constructors and methods with their own editable body graphs. Methods emit inside the native AngelScript class (not as Screen functions); self/member access, typed parameters, instance target pins, execution calls and per-use value calls preserve separate native instances. Constructor calls expose typed argument pins. Create a function, then set its signature to `constructor Enemy void(start:int)` or `method Enemy.hit void(amount:int)` after declaring `Enemy` with `struct(hp:int)`. Method nodes appear in the context palette and double-click opens their graph. Data declaration and method graphs are included in library packages; metadata round-trips with the native document. Native recursion remains rejected; overloaded constructors/methods, inheritance of plain custom objects, forward class declarations and arbitrary default expressions remain unsupported. Added authoring, serialization, invalid recursion and original/generated runtime comparisons for independent instances. Verification required before release.


### 8.2.1 deployment hotfix

Beta 8.2 was already published by workflow #70; preserve its immutable tag. Windows file pickers now use the appropriate COM apartment, with a private STA fallback when the GUI thread is already MTA, explicit file filters and runtime folder validation. Python discovery uses installed PythonCore registry entries and explicit PATH entries (skips Windows Store aliases); Python download link appears only when no interpreter is found. Desktop packages contain the matching deploy_xbox.py beside Studio; default to it and report obsolete game.json rejection explicitly. FTP credentials default to xbox/xbox and remain session-only across retry. Dashboard FTP scan uses nonblocking bounded TCP 21 greeting probes across local IPv4 adapters including ICS, does not send credentials, and only selects recognisable Xbox greetings. Running-title UDP discovery remains separate; both fill the deployment IP. New helper protocol regression and package presence checks. Linux/macOS native deployment process launching is still unavailable; Windows is the deployment UI target. Hardware acceptance and interactive Windows picker verification remain pending.

Regression coverage now checks native Win32 default/retained credentials, dashboard scan command, cancellation, IP autofill and closing. A shared FTP greeting classifier rejects unrelated services and incomplete greetings. Installed Python candidates are checked for Python >=3.9 by a bounded isolated version probe. No password or FTP login is used during discovery.

Repository transfer to JayYardley/NexgenRedux-BlueprintStudio retained GitHub repository ID 1474112014, hotfix commits and immutable beta tags. Native verification #287 was cancelled during transfer; release and upstream integration workflows now use the stable repository ID instead of the former owner name, retaining their fork protection. Upstream main remains 9ba9ca2; fork main remains 4b69245; no upstream changes were introduced. Exact new revision verification is required.

### 8.2.1 self-contained deployment and custom folders

The exact canonical deploy_xbox.py is compiled into Studio as generated bytes, extracted to each private job folder and passed to Python automatically; the helper path is no longer a field or a separately packaged file. game.json is generated by compileAndExport from the native project and the helper preserves the chosen home screen. Build/install and verified launch accept arbitrary valid directories on E/F/G, including /F/1test/Redux, create missing parents, refuse existing title folders and retain identity-verified incremental updates. Partition roots and system drives remain blocked; FATX/path safety remains. Added custom nested path and existing-title regression tests, plus the seven-field Win32 command regression. Fixed #288 MSVC C4244 warnings by using float dimensions in the deploy canvas. Exact revision verification pending.

Verification #289 stopped at the self-contained dependency audit before compilation because the new byte header is generated in the build tree. Added a narrowly scoped exception for the one Studio source/header pair, requiring the canonical in-tree Python helper to exist; no external dependency or network fetch introduced. All other dependency checks retained.

Verification #290 passed the dependency policy and complete document job, but Linux, Windows and macOS all failed compiling nx_blueprint_tests: its workspace source could not see the generated deployment header. The Linux reference report also lacked LastTest.log because the build failed; the sanitizer was cancelled. The shared desktop CMake workspace setup now adds the same sources and private generated-header include directory to both Studio and runtime tests, using one canonical configure-time byte generator. A standalone CMake fixture compiled both consumers, verified byte-for-byte helper contents and verified automatic regeneration after a helper edit. Full exact-revision native CI and hardware acceptance remain required.


### Upstream 1.0.2 integration (9ba9ca2)

Beta 8.2.1 already contained 26 of the 31 commits missing from fork main. Merged the remaining five upstream commits (25db7d2, 8d72d6f, 28d01aa, c722843, 9ba9ca2) on a dedicated integration branch. Retain existing Studio deployment header setup, dependency policy, native tools and numbered beta release gates. Upstream VERSION supplies engine/Cook version and commit metadata; the two App properties are pure string nodes generated from the original script reference. Cook gains WOFF2 collections, image-font glyph mapping and manual kerning; upstream Digger and shared synthesized sounds are native Cook templates, not yet editable Blueprint project templates. Expose these through existing Cook integration rather than duplicating the engine. Dedicated Studio font/glyph authoring, Digger graph import, and use of the shared sound script as editable graphs remain unimplemented. Hidden Win32 recording size fix retained. Native reference media changes only showcase/main/main.as, so preserve all 85 entries and rerun the original-source audit. Exact integration CI, Windows GUI and physical Xbox acceptance not yet verified; no numbered beta published by this integration.


### Default branch synchronization

Promote the published, fully verified Beta 8.2.2 source (c79ac206dfa6bb12578db7f4ee76fb275f88d83b) to main, retaining main's historical Cook Defender commit in the merge ancestry and the newer Windows Cook scan/build-info gate in the verified release tree. The upstream engine publisher is restricted to Team-Resurgent/NexgenRedux, and the fork's main promotion does not trigger duplicate platform packaging. Numbered Blueprint Studio beta branches remain the only fork release path; their native verification and full packaging gates are unchanged. Keep main aligned to the latest verified published Studio revision, never an unverified development branch. Beta 8.3 development remains separate. The promotion changes workflow policy/documentation only relative to the published release; no new runtime or editor code is introduced.


### Studio repository branding and upstream README ownership

The fork root README now describes the Studio beta, intended workflows and prospective roadmap; AI-generated workspace and banner illustrations are explicitly concept art. The canonical root copy is stored under docs/blueprint-studio/README.md and all artwork is versioned locally. README-UPSTREAM.md preserves the exact original README of the integrated upstream commit. The sync script restores the Studio-owned README and archives upstream documentation using the upstream merge base, and upstream integration CI invokes it before generating native catalogues. An independent README protection workflow checks main/development pushes and PRs affecting branding; numbered beta builds verify the same rule before native verification or packaging. Manual conflict resolution is still required before a conflicted upstream merge can run CI. The policy is documented in docs/blueprint-studio/README_POLICY.md; preserve it in future promotions. No runtime/editor changes or release are required for this branding update.


### Beta 8.3 authoring first pass

UMG theme Media / font / New pixel font opens an 8x8 clickable ASCII glyph grid with a starter alphabet, per-glyph reset/clear, and non-overwriting shared native BMFont/PNG export. Apply the returned shared path to the selected theme style; native Redux renders it. Existing font import remains available. This is new pixel-font authoring, not an outline/Unicode/kerning editor or a round-trip editor for existing fonts; advanced edits remain in native Cook. Digger is an editable smaller adaptation of the original Cook template: flat grid, dig, move, gems, blocked exit, push rocks, gravity and crush/restart; original Cook template remains intact. Beetles, rolling, timing, original artwork/audio and lossless source conversion are outstanding. Media / Audio gains eight editable game SFX presets inspired by native Sfx (not identical waveforms), using existing native mixer preview, ADSR, pitch sweep, effects, WAV/preset export and sample/stream graph tools. Noise must still be baked; multi-note jingles and exact Sfx graph conversion remain open. Added native font export, deterministic audio and Digger graph round-trip/run regression tests. Exact revision CI and native interaction/physical Xbox acceptance pending. No release triggered.


### Public product naming

Preserve the owner's README branding edits and consistently use the full product name Nexgen Redux in the public Studio README. Keep root and canonical copies identical, with a naming check in README verification. The original upstream README remains byte-for-byte untouched; technical identifiers and historical feature records remain intact. No runtime changes or release are required.


### Beta 8.5 native visual refresh — first implementation pass

Base: 4086d9d, including Beta 8.3 authoring and protected Nexgen Redux README. The shared native canvas chrome now uses a layered navy palette, brighter blue controls, coordinated panels and splitters. Graph categories use amber events, blue actions, rose flow, green data/pure nodes and violet camera sequence/curve nodes; saved custom colours retain precedence. Gradient headers, category borders, filled execution pins, a two-level grid, bounded wire halos, coordinated minimap/palette markers, branded shell, tab styling, inspector cards and focused-entry accents are rendered by the existing Canvas. Graph pin/layout coordinates, document format, hit-testing, runtime themes, trace colours and routing are retained. Project cards, native scene and widget panels, audio waveform frame, sequencer interpolation bands/playhead and Win32 debugger/tool colour treatment share the design language. This is a native styling and readability pass, not a complete workspace restructuring: universal cross-platform detachable windows, full inspector reorganization, complete UMG/Sequencer interaction redesign, richer hover/transition treatment and visual acceptance against the concept artwork remain outstanding. Existing test suite and exact revision native CI must pass before a numbered release; screenshot/user acceptance and original Xbox hardware testing are separate. No published tag changed.


### Beta 8.5 second visual pass

First visual refresh 7cb30e2 passed all five native jobs in run 46338639855 (document, workspace, runtime sanitizer, Windows x64 and macOS arm64). Reviewed actual 1920x1080 compact desktop evidence for graph and widget editor: the new palette is visible, but the title clipped and the property grid was dense. This pass adds measured brand text, beta indicator, graph zoom/node/link readouts, hover feedback for main controls and palette rows, a selected-node category/pin summary, and larger two-column UMG property cards at >=900 logical height. Rendering and property hit-testing use matching column counts; compact layouts retain existing geometry. Widget hierarchy selection and palette styling are improved, and project cards provide hover feedback. Added native X11 interaction coverage for the wide inspector. No new upstream commits at this review. Universal docking and comprehensive visual parity remain open. Exact revision tests pending.


### Beta 8.5 third visual pass — floating tools, cinematics, starter cards

Second pass 515fc28 passed every native verification job (run 46342334150); upstream comparison remains zero missing commits. The pre-existing Win32, Cocoa and X11 modeless panel backends already supported graph navigation, components, variables, node palette/inspector, content, UMG hierarchy/palette/details, scene outliner and reusable sequence keys. This pass appends four modeless tools: Scene Instance Details (location, rotation, size, name overrides), Actor Components (component selection), Actor Component Details (native property editing), and Widget Animation (existing/new keys, duration, playback and seeking). Group shortcuts in the floating panel manager open related tools. Existing saved panel bit positions remain intact. The manager is available by Ctrl+Shift+P and through the wide graph toolbar; X11 panels have a matching navy palette and blinking field cursor, Cocoa panels use dark appearance. The main scene/actor/UMG panels remain visible and mirror the modeless controls; true dock-anywhere rendering of every viewport/tab, removal of mirrored docked panels, cross-platform saved floating-window bounds and drag-tab detachment remain outstanding. This is expanded functional detachment, not universal docking completion.

Sequencer scales up on tall/wide displays with matching inverse input transform, previous/next key controls, track-label curve selection, selected-key count, and Apply & float key editor for reusable sequences. The floating asset editor also supports interpolation mode, deletion of noninitial keys and opening the full timeline; edits continue to use native validated document mutations. The full graphical timeline remains a modal canvas, not a separately rendered modeless timeline. All ten starter templates now show distinctive native illustrated thumbnails (not runtime screenshots), keeping existing project creation positions and permanent reference protections. Added native X11 regression for thumbnail capture and opening/resizing/closing Scene Instance Details; existing tests cover project serialization and panel manager. Exact revision build and interactive acceptance pending. No release triggered.


### Beta 8.5 third-pass dependency audit repair

Native run 46345217741 stopped at CheckSelfContained.cmake: the new X11 caret introduced chrono, which is not permitted in platform headers by the engine policy. Use the existing Platform::seconds() clock for both Linux modeless tools and the debugger; no new header or whitelist exception. Retain the blinking caret, dark styling and all third-pass features. Audit remains unchanged; native verification is required on the corrected revision before release.

### Beta 8.6 UMG interaction pass (development)

Based on published Beta 8.5. General undoable subtree deletion (root protected, reusable definitions preserved), hierarchy disclosure and runtime visibility eye controls, cursor-following drag cards and hierarchy hover highlighting, contextual Details filtering with parent-specific anchors/grid slots, fixed-aspect panel controls. Existing Canvas (Stack) coordinate editing and native resolution guides retained. Extra panel space is not fully reflowed. Drop-to-coordinate insertion, editor-only visibility/locking, arbitrary layout conversion, palette search, advanced animation easing/material authoring and full designer/graph redesign remain open. Exact native verification and visual acceptance required before release.

### Beta 8.6 widget graph ownership and workspace navigation

The first 8.6 native run 46384315773 passed document, Windows, macOS, runtime sanitizer and workspace jobs. New widget graphs carry optional stable widgetAsset metadata (runtime owner remains the screen module); existing callbacks are grouped by linked authored widget page and exclusive helper calls by call provenance. Shared and ambiguous helpers stay at project scope. The categorized navigator has Widgets / page folders; Graph from a designer chooses its own callback or creates an unbound entry function for a new widget; UMG returns to that exact asset. New functions authored in widget context inherit the authoring owner. Header title is clipped to its own row; redundant wide target label removed (resolution remains in preview and target selector). This is authoring ownership, not isolated runtime widget instances, access modifiers, lifecycle events or widget-local variables. Those require a native compiler/runtime migration, plus automatic migration/verification of existing projects. New candidate verification pending.

### Beta 8.6 widget access and scoped element references

Run 46386203347 passed document, runtime sanitizer, Windows and macOS; workspace failed at recoverable deletion after Graph now creates an unsaved widget function. The X11 regression saves and asserts the widget-owned graph before opening the project browser; the actual dirty-project deletion guard is unchanged. Added optional persisted widget-private access and graph call validation (legacy public default), toolbar toggle, and explicit instance-subtree designer-element lookup using a Widget handle and relative ID. The lookup uses existing native Widget bindings, not a global lookup; no generated catalogue/API changes. Added document serialization, access and compiler tests. Automatic designer-ID picker, per-instance typed fields, independent callback object, lifecycle dispatch, and public invocation across screen modules remain unfinished. Exact candidate verification pending.

### Beta 8.6 native widget instance locals and lifecycle

Run 46390615374 passed the new scoped-access tests but failed a hard-coded catalogue count (1673 vs 1674); updated exact count for the new nine native Widget API nodes as well (1683) and asserts their presence. Native Widget objects now own bounded typed local Int/Float/Bool/Text storage (32 names per instance, 64-character names, 256-character text, no cross-instance handle table or script-reference cycles). Instance-root lookup returns the nearest authored component boundary or the top-level JSON widget. Construct events queue after a successful page load; Destruct events queue on explicit subtree removal, never on a failed load or VM shutdown. Added runtime isolation/rollback and document lifecycle tests, regenerated native and legacy reference catalogues. Existing screen-method callback dispatch remains; one page containing several top-level items has several root handles. Dedicated widget variable declaration UI, per-widget VM classes, teardown lifecycle, and cross-module public dispatch remain open. Exact verification pending.

### Beta 8.6 widget variable manager

Corrected generated legacy fixture drift from the nine Widget API additions (run 46391511127). In a widget graph, the existing Variables dock and manager are now widget-specific: create, edit and delete persisted typed declarations, with default initialization per loaded instance. Drag Get/Set into the graph to create named native access nodes, automatically obtaining the instance from the callback's Widget argument when available. For helper functions the instance pin must be connected explicitly. A single top-level widget is required for declarations; old layouts without declarations are unchanged. Renaming/removing a referenced declaration is rejected rather than silently invalidating preset nodes. Native default parsing and round-trip tests added. Full independent script classes still require a separate callback receiver migration.

### Beta 8.6 independent widget script receivers (opt-in)

The widget variable manager exposes Script: Screen (legacy) / Independent. Enabling creates a dedicated generated AngelScript class per widget asset and a fresh native VM object per loaded instance. UI callbacks are bound to that object rather than the screen; stateful flow fields are instance-local. Legacy widgets retain the old callback receiver, including legacy nested component boundaries. Independent mode validates a single root and compatible graph nodes, rejects screen-state access, shared callback ambiguity and direct cross-instance calls, and emits no duplicate screen methods. The first mode supports native widget API, ordinary local functions, shared-library calls, typed instance state, lifecycle and supported flow nodes; cross-instance public method dispatch, timers and arbitrary legacy screen-variable migration remain unimplemented. Added native VM receiver isolation and compiler round-trip regression tests. Exact build/GUI/retail validation pending.

### Beta 8.6 Windows verification repair

Run 46393005478 passed document verification; Windows native build failed under MSVC C4456/C2220 because a widget-local type variable shadowed the enclosing WidgetKind in engine/ui/load.cpp. Renamed the local to localType throughout that block; no change to semantics or warning policy. Other jobs were cancelled, not confirmed successful for this revision. New verification required.

### Beta 8.6 three-stage CI and local iteration

Run 46393746333 document, macOS and sanitizer passed; Windows failed C4458/C2220 on addWidgetVariableNode's parameter named name; renamed to variableName. Quick workflow now runs strict cached per-source document compilation and generated checks on development pushes. Windows-only Development runs concurrently on source changes with cached MSVC/Ninja, focused runtime/platform tests and a development executable overlay; superseded development runs cancel by branch. Full Native Blueprint no longer triggers on beta development pushes, but retains release/manual/integration coverage, with parallel jobs and Linux compiler caches. Numbered Release still gates publication on exact-commit full verification and all platform packages; no release triggered. Local Build Studio.bat keeps a persistent build directory, modern CMake copies changed media only. Cold cache timing and new Windows Ninja path require verification. Workflow guide records scope and limitations.

### Beta 8.6 UMG layout and inspector iteration
The Windows development artifact for 32628f9 passed Quick and focused Windows runtime/document/platform tests and startup. Studio-authored palette items and explicit visibility/enabled edits opt into independent paint and layout state: hidden items retain slots, do not paint or receive hits; disabled items collapse. Untouched legacy native widgets keep original behavior (including capacity-driven HUDs). Native runtime regression covers sibling position and restoration. The designer uses more vertical palette entries, a hierarchy sized to the available height, depth-aligned expand controls, viewport-aware splitters and timeline resizing, right-side anchors/timeline/delete/report, labeled property rows, Boolean checkboxes, known-option selectors and split offset axes. Existing field editor remains for scalar/text/complex values; no new runtime render-transform or style features claimed. Exact Windows CI and interactive visual acceptance pending. No full release triggered.

### Beta 8.6 UMG free positioning and inline inspector
Previous f20364a passed Quick and Windows Development. Single-column scrollable palette, height-dependent hierarchy, explicit floating palette/hierarchy buttons and the existing native floating-panel manager for details/animation. Hierarchy drops at row edges reorder before/after, centers reparent into containers or after leaf rows, and automatically discard incompatible anchor/grid slot metadata on cross-container moves. Cycle, capacity and single-child safety rules remain. Persistent native render translation applies independently of flow layout in draw, hit and position calculations; canvas drags and keyboard nudges use it for any selected authored widget, including overflowing ordinary parents. Native scroll/scale clipping remains intentional. The inspector combines min/max size and XY render/offset fields and edits scalar/text entries in place (Enter or click to apply, Escape to cancel); complex fields retain the existing editor. Floating tools are mirrored native tools, not yet fully detachable graphical viewports or arbitrary dock-anywhere panels. Exact Windows verification and visual acceptance pending; no full release.

### Beta 8.6 UMG usability redesign — initial pass
Previous f30f558 passed Quick and Windows Development (46405333794 / 46405333847). Approved full roadmap is recorded in UMG_USABILITY_ROADMAP.md. Initial additions: live case-insensitive palette, hierarchy and property searches; search can reveal descendants of collapsed containers and match both property tabs; eight native resize handles with transactional size/translation and undo test; session-local hierarchy movement/resize locks; grid, snap and TV safe-area guides; hierarchy drag insertion feedback and edge autoscroll. Existing layout constraints still affect explicit size. Full docking, shared inspector, multi-selection and the remaining roadmap items are not completed. Native desktop test coordinates adjusted; exact Windows build and interactive acceptance pending. No full release triggered.

### Beta 8.6 UMG viewport and group manipulation
Previous 43946f3 passed Quick and Windows Development (46412794725 / 46412794306). Native designer adds cursor-centred scroll zoom (25–500% of Fit), middle-button pan, Fit reset, F focus on primary selection, Ctrl+click multi-select in preview and hierarchy, Alt+drag or empty-preview marquee selection, group move and arrow-key nudge (Shift = 8 px), six edge/center alignment and two spacing operations, and hierarchy expand/collapse all from the heading. Position updates across a group are transactional, reject duplicate/missing IDs without partial changes, and undo/redo together; selected descendants do not receive double translation when an unlocked ancestor is moved. Group resizing, group inspector edits, smart guides, rulers, true fullscreen, universal docking, styling and runtime additions remain open. Selection uses native axis-aligned bounds; locks are session-only. Exact Windows CI and visual acceptance pending.

### Post-Beta 8.6 Windows development: resize, guides and appearance
Numbered beta-8.6 remains pinned at 621c1b5 (Quick 46414352744 and Development 46414352648 passed); this pass stays on the development branch. Native group bounding-box handles apply proportional position/size changes in a single document transaction with rollback and undo/redo tests. Selected ancestor/descendant pairs are not double-resized; locked widgets are excluded as direct targets and native flow constraints can still reflow descendants. Smart movement snaps to visible authored widget edges/centers and target canvas edges/centers within six preview pixels, with on-canvas guides; toolbar cycles Smart, 8-pixel grid, Off. Independent palette/hierarchy divider persists in layout; direct Details Float/Dock toggles native tool window, but the docked counterpart remains mirrored and rendered viewport detachment/drag-anywhere docking is not implemented. Shared field renderer used by UMG scalar/paired and Sequencer fields, with axis colors and caret. New Appearance inspector tab creates a linked theme if absent and edits the selected widget's shared native style with six interaction states, RGBA picker, native look/layout metrics and font/image asset picker. Shared style edits affect matching widgets; creating/linking a theme uses separate undo steps. Advanced per-widget style isolation, gradients, full inspector input migration and universal docking remain open. Exact Windows verification and interactive testing pending.

### Beta 8.6 CI correction (development)
Development 46520470835 failed MSVC C4457/C2220 at group-resize x/y locals. Renamed both and removed obsolete single-resize state, including the unused drag anchor that blocked macOS release 46519517550. Project-browser palette-to-root drag test updated for the searchable palette, retaining actual insertion and saved-column checks. Quick 46520470755 passed. Exact revision pending CI; no verification gates bypassed.

### Windows development CI follow-up
Run 46522998110 failed MSVC C4456/C2220 in Appearance inspector: local count shadowed hierarchy row count. Renamed to appearancePropertyCount; surrounding declarations checked. Quick 46522998392 passed. Numbered release branch unchanged; exact new revision pending CI.

### Beta 8.6 release integration and verification
Release 46519517550: branch/README, native document/runtime sanitizer, native Windows, native X11/compact authoring and most platform packages passed; macOS Intel failed Clang unused-private-field for obsolete m_widgetDragAnchor, and project-browser GUI test dragged from a stale pre-search palette coordinate. Corrected actual palette-to-Page Root drag and retained/strengthened native insertion and saved-column assertions. Cancelled macOS ARM64 jobs must finish on retry. The original release candidate was isolated from newer appearance/group-resize changes. No verification gate weakened. Exact revision pending CI.
Release retry 46522766958 passed all executed checks, including native macOS ARM64, Linux GUI/workspace, sanitizers, Windows and original Xbox packages. Desktop macOS ARM64 and Cook macOS ARM64 jobs were cancelled before runner assignment; no build failure log exists. Both remain mandatory in the next release attempt. Development f262524 passed Quick 46525413057 and Windows Development 46525413204; integrated its complete tree and the numbered branch fixes in a two-parent merge. Included: smart movement guides, group resize transactions, shared UMG/Sequencer field rendering, shared-style Appearance editor, persistent palette/hierarchy divider and existing native floating tool controls. Universal docking remains partial; no claim of detachable graphical viewports, arbitrary docking, complete inspector migration, or isolated widget style overrides. Upstream head remains 9ba9ca2, already included. Full exact-commit verification and publication pending.

### Post-8.6 UMG panel aspect and detach correction
User screenshots show horizontal stretching of palette/hierarchy glyphs and controls when changing panel width. Corrected UMG chrome text, entry carets, widget icons and lock/visibility icons to retain their aspect independently of the geometry width; timeline labels also retain their height. Panel geometry and hit mapping still use the existing responsive coordinate system. Palette/Hierarchy Float/Dock buttons are labelled, independently open the native modeless tool windows, hide the corresponding docked list in wide layout and give the remaining list the vertical space. Search focus no longer swallows the first click on another designer control. Floating native lists are not full fidelity copies of rendered editor panels; in-client arbitrary tab docking, cross-window widget dragging and native rendered viewport detachment remain open. Beta 8.6 b94a7ca full release passed; this correction stays in Windows development. Added X11 direct detachment regression (not executed in Windows development). Exact Windows build and user interaction acceptance pending.

### Beta 8.6.1 release candidate
Beta 8.6 b94a7ca passed full Release 46531317352 and was published. Development 75678fe passed Quick 46536467077 and Windows Development 46536467037. Beta 8.6.1 preserves the published release tree and integrates the panel aspect/detachment correction and its new X11 regression. Full exact-commit release verification and interactive Windows acceptance remain required. No universal docking or detached rendered viewport completion is claimed.

### Scene transform overhaul (development)
Scene viewport Move uses colored arrowheads; Rotate uses projected axis rings with ring hit testing and signed angular tracking (edge-on tangent fallback); Scale retains square handles. Existing linked instances preview their actual private World transform during drag, commit once on release, cancel/rebuild on Escape or invalid release, and retain root offsets. Grid steps off/0.1/1/5, rotation off/5/15/45 degrees, scale off/0.1/0.25/0.5, optional nearby actor-pivot axis alignment with guide. Snap settings are session-only; actor snapping aligns pivots rather than mesh bounds, and arbitrary saved native scene context remains read-only here. Windows compilation and live desktop verification required.
Development verification: retained the historical 1-unit default placement grid; targeted X11 project-browser regression checks that the private scene world transforms while LMB is held, saved placement changes after release, and captures each gizmo mode. Dedicated scene GUI workflow runs alongside Quick and Windows Development for beta-8.7-development. Exact run results pending.

### Beta 8.7 scene navigation and instance inspector
Previous 1c19fe4 passed Quick 46600281845, Windows Development 46600281895 and native Scene GUI 46600281945. Perspective scene gizmos now integrate incremental pointer deltas with bounded speed-sensitive gain and no mandatory quantization; Shift temporarily applies the selected per-mode increment (defaults 1 unit, 15 degrees, 0.25 scale). Free plane dragging tracks the pointer directly; legacy compact plan placement keeps its historic grid. WASD translates the scene camera relative to heading, Shift accelerates camera navigation, RMB yaw direction is reversed with pitch unchanged, and Space frames the selected linked instance. The scene instance inspector uses the shared UMG field renderer for visible location/rotation/scale axes, per-row resets, class and instance identity and direct class/graph actions. Inline edits preserve the other axes and respect wired values; inherited rotation/scale reset to class defaults. Component editor also uses the shared renderer and reversed yaw but retains its existing modal editing and gizmo behavior. Added native GUI regression for WASD, Space and independent X entry; exact revision verification pending. Arbitrary native scene entity editing and mesh snapping remain open.
