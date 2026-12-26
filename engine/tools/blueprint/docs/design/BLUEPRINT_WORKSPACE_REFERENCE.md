# Blueprint workspace reference — 2026-12-04

Design notes from the user-supplied screenshot of a native Blueprint class editor. This is a reference for post-Beta 8.9 editor development, not a claim that the features are implemented. Preserve the original screenshot's practical hierarchy and interaction model rather than copying branded artwork or requiring another engine. The landscape tools behind the class window are outside this reference's scope.

## What the reference shows

- Compact class-specific window/tab with a parent-class indicator. One dense icon-led toolbar: Compile with status, Diff, Find, Hide Unrelated, Class Settings, Class Defaults, play/debug controls and debug-object selector.
- Components tree above a separate My Blueprint panel on the left. Both have Add and Search. My Blueprint has collapsible Graphs (with event children), Functions (Override selector and add), Macros, Variables (including component references), and Event Dispatchers.
- Most space reserved for the graph. Viewport, Construction Script and EventGraph tabs; graph breadcrumbs, bookmark/navigation controls, back/forward history and understated zoom readout. Major/minor grid, restrained shadows, dark neutral nodes with colored event headers, typed pins, unobtrusive canvas watermark.
- An empty graph gives a short right-click creation hint. Unconnected default lifecycle/event nodes appear subdued with a contextual note explaining that they will not be called until connected.
- Right-hand searchable Details inspector shows class defaults when that mode is active: collapsible Tick, HUD, HLOD, Collision, Physics and Events categories; Advanced subgroups; compact inline checkboxes, numeric fields, asset selectors, combo boxes and disabled dependent values. Event rows have a plus action.
- Bottom utility/status strip: Content Drawer, Output Log, command entry, unsaved count and revision-control state. Narrow toolbars, visual icons with text where useful, and minimal unused padding.

## Prioritized requirements

| Priority | Design / function | Scope and acceptance |
|---|---|---|
| P1 | Graph-focused workspace shell | Separate Components and My Blueprint vertically; searchable categorized tree with stable expansion, independent scrolling and resize. Show actual existing events/functions/macros/variables/dispatchers and class identity. Double-click an event to frame its node; add controls create real supported items. Reuse current docking and native authoring, do not discard existing panels or imply full arbitrary docking. |
| P1 | Class Settings / Class Defaults | Distinct explicit modes, selection-aware Details for class root vs component vs graph/node. Show inherited and overridden values, inline editing and per-property reset, advanced sections and searchable categories. Class changes update linked instances while preserving overrides. Class Settings only exposes parent/base type and interfaces supported by the compiler, with clear unsupported diagnostics. |
| P1 | Event inspector | Show real events compatible with current screen/actor/widget/component. Plus creates and focuses a correctly typed event node or opens existing event, never duplicates an exclusive handler. Use real Nexgen callbacks rather than inventing tick, damage, overlap or cursor hooks unsupported by the runtime. |
| P1 | Compile and diagnostics | Compact Compile button with actual dirty/success/error state and error count; diagnostic rows link to graph/node/pin, compile remains distinct from Play/Export. Persist no false success if document is edited after compile. |
| P2 | Graph navigation | Existing tabs plus owner/graph breadcrumbs, back/forward location history with viewport position/zoom and selection, bookmark locations, Find across graphs/nodes/variables, focus result. Preserve independent visual tab state. |
| P2 | Readability / contextual help | Optional Hide Unrelated dims nodes outside the selected execution/data dependency neighborhood; never removes graph contents or hides diagnostics. Show inactive event hints only when compiler semantics justify them, with no warning that a supported unconnected event is globally disabled unless proven. Empty graph hint, subtle zoom and watermark optional. Keep node names legible at useful zoom. |
| P2 | Overrides and construction | Discover actual inherited functions/events available for override; create validated override graph with exact signature and supported parent-call semantics. Construction preview is explicitly distinguished from runtime and respects the existing bounded preview policy. |
| P2 | Debug target selector | Reuse debugger and trace system to choose a real runtime instance when instance identity is available; distinguish desktop preview, remote Xbox and disconnected state. Never simulate per-instance tracing. |
| P3 | Diff and output tools | Searchable compile/runtime Output Log with filtering and click-to-source, unsaved project count and quick save. Structured graph/class diff against saved or revision snapshot; revision-control indicator only if actual integration exists. Command entry limited to supported editor/debug commands, not arbitrary remote execution. |

## Visual acceptance

Use the existing theme system rather than fixed dark-only colors. Compact labels, property-row combo controls and iconography should match Actor Details and the Beta 8.9 Settings redesign. Icons need hover tooltips, focused keyboard states and accessible shape/color distinctions; keep main tools discoverable. Native canvas remains the primary editing surface, not a browser. Compare actual Windows screenshots at 1280x720 and 1920x1080 (plus smaller supported sizes), Light/Dark/High contrast themes, panel resizing and large graph performance. Add functional tests for selection/history, per-property undo/reset, event deduplication, compile state, save/reopen, preview/export, and explicit unsupported-runtime behavior. Keep the full native verification and release gates. Editor-only metadata must not add memory or UI requirements to original Xbox exports.

## Delivery decision

First implement a cohesive P1 slice, after checking the existing graph/navigation/actor functionality so current features are reorganized and extended rather than rebuilt. No changes to the in-flight Beta 8.9 release branch or its tag. Higher-level systems in the screenshot (HLOD, async physics tick, damage callbacks, revision control) are references only until equivalent Nexgen runtime/editor support is verified.
