# Blueprint Studio

Make games for Nexgen Redux by connecting nodes instead of writing every line of AngelScript. The editor is a native desktop app; the games it exports run on the Nexgen Redux runtime.

**New here? Read [Getting started](docs/guides/GETTING_STARTED.md).**

## Find what you need

| I want to… | Read |
| :--- | :--- |
| Build the editor and make my first game | [Getting started](docs/guides/GETTING_STARTED.md) |
| Look up how graphs, variables and functions behave | [Editor reference](docs/guides/EDITOR_REFERENCE.md), [Advanced use](docs/guides/ADVANCED.md) |
| Use maths, text and log nodes | [Everyday nodes](docs/guides/EVERYDAY_NODES.md) |
| Add models, pictures, sounds and scenes | [Assets and scenes](docs/guides/ASSETS_AND_SCENES.md), [Project packages](docs/guides/PROJECT_PACKAGES.md) |
| Bring in AngelScript I already have | [Importing AngelScript](docs/guides/SCRIPT_IMPORT.md) |
| Design menus and HUDs | [Advanced widgets](docs/guides/UMG_ADVANCED.md), [Curves](docs/guides/CURVES.md) |
| Animate characters | [Animation and state machines](docs/guides/ANIMATION_STATE_MACHINE.md), [Joint editor](docs/guides/JOINT_EDITOR.md) |
| Make sound and music | [Audio](docs/guides/AUDIO.md), [Audio editor](docs/guides/AUDIO_EDITOR.md) |
| Do cameras and cutscenes | [Cameras and cinematics](docs/guides/CAMERA_AND_CINEMATICS.md) |
| Build terrain | [Terrain Lab](docs/guides/TERRAIN_LAB.md) |
| Handle input | [Input actions](docs/guides/INPUT_ACTIONS.md) |
| Debug and profile | [Tracing and debugging](docs/guides/DEBUGGING.md), [Device manager](docs/guides/DEVICE_MANAGER.md) |
| Target the original Xbox | [Xbox guard](docs/guides/XBOX_GUARD.md), [Target profiles](docs/guides/TARGET_PROFILES.md), [Play / build profile](docs/guides/PLAY_BUILD_PROFILE.md) |
| Study the built-in examples | [Reference library](docs/guides/REDUX_REFERENCE_LIBRARY.md), [`examples/`](examples) |

## Working on Studio itself

- [Contributing](../../../CONTRIBUTING.md): how to build, check and submit changes
- [Development rules](DEVELOPMENT.md) and [workflow](DEVELOPMENT_WORKFLOW.md)
- [Changes](CHANGELOG.md) and the detailed [feature register](FEATURE_REGISTER.md)
- [`docs/design/`](docs/design): roadmaps and design notes
- [`docs/project/`](docs/project): release checklists, audits and upstream merge records
- [`docs/legacy/`](docs/legacy/BROWSER_EDITOR.md): the old browser editor

## What's in this folder

| Files | What they are |
| :--- | :--- |
| `native_*`, `*.h`, `*.inc` | The native editor's document model, compiler, importer and node catalogue |
| `*.js`, `index.html`, `studio.css` | The legacy browser editor and its command-line tools |
| `test_*` | Tests. `python3 check.py` runs the quick ones |
| `generate_*.py`, `make_examples.js` | Regenerate the catalogues and examples |
| `deploy_xbox.py`, `xemu_*.py` | Xbox deployment and emulator evidence |

The editor itself (windows, menus, viewports) is in [`engine/app/`](../../app).
