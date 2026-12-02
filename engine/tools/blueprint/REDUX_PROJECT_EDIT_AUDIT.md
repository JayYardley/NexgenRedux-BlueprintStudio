# Redux project editability audit — Tiles

Source: Team-Resurgent/NexgenRedux-Media at `96e63b52afe5b40df522f2f5040dbe6f8aca285e`, `media/showcase/tiles/`.

This is a real existing native project screen, not a parallel game implementation. It uses Redux's actual Scene::load, Scene::setTile, Scene::draw, Canvas rendering, Input action mappings and native texture sheet. The Studio template owns a private copy of scene.json and terrain.png, with original main.as and screen.json stored under asset/reference/. The original showcase remains unchanged.

## Implemented in this pass

- Comma-separated field declarations become independently editable typed instance/module variables.
- Vec2 X/Y getters and sine/cosine calls map onto the existing editable mathematical nodes.
- The existing native importer converts the adapted source to editable lifecycle/function graphs. New Project > Redux Tiles stages real media, compiles and saves the graph.
- Native regression loads original and generated scripts with the original map and runs both with input.

## Gaps identified

| Actual source feature | Adaptation or gap | Unreal-style tooling target |
|---|---|---|
| Font asset initializers on fields | Moved to On Enter; not general construction semantics | Typed asset reference/default and construction graph |
| Integer values in float contexts, 3-component colours | Explicit float casts and alpha | Visible unambiguous conversions; Make Color with defaults |
| max/min mixed integer and float | Explicit bounded branch movement | Typed math nodes and overload-aware imports |
| Function result nested in action argument | Captured before use; no arbitrary reordering | Executed/pure function classification with dependency-aware lowering |
| Native tilemap scene | Original JSON copied verbatim, native runtime renders and paints | Tile palette, layer selection, paint/erase, brush preview and undo in scene workspace |
| Named colour constant | Explicit display colour | Engine constant picker with exact values |
| Original source/comments | Preserved as reference asset; generated code is not text-identical | Source map, readable diagnostics, mixed graph/source round-trip editing |

Do not replace unsupported behavior with a guessed node or certify equivalence from a successful compile alone. Further verification should compare tile state after matching input, edit and save a native map from Studio, then export/reimport and verify unchanged unedited asset bytes. Physical Xbox acceptance remains separate.

Contextual numeric casts and three-component Color constructor support are implemented, pending CI. The existing adapted Tiles source remains the baseline until direct unadapted import is proven.

Native tile authoring pass: Scene > Paint native tile map now opens the active screen's native scene.json in a draft editor; edit letter-grid layers with the original legend and save to the private project asset. Non-tile members are retained semantically (edited JSON is reserialized). Original texture/autotile preview, multiple scene files and arbitrary native entity editing remain open.

The permanent reference catalogue now enumerates all 85 pinned showcase screens and has a native batch import audit. Every blocked entry remains visible; iterate the shared importer and editor using those diagnostics rather than bypassing unsupported source. Tiles is the only explicitly adapted entry in this pass.


Named colour constant pass: the native node catalogue and importer now retain the nine original engine colour symbols through typed pure nodes. This resolves that specific source-expression gap without changing existing adaptations or claiming direct Tiles conversion. Document and runtime regressions were added; CI verification pending.


Construction default pass: literal Font/Texture/Sound factories now round-trip as typed editable instance defaults and retain native initialization timing, addressing the Tiles font pattern. Sized and literal-list arrays use native AngelScript arrays. The adapted Tiles fixture stays until the complete original script passes import, compile and behavior comparisons.

### Procedural Scene Authoring — first Windows development pass
- Scene workspace: Script objects outliner mode inventories recognized AngelScript-derived native graph spawn, terrain, scene-load and draw sites. Click a row to open the original node; unresolved positions, conditional/runtime sites and draw-only objects are explicitly labeled rather than fabricated as placed actors. Literal startup spawn sites appear as purple position markers; they are not material/mesh previews. One bounded, literal native terrain generator can be previewed through Space's native makeLand in the editor world, with no script execution. No export/compiler changes or runtime metadata.
- The pinned forest demo uses Space::land(5,256,1.6,30,0.4) and random tree transforms with platform-dependent 500/2000 counts, models and impostors. Full forest import, safe bounded generator evaluation, instance overrides, procedural baking and 2D actorisation remain outstanding. Preserve original source and target-specific counts; never flatten into thousands of permanent Xbox actors.
- Windows development only, not a numbered beta release. Verify exact revision in CI; no physical hardware claim.

### Procedural scene preview follow-up (Windows development)
- Run 46818695088 failed in MSVC /W4 /WX: C4456 shadowed local 'first' in drawSceneWorkspace, escalated to C2220. Renamed the local without relaxing warnings.
- Redux references > Forest > Preview forest: exact reviewed upstream source is compared byte-for-byte before execution. Only its original onEnter is invoked in a private preview world; update/draw are not called. The platform-count conditional is replaced in the transient copy for Xbox 500 or desktop 2000 instances; random seed and service folder/world/random state are isolated/restored. The original source and actual generator stay intact. A changed reference is blocked rather than executing unreviewed code.
- Generated forest instances can be selected, framed and adjusted by XYZ/yaw; Next seed and Regenerate rebuild the snapshot. Bake writes a separate native Space::load entities JSON with model, place, size, angles, sway and impostor; it does not bake terrain or modify/export the original project. Snapshot overrides are not persistent runtime overrides, and a full editable forest graph and generic safe arbitrary-generator evaluator remain outstanding. Add focused exact-source rejection and target-count regression. Verify the Windows build and actual viewport separately.

- Shared bounded startup preview now available from Scene > Script objects > Preview generated scene. It compiles a fresh document containing only the screen's permitted onEnter graph, rejects unsupported APIs/callbacks/graph calls with explicit diagnostics, permits local asset factories and bounded native terrain plus primitive/model spawning and arithmetic/loops, and caps execution at 250,000 statements and 4096 entities. No original code is changed. Both reviewed forest and supported graph previews use individual XYZ/yaw/uniform scale/exclusion controls and native JSON snapshot baking. Generic bake is saved in the private screen asset folder. Runtime instance overrides, arbitrary AngelScript and direct forest reverse-import remain outstanding; baked snapshots are intentionally not substituted automatically for referenced runtime entities. Added document safety rejection and real pinned-forest 500-instance runtime regression. LF/CRLF normalization permits Windows checkout while requiring exact reviewed source content.
