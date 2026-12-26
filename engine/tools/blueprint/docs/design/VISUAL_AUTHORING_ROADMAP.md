# Native visual authoring after Beta 1

Both features are product requirements, not shipped Beta 1 capabilities. Development starts from the verified Beta 1 commit and leaves the published tag and release unchanged.

## 1. Native UI Designer (UMG-style)

Use Redux's existing widget, theme, Canvas and input runtime. The legacy browser UI Designer is a useful specification, not the implementation shipped to desktop users.

- Native palette, hierarchy, widget selection, drag/drop/reparent/reorder, inspector, undo/redo, import/export existing native JSON layouts and themes.
- Actual Redux renderer preview; current container layouts plus anchored/free-position HUD layout where necessary, safe area, 4:3 and 16:9 preview at target resolutions. Do not pretend an editor-only layout feature works in the runtime.
- Text, images, buttons, progress bars, sliders, toggles, fields, tabs, lists, custom drawing, themes, styles and focus/controller navigation.
- Typed widget references, click/change/focus/done/draw/list-row Blueprint event functions, event-driven value updates, reusable widget layouts, animation timeline.
- Save/reopen, recovery, dependency checking, project-local/shared assets and standard Redux export. Preserve imported data or explicitly diagnose unsupported fields; never silently discard them.
- No browser or Node runtime dependency for native editor or games.

### Acceptance
From a blank native project, visually build a main menu (Play, Settings), a settings panel and a HUD (health/ammo). Connect button events and live health/ammo variables without handwritten scripts. Play with the native renderer; verify mouse/controller interaction, focus, animation and aspect ratio changes. Save/reopen and export; import existing native UI JSON and verify semantics. Include document/runtime and real desktop input regression tests. Verify console builds and report real hardware tests separately.

## 2. Blueprint Classes (reusable actors)

Use Redux's existing World/Space/Entity/Behaviour lifetime, scene editor and native assets. Native 2D prefabs support children and behaviours; 3D Space loading has entity/behaviour support but does not provide the full class authoring and instance workflow.

- Project content library: searchable/folder-organized reusable actor definitions, stable IDs, thumbnails, create/duplicate/rename, create from scene selection and dependency diagnostics.
- Actor/component editor: root, child hierarchy, transforms, models/sprites, materials, collision/physics, animation, audio, attached Behaviour graphs, exposed typed properties and optional camera rig. Explicit player ownership and camera activation rather than arbitrary camera selection.
- Drag actor assets from library into native scene viewport; placement preview, transform editing, duplication, selection and undo/redo. Native scene instances reference definitions rather than flattening unrelated copies in authoring files.
- Class edits update linked instances except explicit per-instance overrides. Reset overrides, detach/unpack, stable instance IDs, independent runtime state, correct parenting and destruction. Detect cyclic nesting and bound expansion.
- Runtime Spawn Blueprint Class operation and references, standard Redux scene/runtime export, project-local/shared dependency resolution; reuse native prefabs where appropriate and extend 3D runtime only where required.
- Preserve existing scene files and assets. Save/reopen/recovery, portable export/import and missing-reference diagnostics. No separate game runtime.

### Acceptance
Starting blank, create BP_Player with model, collision, movement, animation and follow camera visually. Drag it into two distinct scenes; run and control the player and camera. Add two BP_Enemy instances; verify independent runtime state and property overrides. Change the class once, verify linked instances update and overrides survive save/reopen. Spawn and destroy instances from graphs. Export and run using Redux runtime. Test malformed/missing assets, reference cycles, nested hierarchy limits, actual desktop drag/drop and cross-platform builds. Assess 64 MB original Xbox resource budget and verify hardware separately.

## Implementation sequence

1. Shared project asset identity, reference/dependency validation and native authoring integration. Keep actor and widget asset kinds distinct; use the same library infrastructure where appropriate.
2. Native UI layout editing and preview, then event binding, live properties and reusable widget assets.
3. Actor definition/hierarchy editing and persistent scene placement, then overrides, runtime spawn and camera/animation integration.
4. End-to-end blank-project authoring tests combining both: player actor + enemy instances + HUD + pause/settings menu across two scenes.

