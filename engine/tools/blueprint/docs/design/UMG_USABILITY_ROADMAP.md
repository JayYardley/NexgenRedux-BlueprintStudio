# UMG usability redesign — approved development scope

This is the implementation checklist approved for Nexgen Redux Blueprint Studio. Preserve native runtime, asset identity, backward-compatible loading, undo/redo, existing widget graph ownership and independent instances. Use the native Canvas, UI and platform tool system; no browser or additional external runtime. Existing features in FEATURE_REGISTER.md and VISUAL_AUTHORING_ROADMAP.md remain in scope.

Status legend: **initial** = code exists, exact revision verification and interactive acceptance required; **partial** = foundation exists, remaining behavior required; **open** = not delivered in this pass. Do not mark complete on CI compilation alone. Test realistic HUD, main menu, inventory, nested controls, reusable components and controller navigation on Windows; retain cross-platform release gates.

## Phase 1 — shared controls and workspace foundation
- [ ] Universal in-client drag-tab docking and detachment of all panels including rendered designer, preview, details and timeline; remove docked duplicate, persist bounds/layout, dock/restore/reset, separate monitor support (partial: existing native tool windows).
- [ ] Reusable labeled inline fields with axis colors, paired min/max, Auto/Fill, direct entry and cursor (partial: shared UMG/Sequencer field renderer); migrate editing/input behavior and actor, scene and graph fields.
- [ ] Tab focus traversal, numeric scrub/drag, wheel stepping, safe arithmetic expression evaluation, per-component reset, keyboard focus and accessibility.
- [ ] Robust shared selection/drag state, no underlying hidden editor input, transactional changes and Escape rollback.

## Phase 2 — designer and hierarchy
- [x] Initial search boxes for palette, hierarchy and inspector (case-insensitive, search reveals collapsed hierarchy descendants and searches both property tabs).
- [x] Initial eight resize handles, transactional native width/height plus translation, drag preview and undo. Flow layout, min/max and native clipping still apply.
- [x] Initial editor-only movement/resize lock, independent of runtime visibility and enabled state. Persist lock metadata and inherited locking later.
- [x] Initial 8-pixel drag snapping (Shift or toggle), 16-pixel grid overlay and 5%/10% TV safe-zone overlays.
- [x] Initial hierarchy insertion line/highlight and drag edge autoscroll.
- [x] Initial cursor-centered viewport zoom, middle mouse pan, Fit reset and F focus selected; zoom is relative to fitted view.
- [x] Initial group left/center/right/top/center/bottom alignment and horizontal/vertical equal-gap distribution.
- [x] Initial smart edge/center alignment guides for movement, with Smart/Grid/Off selector.
- [ ] Configurable grid size, resize guides, rulers and fullscreen preview.
- [x] Initial Ctrl+Click multi-selection in preview/hierarchy, Alt+drag or blank-area marquee, transactional group drag and arrow-key movement; Shift nudges eight pixels.
- [x] Initial group bounding-box resize with atomic document transaction, rollback and undo; native flow constraints remain.
- [ ] Multi-edit and group/ungroup.
- [ ] Context menus, F2 rename, clipboard copy/paste including across assets; stable unique IDs and callback/reference remapping.
- [x] Initial hierarchy expand/collapse all by clicking heading.
- [ ] Searchable collapsible palette categories, favorites/recent widgets, folders/colors, reusable thumbnails; drag target feedback for palette insertion and auto-placement.
- [ ] Single searchable inspector with collapsible Transform, Slot/Layout, Appearance, Behavior, Events categories instead of Details/Advanced, selected ID/name, reset controls, visual alignment buttons and relevant properties only.
- [x] Initial persisted independent palette/hierarchy divider.
- [x] Initial Palette/Hierarchy independent native floating tools with docked list hidden in wide layout and labelled Float/Dock controls; panel text and icons retain aspect when resized.
- [ ] Full docking, remaining mirrored panels, cross-window widget drag and detachable rendered viewports.

## Phase 3 — appearance
- [x] Initial Appearance tab editing selected widget's shared native style, linked theme creation, RGBA/HEX picker, normal/hover/checked/focused/pressed/disabled state properties, font/image selection.
- [ ] Font previews, per-widget style isolation, shared presets and appearance copy.
- [ ] Gradients, independent border sides and corner radii, shadow offset/blur/opacity, image brushes and nine-slice, mask images, copy/paste appearance. Add native runtime functionality where absent; preserve Xbox compatibility and budget.
- [ ] Render opacity, scale, pivot, rotation, independent per-axis transform controls and safe runtime/editor hit-test parity.

## Phase 4 — behavior, animation and testing
- [ ] Is Variable checkbox, graph-scoped typed designer reference picker, Bind property dropdowns, jump-to-event shortcuts, graph-to-designer highlighting.
- [ ] Live variable values and sample data, widget breakpoints, independent public properties and instance overrides, event dispatchers, cross-instance public calls with type checks.
- [ ] Proper multi-track animation timeline, named reusable clips, automatic key recording, easing/curve editor, multi-selection and key editing, graph-triggered playback.
- [ ] Controller navigation test mode, interactive preview, live draw-call and texture-memory metrics, resolution comparisons, performance warnings and actual retail Xbox validation.

## Phase 5 — widget/runtime expansion
- [ ] Rich text, combo box, list view and tree view, inventory grid, tab switcher, radial progress, numeric input, expandable panel, tooltip, modal dialog, carousel, color selector, masked image, reticle, scrolling text.
- [ ] Reuse existing native list/choice/tab/dialog support before adding distinct widget types; validate actual behavior, not palette labels alone. Avoid unnecessary allocations and rendering cost on original Xbox.

## Verification
Windows-only development workflow for iterations; Quick document checks and focused Windows runtime/platform tests. Full verification remains mandatory before numbered releases. Exact candidate status is tracked in the feature register. This roadmap is not a completion claim.
