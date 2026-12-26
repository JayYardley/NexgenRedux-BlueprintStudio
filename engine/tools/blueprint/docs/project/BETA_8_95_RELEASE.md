# Blueprint Studio Beta 8.95 — Windows release

**Status: Development Quick and Windows CI passed; numbered release CI and interactive acceptance pending.**

Development verification at `a3cb860`: [Quick](https://github.com/JayYardley/NexgenRedux-BlueprintStudio/actions/runs/47236096750) and [Windows Development](https://github.com/JayYardley/NexgenRedux-BlueprintStudio/actions/runs/47236096764) both passed. These are prerequisite evidence only; the numbered release must pass its own exact-commit checks.

## Scope
- Source baseline: published Beta 8.9 `1307d33d8e28624d3a8574407406f729248b8547`.
- Development consolidation: `a3cb8606811b9727e5ef7f0c0ecdfc9140df5562` (75 commits ahead, zero behind).
- Windows x64 and ARM64 Studio + Redux + shared media; matching Cook packages and VS Code debugger extension.
- Linux/macOS desktop, original Xbox and UWP packages are not rebuilt/published in this release. Linux remains a test host for portable regression and sanitizer coverage.
- Latest upstream inspected: `bbe4102`; newer upstream changes intentionally deferred during this release freeze.

## Automated gates
- Exact numbered branch and Studio README ownership.
- Generated catalogues, document/deployment checks, runtime and sanitizer regressions, Linux native GUI regression, Windows process lease and complete Windows engine tests; generic-call and Linux sanitizer variants.
- Cook conversion, package regression, Defender verification and build info on both Windows architectures.
- Required five archives, archive integrity, SHA256SUMS, immutable tag and exact verified commit. Other releases retain full matrix.

## Windows interactive checks
Record commit, Windows version, GPU/driver, backend and resolution. Use backups and disposable project copies.
- [ ] Launch standalone and from Redux; shared media, project library, save/reopen, Save As, play/export and relaunch.
- [ ] Settings search, scroll, reset and window chrome; theme switching; compact dropdowns.
- [ ] Class Defaults/Settings/Events, dock/float, inheritance reset, split vector editing and undo.
- [ ] Graph navigation history, named bookmark persistence and Save As, Hide Unrelated, Output Log navigation, saved-project diff and trace actor/run filtering.
- [ ] Scene tools, collision overlays, four-view navigation and existing UMG/Sequencer workflows.
- [ ] D3D11/D3D12 raster reflections without RT, overlapping probes, roughness, capture refresh and cancellation; compare frame times.
- [ ] Bake textured imported meshes with normal maps, directional gradients, curved/rectangular chart packing, finite-source shadows and quality presets.
- [ ] Compare coloured-wall/room bounce with occluders, own-mesh bounce, dense emitters and narrow lighting detail; record bake duration and memory; rebake after changes.
- [ ] Export and run matching engine; verify older saved projects remain intact and v9 internal-bounce recipes use matching engine.
- [ ] Check Cook and debugger workflows on Windows. Physical Xbox remains separate and unverified.

See [Beta 8.9 interactive acceptance](BETA_8_9_ACCEPTANCE.md), [feature register](../../FEATURE_REGISTER.md) and [Xbox acceptance](XBOX_HARDWARE_ACCEPTANCE.md) for detailed historical cases. Successful CI does not certify native GPU output, actual bake-time gains, Windows UI interaction or physical console compatibility.
