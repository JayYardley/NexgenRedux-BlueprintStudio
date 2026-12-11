# Studio appearance and starter project refresh

## Scope

User requested a substantial visual and workflow pass, stronger themes, and polished default New project templates authored entirely through nodes. Development starts from `00beb492889ccc2f255f79203f666138402653dc`, which contains published Beta 9 plus its verification record. Work continues on `blueprint/beta-9.1-development`.

The [feature register](FEATURE_REGISTER.md), [development workflow](DEVELOPMENT_WORKFLOW.md), [visual authoring roadmap](VISUAL_AUTHORING_ROADMAP.md), and [permanent reference library](REDUX_REFERENCE_LIBRARY.md) remain the historical requirements. Upstream comparison at the start found zero incoming commits through `94f73986cd9d7322c7d190369d3600471458d670`.

## Editor appearance

The five existing theme identities and appearance profile format remain compatible. Dark uses charcoal surfaces and restrained blue accents; Light uses pale surfaces and dark ink; Neutral grey uses graphite; Xbox green uses near-neutral dark surfaces with green emphasis; High contrast retains strong boundaries and focus cues.

Shared hover, grid, success, warning and error colours now follow the theme. Graph nodes use quieter bodies, tinted headers and a narrow category stripe. Fields, caret text, dropdowns, workspace tabs, inspector sections and older Canvas dialogs use the same surface palette. Secondary text on selected starter cards is adjusted against the actual selected surface. Existing graph accessibility palettes, pin shapes, custom accents and wire widths remain available.

Detached Settings, inspectors and debugger views receive the same data-only packed-RGB palette. Windows paints native fields, buttons, settings rows, list selection and supported title-bar colours from that palette; X11 releases and reallocates its colours only when the palette changes; Cocoa switches Aqua/DarkAqua and updates its existing fields, table and window surfaces. A palette-only update repaints without replacing the panel's selection, search filter or unapplied edit. Native window geometry and commands are unchanged. Platform-specific runtime evidence is listed below.

Dense Scene views use small actor markers and show names for the primary selection or hovered actor. This keeps authored scenery visible while retaining the existing picking, transform gizmos and multi-selection behaviour. Smaller scenes retain their labels.

## Project creation

One starter catalogue supplies names, descriptions, controls, illustration identities and matching draw/hit geometry. All 13 starters have full cards, including the labs previously squeezed into the bottom row. All starters, Games, UI & scenes, and Labs filters share a two-column layout with six cards per page and a selected-starter detail panel. Thumbnails are explicitly labelled illustrations.

The name field supports a visible caret, cursor movement, selection replacement with Ctrl+A, delete/backspace, and horizontal scrolling for long accepted names. Focusing the field preserves its contents. Custom names survive starter, category, page and sidebar navigation. Unedited defaults receive an unused numeric suffix when needed. Invalid or duplicate names are shown beside the field; creation rechecks the real destination before saving. Escape first leaves name editing, preserving the draft. Enter or Create & open uses the selected starter.

## Editable starter content

| Starter | Visual/workflow changes |
| --- | --- |
| Blank | Clean lifecycle graphs, consistent picker card and an unused default project name. |
| First Person / Third Person | Coordinated arena materials, architectural detail, floor markings, target framing, labelled weapon HUD and visible controls. Third Person uses an editable shoulder offset to keep the reticle clear; firing reads the actual camera eye. Movement, aiming, firing, reload and traversal logic remains exercised. |
| Flight / Rolling Ball | More deliberate course scenery and gate framing, current/completed checkpoint appearance, timer/progress HUD, controls and completion/restart guidance. |
| Cinematic Showcase | Layered stage and reveal silhouette, cinematic title/letterbox treatment, and a node-authored replay action. |
| Bouncing Sphere | Framed height/speed telemetry and clear reset/impulse controls. |
| Segmented Health HUD | Coordinated native widget skin, clearer health/armour/shield sections and responsive controls. |
| Lighting Lab / Physics Playground / Terrain Lab | Consistent title, control and telemetry panels around the existing native experiments. |
| Nexgen Redux Tiles / Digger | Node-authored framing and control/field-guide panels on the editable starter copies. |

