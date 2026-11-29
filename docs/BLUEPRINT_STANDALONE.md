# Separate Blueprint Studio host

The Redux browser launches its sibling desktop executable, `nexgen-blueprint-studio` (with `.exe` on Windows). Both link the same Redux engine libraries and resolve the same installed media directory and project save root. Studio uses its own application settings namespace and existing OS-backed authoring lease. Closing the Studio does not close the browser. The old command-line launch flags forward to the sibling for compatibility; launch the sibling directly for editor diagnostics.

On macOS the helper lives in the existing app bundle's Contents/MacOS next to Nexgen and uses its Resources/media; there is no second media copy. Consoles continue to ship only the runtime.

## Upstream migration

Merged upstream engine commit 523864406adeba5e527f2891adc45c6a75fcda0b and its pinned media revision 96e63b52afe5b40df522f2f5040dbe6f8aca285e. New runtime asset namespaces are `engine:` and `shared:`. Legacy `global:` references are resolved without rewriting saved Blueprint variable node IDs or private `_global` folders. The native Xbox deploy helper stages a game manifest and `blueprint-game/shared`, excluding showcase demos. Existing prepared titles require a fresh install when the executable or layout changes.

The native migration is not yet verified by a full build. Legacy browser-based tooling, generated catalogs, game-specific project identities, and complete dependency resolution for exported showcase references require follow-up verification. Do not publish this branch before tests pass.

### Follow-up hardening

Native exports now include game.json with a deterministic game folder based on the project name (FNV-1a fingerprint). Deployment uses that manifest and does not add a duplicate screen startup marker. The previous fixed folder remains only for older exports. The deployment helper scans quoted shared asset references in scripts and JSON, follows concrete transitive references, copies only needed already-cooked showcase assets, and rejects missing literal dependencies. Dynamic names, directory enumeration, nonstandard JSON and dependencies embedded in binary assets still require explicit project asset import. Renaming a project changes its name-derived save identity; a persistent project UUID is a separate future migration.

Native imports also accept a staged `project-*` folder containing Cook's `media/game.json`. Studio reads the manifest's game folder and home screen, preserves supported screen metadata, copies the game's shared assets and excludes the documentation-only shared README. The installed Redux engine remains authoritative, not the imported copy of `media/engine`. The original native import conversion limitations still apply; this does not assert every Cook template converts successfully yet.
