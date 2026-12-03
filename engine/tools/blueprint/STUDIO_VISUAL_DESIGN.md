# Blueprint Studio — Beta 8.5 visual design

The README concept illustrations are the visual direction, not the implementation specification for runtime capabilities. The editor remains a native desktop application using Nexgen Redux Canvas and its existing platform tooling. No browser, external UI framework, or project-format change.

## Visual language
- Canvas #0B1018, chrome #131B28, panels #18202D, elevated controls #222E3E, borders #3B4F6B. Blue focus and selection, subdued secondary text; green play, amber warning and red destructive actions.
- Graph categories: amber lifecycle/events, blue actions, rose control flow, green data/pure nodes, violet timeline/curve. Typed pin and wire colours remain independent of node categories; execution is white and trace activity remains amber or teal. Explicit node colours override category defaults.
- Graph header gradients, soft shadows and rounded borders, filled connected execution pins, major/minor grid, restrained wire halos. No changes to hit testing, compact pin row geometry, serialization or graph execution. Bound extra wire drawing at low zoom and on dense graphs.
- Preserve existing blinking caret and add focus underline where the field has a known available width. Maintain keyboard and controller behaviour.

## Workspace direction and acceptance
| Workspace | First native styling pass | Further acceptance / work |
|---|---|---|
| Project library | Layered cards, branded beta header, existing template icons | More visual template previews, user review |
| Shell | Navy gradient toolbar, styled mode and graph tabs, save state dot | Reorganize chrome/navigation without breaking shortcuts |
| Graph | Category headers, wires, grid, library markers, selected node card and overview | Real screenshot comparison, large graph performance, zoom and selection review |
| Scene / actor | Coordinated surfaces and section headers | Full viewport/inspector UX, mesh selection and cross-platform panel docking |
| UMG | Coordinated hierarchy and designer controls | Full palette/details redesign, nesting and animation usability |
| Sequencer | Real camera interpolation bands, key markers and playhead | Track/property editing, docking and more intuitive controls |
| Audio | Coordinated native synthesis controls and waveform frame | Richer synthesis graphs and multi-note workflows |
| Debugger / tool windows | Win32 matching navy backgrounds and native button treatment | Linux/macOS independent windows and richer inspector UX |

## Release gates

Use the existing native verification suite, including document/sanitizer tests, real Linux GUI interaction, Windows and macOS compilation. Capture actual screenshots and compare them with the illustrated direction before claiming visual parity. Check native graph interaction, project browsing, drag/drop, tab switches, UMG preview, sequencer timing, typed fields, save/restore layouts and detached tools. The numbered beta workflow remains the sole publisher and requires all platform packages. Physical Xbox acceptance remains a separate check; editor chrome does not change console runtime visuals.


## Second visual pass

Actual run 46338639855 screenshots confirmed the native palette and showed dense inspector controls and a clipped title. The next revision uses measured title fitting, wide graph statistics, hover states, a category and pin-count inspector header, and adaptive two-column UMG property cards on tall workspaces with matching native input geometry. Compact layouts retain the three-column grid. Verify the new inspector by editing a property in the native X11 regression; compare fresh screenshots before release. The visual target remains prospective.


## Third visual pass

Second pass native verification succeeded. Expand modeless tool coverage using existing platform backends and stable appended panel IDs, with group actions for scene, actor and widget tools. New panels operate on native validated document properties, and X11/Cocoa use matching dark chrome. The wide graph toolbar exposes the floating panel manager. Reusable sequence drafts can explicitly Apply & float key editor, releasing the main editor; the graphical Sequencer itself scales to available display size (maximum 150%) and has key navigation and clickable track labels. Starter cards use lightweight native illustrated thumbnails for the actual template categories; these are not gameplay screenshots. Existing card click positions are retained. Universal freeform viewport/window docking, panel bounds persistence, genuinely detached graphical timeline, and full concept-art visual parity remain outstanding. Verify the new X11 panel and starter thumbnails via native project-browser regression, followed by Windows/macOS builds and screenshot review.

Third-pass CI dependency failure: X11 cursor animation now uses the existing platform clock rather than adding chrono. The self-contained audit remains unchanged.

## Post-8.9 graph/class workspace reference (2026-12-04)
See [Blueprint workspace reference](BLUEPRINT_WORKSPACE_REFERENCE.md) for the user's screenshot-derived layout and functional priorities: components plus My Blueprint tree, explicit class defaults/settings, contextual event actions, compact compiler status, graph navigation and search, optional dependency highlighting, and real debug/output tooling. Integrate with existing native inspectors and preferences; do not copy brand artwork or invent runtime APIs. Post-release design note only.
