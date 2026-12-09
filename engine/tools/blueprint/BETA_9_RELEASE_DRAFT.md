# Blueprint Studio Beta 9 — draft release notes

Not a published release. Corrected source candidate b62a596d has passed native verification; the reconciled documentation-complete candidate requires exact-revision verification.

## Changes since Beta 8.95

- Integrated upstream Nexgen Redux 1.0.5, including native animation graphs, blend spaces, morph tracks, lighting/reflection, tessellation and HDR work, while retaining Studio editor features and saved-project compatibility.
- Animation Blueprint and state-machine editing: layered branch masks, rest-relative additive blending, gameplay parameters, independent clip clocks, playback rates and restart, two-bone IK with target/pole preview and gameplay targets, ground contact and moving-platform support.
- Retargeting: skeleton mapping, named profiles, native clip browsing/search, private donor and destination preview, side-by-side skinned comparison, frame stepping, playback ranges, named full/range GLB export, optional undoable model and startup clip assignment.
- Media animation tooling: inspect embedded clips, private skeletal playback, isolate/rename/remove in derived GLB copies without modifying original assets.
- Improved desktop interaction verification for transform persistence, Outliner ordering, gizmo input and linked-widget playback.
- Help and Project Library update checking: numeric Studio beta identity, host-compatible release selection, explicit browser-download confirmation and manual installation.

- Expanded editable starter templates: first/third person training range and aiming, flight/rolling-ball checkpoint courses, refreshed bouncing sphere and Terrain Lab instancing. See template coverage audit in BETA_9_ACCEPTANCE.md for unverified gameplay and visual details.

## Installation and migration

Back up projects and the existing installation. Extract the complete matching desktop package into a separate folder; keep Redux, the Studio executable and accompanying media together. Reopen disposable copies of older projects before migrating originals. Re-export/rebake when using revised rendering and animation features. Do not overwrite a project or an active executable. Windows builds are unsigned and macOS packages are ad-hoc signed, not notarized.

## Known limitations and acceptance

- Separate stage 6 native verified-archive downloader is not included. No automatic extraction, executable replacement or rollback.
- Media clip preview is skeletal; skinned Media preview remains outstanding.
- GL tessellation uses the primary reflection projection, not simultaneous dual-probe tessellation. Atmospheric capture postpass remains pending.
- Actual GPU visual correctness, real-rig authoring, export performance and original Xbox physical hardware acceptance remain separate from automated builds. See BETA_9_ACCEPTANCE.md, BETA_8_9_ACCEPTANCE.md and ANIMATION_STATE_MACHINE.md.
- No claim that every manual acceptance item passed.

## Package inventory (audited against blueprint-beta.yml)

All 15 existing release assets remain required: five desktop runtime packages (Windows x64/ARM64, Linux x64, macOS x64/ARM64); original Xbox ZIP and ISO; UWP x64 ZIP; six Cook host packages; and the VS Code extension. The workflow validates archives and emits SHA256SUMS.txt covering every required asset. The browser updater's five supported package basenames match the actual publication list exactly. No new platform exclusions or package naming changes. Beta 8.95's Windows-only exception does not apply to Beta 9.

## Publication gate

Main integration 48262343857 passed all ten jobs; reconciled source ff6c022c passed Windows Development 48272115076. Exact candidate de7c79d7 passed Quick 48276225012; Native Blueprint 48276248843 failed at GCC clip-page reset and overlapping reference search/updater hitboxes; macOS was cancelled before execution. Repairs are in b62a596d. Corrected Native Blueprint 48278781003 passed all eight jobs after the macOS-only retry; Quick 48278769537 was superseded. Reconciled merge 5f61d1e7 passed Quick 48293961844. Only Markdown files differ from the native-verified source; exact final candidate verification remains required. A numbered release must independently pass its exact-commit native and platform packaging gates, README ownership, package integrity and SHA256SUMS checks. Preserve the release tag immutability rule. Do not publish this draft as final verification.