Build in coherent vertical slices, testing actual save, play and export behavior at each stage. Keep existing Beta 1 regression coverage and release gates. No new beta tag until all intended release checks pass.

## Existing reference code

- `engine/ui/`, `engine/canvas/`
- `engine/tools/blueprint/ui_design.js`, `ui_design_editor.js`, `test_ui_design.js`
- `engine/scene/prefab.cpp`, `space_load.cpp`, `world.h`, `space.h`
- `engine/tools/blueprint/native_document.*`, `native_compile.cpp`, `native_assets.*`
- `engine/app/blueprint_workspace.*` and the original Redux scene editor

## First implementation slice

Native v2 project documents now persist bounded actor/widget library definitions with stable IDs, exact native JSON source strings, typed kinds and explicit dependency references. Loading and atomic replacement reject missing, duplicate, cyclic and over-deep dependencies; graph/document undo and redo retain the library. This is authoring metadata only: no actor placement, rendering, UI event integration or runtime export is claimed yet. The native document test suite exercises round trips, rollback and invalid references. The visual-authoring branch runs focused native verification without publishing a beta. GitHub artifact actions move to their Node 24 versions; legacy JS test removal is a separate migration, not a test skip.

## Content Browser first interactive slice

The native Assets window now has a Content tab. Create a project-wide actor starter or widget page, rename or remove definitions, add flat label/button/progress/toggle widgets with unique IDs, and copy a native page snapshot to a selected screen. Copy refuses to overwrite differing files; add Ui::load/Ui::draw nodes manually. Ctrl+Z/Y undo/redo document edits, and Ctrl+S saves the project. Existing media import and native Scene editor are unchanged. This is a structural palette, not a native-rendered UMG canvas or linked actor placement; the actor starter is only a native scene JSON definition. The real X11 test authors both assets and checks their saved source and published page. Snapshot files are separate from document undo; linked instances and stable non-recycled identities across deletions are required before scene placement.

## Linked UI page slice

The Content Browser Link to screen command adds a visible Load linked widget page node and a standard native UI draw call with Canvas connected. On Enter and Draw must be complete simple execution chains; existing branches or conflicting page loads are refused without editing. The current page JSON is compiled into an inline native Ui::loadPage call using the existing widget parser/builder, so preview/export no longer requires copying a snapshot. The old Copy JSON operation remains explicit. The runtime rolls back widgets added by an invalid page. One linked standalone page per screen is supported by the convenience command; event authoring, nested library dependencies and free-position layout remain future work. IDs allocated by the project advance a persisted high-water mark, including across deletion and save/reopen. Added native document/compiler/runtime and X11 authoring regressions.

## Upstream integration

Merged upstream through `ceeb83b4873806308f17fdd0c5ac5e8edc8bf786` with both histories and upstream submodule pins. The integration branch regenerates the script-reference catalogue and existing fixtures with their original generators, adds the new Playlist and WebSocket handle types, then verifies the exact generated revision. The working visual-authoring branch and Beta 1 tag are unchanged until verification. Do not confuse a source merge with a verified platform release.

## Native upstream API usability audit

The regenerated reference catalogue grew from 804 to 865 API nodes (61 net), but methods alone did not provide a usable workflow. Added native Playlist/WebSocket factory nodes, typed persistent field/global and local reference support for Playlist, WebSocket and Widget, matching array-object-to-array-handle connections for animation blend APIs, an explicit null Entity pin and native document migration for older join/hinge node IDs. Compiler and actual AngelScript binding regressions verify these changes. This is still not a blanket guarantee of every script API: delegate-driven APIs, runtime feature differences by GPU/platform, editor-specific animation authoring and actual device verification need separate work. 

## Upstream reverse-import coverage

Native import recognizes Playlist/WebSocket constructor expressions, explicit handle declarations and reassignment for the supported reference types, null references, and safe array-object borrowing for matching API handle parameters. Function signatures accept supported handles. Import remains transactional and rejects missing @, incompatible types, ambiguous overloads and unsupported expressions. Added document round-trip/negative cases and an actual native playlist execution regression (no external connection is executed). General delegate expressions and arbitrary AngelScript are not yet supported.