`StarterCanvasGraph` is an editor-side construction helper. It emits ordinary registered Canvas, font, value and connection nodes into each project. Those nodes are serialized, editable, and compiled through the usual Blueprint compiler; the helper does not run in exported games. Actor scenery uses editable visual assets placed by actor nodes. Existing imported tile-game source fixtures, the 121 permanent reference entries and pinned media stay intact.

The generated First/Third Person scenes contain 49 actor assets and retain their 15 gameplay graphs. Extra scenery does not substitute for gameplay implementation or hardware performance evidence.

## Native captures

Captured from the running native editor and node-generated projects using Linux software OpenGL. The Health HUD image exercises the original 640 × 480 canvas.

| Dark starter picker | Light starter picker |
| --- | --- |
| ![Dark starter picker](../../../docs/blueprint-studio/art/starter-refresh/starter-picker-dark.png) | ![Light starter picker](../../../docs/blueprint-studio/art/starter-refresh/starter-picker-light.png) |

| First Person | Third Person |
| --- | --- |
| ![First Person training range](../../../docs/blueprint-studio/art/starter-refresh/first-person.png) | ![Third Person shoulder camera](../../../docs/blueprint-studio/art/starter-refresh/third-person.png) |

| Flight | Health HUD at 640 × 480 |
| --- | --- |
| ![Flight checkpoint course](../../../docs/blueprint-studio/art/starter-refresh/flight.png) | ![Health HUD](../../../docs/blueprint-studio/art/starter-refresh/health-hud-640x480.png) |

![Editable native nodes at normal zoom](../../../docs/blueprint-studio/art/starter-refresh/linked-nodes-dark.png)

## Verification

Local validation of the initial development commit:

| Check | Result |
| --- | --- |
| Strict GCC 14 native Release build | Passed with existing warnings-as-errors flags. |
| Native runtime | 249 tests, 5,697 checks, zero failures. Includes actual project-name/paging/duplicate-name interactions and TPS centre-ray aim checks. |
| Native document | 215 tests, 3,085 checks, zero failures. |
| Platform files and panel adapter | Passed locally. Win32 HWND palette/filter/draft assertions await Windows execution. |
| Starter create/play | All 13 create; all 12 nonblank starters play without preview errors. Corrected primary game/HUD views reviewed at 1280 × 720 and 640 × 480 where applicable. |
| Theme changes | All five Canvas/picker themes reviewed. Live X11 Settings/debugger switches preserve filters, selection and unapplied address, then successfully apply the exact draft. |
| Source checks | Catalogue/native catalogue/example checks, 53 compiler checks, Cook missing-tool tests, dependency audit and whitespace checks passed. |
| Full project-browser interaction | Passed: native launcher/reference library, custom-name navigation, create/play/movement/jump/export/reopen, Scene placement/gizmos/camera/Settings/inline edits/Outliner/dividers, UMG preview and recoverable deletion. |
| GitHub Quick/Windows Development | Pending at the initial push; exact outcomes are recorded in the follow-up verification entry. |

Windows native compilation/execution is required before completion. Cocoa changes have been reviewed against existing AppKit interfaces; macOS compilation/runtime and physical Xbox acceptance remain unverified in this development pass.

The full project-browser regression now uses the editor's opt-in input acknowledgements when dragging a Scene divider or editing the inline instance Name/X fields. It waits for the actual press, width change and release before checking persisted divider width and unchanged project bytes. Inline edits wait for the intended field and commit, then hold Ctrl+S until the real save path acknowledges completion. This avoids missed short input pulses under software-rendering load; the persistence, exact values and document-integrity assertions remain strict.

A local GCC 14 Release build exposed the existing GLB packer's reserved-vector warning under `-Werror`. The packer now allocates its checked final size once and writes the same little-endian chunks into bounded offsets. Existing full and cropped retarget export/reload tests cover the output. Compiler warnings and release gates remain strict.

Use the normal Quick and Windows Development workflows for this branch. This development pass does not publish or replace a numbered release. Native software OpenGL evidence is separate from physical Xbox or hardware-specific rendering/performance acceptance.
