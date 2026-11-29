# Separate Blueprint Studio host

The Redux browser launches its sibling desktop executable, `nexgen-blueprint-studio` (with `.exe` on Windows). Both link the same Redux engine libraries and resolve the same installed media directory and project save root. Studio uses its own application settings namespace and existing OS-backed authoring lease. Closing the Studio does not close the browser. The old command-line launch flags forward to the sibling for compatibility; launch the sibling directly for editor diagnostics.

On macOS the helper lives in the existing app bundle's Contents/MacOS next to Nexgen and uses its Resources/media; there is no second media copy. Consoles continue to ship only the runtime.

## Upstream media migration (required follow-up)

Upstream engine commits cc769ad96b6db0f89d0b9e90cf1825ea8e96e41c and 5a08fb93986e0d50b136c50183800670a382d3d6, and media commit 96e63b52afe5b40df522f2f5040dbe6f8aca285e, replace global assets with media/engine (engine:...) and per-game shared content (shared:...), including media/showcase/shared. Game manifests are media/game.json; Cook provides new game templates. These changes must be integrated together, not via a blanket global text replacement: Blueprint global variables are unrelated, and existing project data needs lossless migration. Update asset resolution, imports, generated scripts, project templates, cook/export/deploy and test fixtures before advancing the media submodule. This branch intentionally retains the pinned old layout until that integration is complete.