## First linked actor placement slice

The Content Browser can edit the starter primitive (box, sphere, capsule, plane) and insert a Spawn linked actor node into a screen's simple On Enter chain. The node compiles the current single-root native entity JSON into Space::make(Json(...), position), with a typed Entity result. Multiple placements across screens share the definition and have independent runtime entities/XYZ offsets. Deleting linked assets is rejected. An empty Draw graph receives the native Space renderer; nonempty Draw graphs are not silently reordered. Tests cover definition edits, multiple screens, serialization, undo and actual runtime entity coordinates. This is not viewport drag-and-drop, nested components, per-property overrides, camera configuration or full actor class support yet. Multi-root/dependency-bearing definitions are explicitly refused rather than flattened. 

## Actor component hierarchy slice

The native Content Browser supports selecting parent-first components, adding a child at local (0,1.5,0), editing its primitive shape and spawning linked instances. Native Space::makeActor delegates each component to Space::make and uses World parenting; malformed parent order, more than 32 components, depth beyond eight, or child terrain-relative placement are rejected. A failed component schedules the partially created hierarchy for destruction. Runtime tests assert parent relationships, local position and recursive destruction. Full transform editing, component removal/reparenting, arbitrary property overrides, component-specific Behaviour authoring and viewport drag/drop remain outstanding. The internal script binding is not added to the reference-generated catalogue; the supported authoring interface is Spawn linked actor. 

## Actor component inspector

The Content Browser exposes name, local XYZ position, Euler rotation and size, native model path, and shared Blueprint Behaviour assignment for each selected component. Model paths are validated for portable syntax, not automatically located or copied; native asset loading reports missing resources. A model replaces the primitive shape. Shared Behaviour references are checked against the actual screen/module at compile and placement; deleting referenced Behaviours is refused. Tests verify edited definitions, undo/redo and distinct runtime Behaviour objects for two actor instances. Property overrides beyond placement offsets, collision/animation-specific inspectors, cameras, asset picker and viewport drag/drop are still pending.

## Physics and per-instance root properties

Component inspector now edits one box/sphere/capsule collider, mass, friction, bounce, gravity and startup looping animation by clip name. Native physics dimensions are validated; collision none removes the existing native shape collider. Model clearing clears startup animation. Spawn linked actor has optional constant instanceName, rotationOverride and sizeOverride strings: empty/unset inherits, explicit values replace only the root property in that instance's generated JSON. Existing projects retain node IDs and defaults. Overrides are saved with the graph and resetting them uses normal clear-input/undo operations. Tests cover inheritance, validation, serialization and native physics/instance state. General per-component overrides, dynamic input values for these overrides, animation-state authoring, visual asset picking and viewport placement are not implemented by this slice.

## Native plan-view placement

The Content Browser actor tab offers a top-down X/Z plan with one-metre snapping and a live drag marker. Drag an actor from the existing library to place a linked On Enter spawn; drag an existing marker to change its constant position while preserving Y. Release outside cancels, Escape cancels, undo/redo uses normal graph history. It deliberately shows only constant linked On Enter placements in the selected screen, within a fixed grid; it does not show arbitrary native scene entities or runtime-generated objects. Existing native 3D scene editor remains unchanged. Added real X11 drag-and-move regression and fixed MSVC warnings discovered in component inspector verification. Full 3D viewport integration remains outstanding.

## Native UI Designer first canvas

Content Browser widget definitions now have a separate designer with a hierarchy, an expanded native widget/container palette, sibling reordering, a property inspector and 16:9/4:3 preview. Preview draws through a separate native Ui instance with the actual layout and styles; design-only loading suppresses gameplay delegates and input processing. Native page JSON is still the source of truth, and undo/redo applies to edits. Supports nested row/column/grid/stack/scroll containers; imported widgets lacking unique IDs are visible but cannot be selected reliably. JSON is reserialized by the native parser when edited (comments/formatting are not preserved). Event authoring, direct drag/reparent, theme editing, visual anchors/free positioning and animation timeline remain outstanding. Tests cover nested native runtime widgets and disabled design-only event binding.

## Widget event graphs

The designer Events tab creates or opens typed native screen function graphs for click, change, focus, done, draw and makeRow; entry pins carry Widget@, plus Canvas@ or row index where required. The linked page stores the actual emitted method name; linking a page to another screen creates compatible empty handler graphs for that screen without sharing runtime state. Unbinding preserves existing graph logic. Referenced functions cannot be removed, renamed, converted to macros or incompatibly retyped. Runtime load and compilation validate callback signatures; design preview still does not bind callbacks. Tests exercise a real controller Accept click and cross-screen graph persistence. The convenience command requires a linked page and does not automatically map arbitrary imported handler names or implement general delegates. 

## Widget hierarchy drag

Drag a uniquely identified widget onto a container or Page Root to reparent it. Cycles, noncontainers, full containers and depth violations are rejected transactionally. The preview uses the same native layout immediately after edits. Undo/redo and document round-trip tests cover reparenting. Direct free-position dragging, responsive anchors and theme/animation editing are outstanding.

## Responsive stack anchors

Native Stack children support one of nine anchors and signed XY design-unit offsets, respecting parent padding and available size. A growing Stack supports responsive screen-relative HUD positioning. Unanchored layouts are unchanged. The designer provides anchor presets and offset entry; reparenting anchored children outside Stack is refused. Tests cover persistence, reset, undo and runtime layout at 1280x720 and 960x720. Direct free-position dragging on the preview, stretch anchors, theme and animation authoring remain outstanding.

## Direct preview positioning

Click a visible widget in the native preview to select it. Drag Stack children to change signed anchor offsets; existing anchors stay intact, ordinary Stack children convert to top-left anchoring without resetting their authored visual position. A translucent guide shows the target during the drag; release within the preview commits one undoable edit, while release outside or Escape cancels. Layout coordinates come from the actual native tree. This is a bounds-based editor hit test (not arbitrary rotated or animated visual geometry); flow-layout widgets remain selectable but must be reparented to Stack before free placement. Tests cover atomic positioning, undo/redo, invalid targets and no-op commits.

## Reusable native themes

Themes are project assets with native theme JSON; a UI page can reference one theme, loaded before its page by the compiler and in the actual native preview. The Content Browser supports editing named style colors (#RRGGBB/#RRGGBBAA), radius, border, scale, shadow, padding, size, gap and transition duration, including native interaction-state overrides. Reference deletion protection and undo/redo use the existing asset model. Standalone page snapshots still contain only page JSON; linked output embeds the theme. Tests cover source generation and real runtime style values. This first editor uses text/number input and the normal preview, not a color picker or forced-state visual comparison. Theme font/image/sound asset picking, timeline animation and reusable widget composition remain outstanding.


The theme editor now exposes minimum width/height, nine-slice size and text alignment, and only displays appearance overrides for non-normal interaction states. Document and runtime regression cases cover the extra style values and reject state-specific layout changes.


## Linked widget composition

Add a component from the native widget palette using its reusable asset ID. References expand through the existing document/compiler into native column wrappers; repeated and nested instances receive namespaced IDs. The preview selects the outer instance and supports unlinking it without deleting the original. Cycles, depth and expansion limits are checked; referenced assets cannot be deleted. The owning page's theme applies to all nested widgets. Nested callback methods use the consuming screen's functions and may require relinking the containing page after changes. Per-instance override editors and a dropdown component picker are not yet implemented.


## Actor camera components

Create an invisible camera child with a local position, rotation and vertical FOV (5–150 degrees). Linked actor spawning activates the last camera in the successfully constructed hierarchy; subsequent native frames follow the parent's position and orientation. An explicit Space::camera call relinquishes that automatic follow. The camera uses the native Space view and does not add a mesh or collider. Multi-camera selection and camera blending are not yet exposed as editor commands.

### Widget keyframe timelines
Native widget pages support duration, loop and linear keyframe tracks for translation X/Y, scale, opacity and rotation. The designer has a track selector, scrubber, play/pause, set/delete key and rewind. Runtime starts tracks automatically; selection uses translated layout bounds, not transformed polygon hit testing. Named clips, easing curves and graph-triggered playback are follow-up work.

### Native 3D actor placement viewport
The content library placement plan can switch to a native Space renderer, with an isolated render-only World of constant linked actors and component hierarchies. Orbit and zoom the editor camera, adjust the placement plane height, drag from the library or projected instance handles, and snap XYZ placements via native camera rays. Game scripts, audio, and actor cameras are not run in the preview. Procedural or wired placements are not enumerated; collision-surface snapping and transform gizmos remain future enhancements.


## Beta 8.5 visual target

See [Studio visual design](STUDIO_VISUAL_DESIGN.md). The README illustrations are prospective concepts, not screenshots. Preserve real node semantics, target constraints and existing editor interaction tests while improving the native presentation.

### Scene transform development
Use mode-specific arrows/rings/scale handles, live isolated native preview and one undoable document commit, independently selectable move/rotation/scale increments and actor-pivot alignment with on-screen feedback. Mesh surface/edge/vertex snapping and editable arbitrary native scene context remain open. Verify drag, cancellation, undo and persistence before claiming completion.

Scene navigation follow-up: fine accelerated axis dragging with temporary Shift increments, camera-relative WASD, reversed horizontal orbit, Space frame and live XYZ instance inspector with reset and class/graph access. Verify on native Windows and X11; component-level inspector parity and arbitrary native entity editing remain outstanding.

Free-flight and menu follow-up: view-directed vertical camera travel, movement-wheel speed, optional native procedural editor sky, shared menu bar and persistent editor preferences. Optional screen-local sky image replaces the procedural dome in the isolated preview. Runtime/dynamic sky authoring and importing scripted sky settings remain separate follow-ups.

## Scene editor expansion priorities (proposed)
Reference: [Level Editor interface documentation](https://dev.epicgames.com/documentation/unreal-engine/level-editor-in-unreal-engine). Adapt its organization to Nexgen Redux rather than importing its engine-specific systems. Preserve existing scene, widget and graph workflows and feature-register guarantees.

| Priority | Area | Proposed Studio capability |
| --- | --- | --- |
| P1 | Outliner and layers | Nested actor folders, search/filter, hide/lock/isolate, layer membership, multi-select, group operations, duplicate/delete, and persistent editor organization. Distinguish grouping from real transform parenting. |
| P1 | Details | Searchable collapsible property groups; component and material access; render, collision, physics, light and camera properties supported by the actual actor class; multi-selection mixed values; per-property reset; preserve wired graph values. |
| P1 | Viewports | Perspective and true top/front/side orthographic views, optional four-view layout, maximize active view, view bookmarks, world/local axes, translation plane handles, uniform scaling, mesh surface/vertex snapping and grid controls. |
| P1 | Content and placement | Categorized searchable actor palette, thumbnails, drag/drop assets, lights, cameras, player starts, triggers, prefabs and primitives; browse to source asset and reusable class. |
| P2 | Docking and navigation | Named scene/asset tabs, detachable viewports, independent panels with close/reopen through Window, saved layout presets. Complete outstanding docking work instead of duplicating panels. |
| P2 | View modes and diagnostics | Lit/unlit/wireframe/collision overlays, editor-only selection outlines, output log, searchable command palette, undo history and target-specific geometry/texture/entity budget warnings. |
| P2 | Native scene editing | Edit authored native entities as well as linked instances; preserve unknown source properties and graph references, support undo and round-trip native saves. |
| P3 | Specialized modes | Select, terrain/sculpt, foliage/instanced placement, geometry/brush, material/vertex paint and animation tools, only where engine support exists. Keep advanced modeling and destruction optional until the runtime has appropriate support. |

Editor folders, visibility, locks, bookmarks and layout preferences must not change exported runtime behavior by accident. New asset types and component properties need real native engine support and target validation, especially original Xbox. Dynamic sky/weather remains a separate future system. Test persistence, undo, selection, resizing and native round-trip on representative Redux demos before claiming parity.

### Scene expansion implementation pass
Implemented first-pass Outliner hierarchy, editor-only persistent folder/hidden/locked/collapsed state, isolation and safe batch duplicate/delete; shared class property inspector with explicit class/instance separation; perspective/top/front/right native orthographic modes; searchable icon-based placement categories and native point light/camera/trigger presets. Remaining P1 gaps: multi-instance property edits and transforms, drag/drop folder reorganization, layers and true transform parenting, collapsible detail groups, material asset assignment, actual rendered thumbnails, player start/prefab tooling beyond reusable classes, four-view layout and advanced snapping. Full arbitrary native scene edit support remains separate. Exact CI pending.


### Beta 8.7 scene editor — four views and group edits (development)
Four simultaneous native views use the same isolated scene world; click a pane to activate it, then edit or navigate. The viewport menu switches back to single view. Group instance axis fields preserve untouched axes, show mixed values and reset/commit in one validated undo transaction. Gizmo drags preview and commit relative translation, per-actor Euler increments and per-actor proportional scale around individual pivots (not shared-pivot rotation). Locked, hidden or wired actors block group gizmo edits. Outliner actor drag assigns the selected set to an existing folder, or blank list space for root; existing folder path editor remains. Instance transform section collapses. Class Details exposes actual runtime tint, shine, glow, two-sided and shadow properties, including inherited overrides. Independent layer membership, class group disclosures, shared pivot, local-axis gizmos, surface/vertex snapping, rendered asset thumbnails, and texture assignment remain outstanding. Four views share orthographic pan/zoom; first click activates a pane, drag placement targets the active pane. Exact Windows, Quick and Scene GUI verification pending; no release.


### Beta 8.7 scene editor — layers, property disclosures and snapping
Fixed Quick 46642701453 strict misleading-indentation warning in RGBA parser. Independent persistent editor-only layer assignments are exposed through the Outliner Layers/Folders switch; each actor has one layer path and a separate folder path, with the same drag/drop and assignment UI. Class property groups are collapsible and searchable (search reveals matches). Material controls now include native skin texture path. Viewport menu adds world/local axes, continuous or Shift-only increment snapping, and optional geometric surface-pivot snapping (actual mesh intersections, selected actor hierarchies excluded; falls back to placement plane). Local move and scale handles follow primary orientation, local rotation composes native quaternions; each selected actor rotates about its own pivot. No vertex/edge or mesh-bounds contact offset, no independent layer visibility/lock, no actual rendered asset thumbnails yet. Exact verification pending, no release.


### Beta 8.7 scene content thumbnails
Reused the existing isolated graph Content Browser thumbnail cache and real native World/Ui rendering in the integrated Scene Content Browser. Up to six visible actor/widget assets receive bounded cached previews; unsupported or failed assets retain an icon. No project gameplay callbacks, physics, or audio execute in thumbnails. Material changes invalidate the cached document revision. Enlarging the scene content panel enlarges previews. Added X11 four-view and independent folder/layer persistence regression and captures. Exact Windows/Quick/Scene GUI verification pending; no numbered release. Remaining gaps: cached static image export, independent orthographic camera settings, layer-wide visibility/lock and multiple memberships, shared group pivot, vertex/edge and bounds-aware snapping, material asset graphs and visual texture picker.


### Beta 8.7 scene editor — independent cameras, shared pivot and layer controls
Previous 0e1d7a0 passed Quick 46643467312, Windows Development 46643468397 and Scene GUI 46643467483. Each projection now retains its own camera pose/pan/zoom when switching or drawing simultaneous views, stored with the open scene tab during the session. Rotation/scale gizmos use the selected instance centroid by default, with Individual pivot toggle; world/local rotation composes a shared quaternion and moves each actor around the centroid. Group scaling transforms offsets in the primary orientation for local mode; individual scale factors are applied to each authored root (no shear support). Position and orientation/size commit atomically in one history operation, with invalid edit rollback tests. Layer eye/lock controls affect descendants without changing per-actor flags; persistent layer state lives in editor-only organization JSON. Camera state is not yet persisted across application restarts. Exact verification pending; material picker and mesh snapping follow.


### Beta 8.7 geometric snapping
The viewport snap menu cycles Off / Surface / Vertex / Edge / Bounds. The native raycast exposes the nearest hit triangle, including posed model geometry; vertex/edge snapping chooses the nearest eligible hit-triangle feature within 18 screen pixels and otherwise falls back to surface. Bounds mode offsets an existing dragged selection using its rendered world-space AABB support against the hit plane; new asset drops remain pivot-based, and triangle edges may include triangulation diagonals. No physics/runtime collision behavior is changed. Exact verification pending.


### Beta 8.7 visual material controls
Class tint uses the native HSV/brightness/alpha color picker; skin has a scrollable six-thumbnail chooser for imported screen-local textures with Default, manual path, Apply and Cancel. The native asset cache retains preview textures only while the chooser is open. Material authoring remains native component appearance properties, not a separate shader-graph/material asset system. Exact verification pending.


### Beta 8.7 scene refinement verification coverage
Added native geometry regression for a scaled and rotated box's world bounds and actual nearest ray-hit triangle, plus X11 layer header hide/lock persistence and restoration assertions that leave runtime graph bytes unchanged. The atomic multi-property undo/rollback test covers shared pivot commits. Quick passed on 86ff1e2, 97223da and 2bdd995; complete exact-revision Windows and Scene GUI verification remains pending. Independent camera state remains tab-session scoped; layer membership is one path per actor; bounds snap is conservative AABB contact for existing dragged actors, not new placement or exact mesh-to-mesh contact.


### Beta 8.7 release hold — fifteen usability requirements (2026-12-02)
Release is explicitly blocked until all 15 requested changes are implemented and verified; do not tag or start numbered release. Baseline f5f47eb passed Quick 46646956322, Windows Development 46646956304 and Scene GUI 46646956262. Development implementation: (1) mesh click selects only; gizmo handles transform; (2) compact File/Edit/Window/Tools/Help bar; (4) E cycles move/rotate/scale; (5) modeless native Editor Settings under Edit, exact editable values and immediate application; (6) fixed world-origin grid, plane height moved to Settings; (7) disabled undo/redo menu rows; (8) toggle eye-centred look and dolly zoom; (9) restore originating Scene/UMG tab after preview, shared Play test control; (10) removed overlapping actor-tab title; (11) File Save/Save as, explicit force-save with external-change guard, configurable recovery interval and optional named-project autosave; (12) shared styled visual toolbar; (13) Focus Actor; (14) opaque visual toolbar hides graph undo/redo; (15) Edit order Undo, Redo, Graph commands. (3) Windows console suppression requires separate launcher change. Exact verification pending; no release. Settings are live on Apply, not every invalid partial keystroke. Save as opens the existing graph-side copy dialog.


### Beta 8.7 release hold — console and verification adjustments
(3) Dedicated Windows Studio uses GUI subsystem (no automatic console or taskbar entry); --cmd attaches or allocates a diagnostic console and preserves redirected output. Redux itself is unchanged. Desktop tests now target compact menu positions and Ctrl+S, and the scene GUI regression exercises actor-body drag safety, E cycles, and real native modeless Settings with exact live FOV and sky changes. Prior Quick 46650771891 passed; latest full native and X11 checks required. No release.


CI correction: Quick 46651154070 rejected the Windows header in app/main.cpp under CheckSelfContained.cmake. Moved WinMain, console attachment and Windows headers into platform/win32/studio_entry.cpp (only Studio's Windows target compiles it); no audit exception. Also removed duplicate Save in Actor Viewport. Verification pending; release remains blocked.


### Beta 8.7 usability follow-up
Polished Scene-local controls using the shared border/hover style; added distinct Link/New icons and actual GUI Play → Escape return assertions for both visual tabs. Save as preserves its originating visual tab after a successful copy, while retaining the existing named-project external-change safeguard. No release. Exact workflow verification remains mandatory.


Compatibility follow-up: actor-body selection never moves an actor, but surface/vertex/edge/bounds snapping remains usable during a translation-gizmo drag. The snap target is projected onto the chosen world/local axis, so it cannot move along an unintended axis. Save As cancellation by Escape or Cancel also restores the originating Scene/UMG tab. No release; final native/GUI verification still required.
