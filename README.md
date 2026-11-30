<!-- BLUEPRINT_STUDIO_README: canonical copy in docs/blueprint-studio/README.md -->
<p align="center">
  <img src="docs/blueprint-studio/art/hero.webp" alt="Nexgen Redux Blueprint Studio Beta — concept illustration" width="100%">
</p>

<h1 align="center">Nexgen Redux Blueprint Studio</h1>
<p align="center"><b>Build the game. Shape the world. Bring it to life.</b></p>
<p align="center">A native visual scripting and game-authoring studio built on Nexgen Redux.</p>

<p align="center">
  <a href="https://github.com/JayYardley/NexgenRedux-BlueprintStudio/releases"><img src="https://img.shields.io/badge/Download-Beta_builds-1E8EEA?style=for-the-badge" alt="Download beta builds"></a>
  <img src="https://img.shields.io/badge/Status-Active_beta-FFB347?style=for-the-badge" alt="Active beta">
  <img src="https://img.shields.io/badge/Editor-Native-8359CF?style=for-the-badge" alt="Native editor">
  <img src="https://img.shields.io/badge/Target-Original_Xbox_aware-399B54?style=for-the-badge" alt="Original Xbox aware">
</p>

<p align="center"><a href="#what-you-can-build">Vision</a> · <a href="#the-authoring-workspaces">Workspaces</a> · <a href="#beta-roadmap">Roadmap</a> · <a href="#getting-started">Getting started</a> · <a href="#built-on-nexgen-redux">Nexgen Redux</a></p>

> [!IMPORTANT]
> **Blueprint Studio is in active beta.** This is a working, evolving native editor, not a finished game development suite. Its interface, workflow, project formats and feature coverage may change substantially. Keep backups of projects, and check the release notes before upgrading.
>
> All generated illustrations on this page are **prospective design concepts**, not screenshots of the current beta or promises of finished functionality. The actual editor and runtime may look and behave differently.

## What you can build

The ambition is a complete visual authoring environment for games, interactive applications, dashboards and cinematic experiences. Start with a project, assemble its world, create reusable behaviours, design its interface, orchestrate its events, and compile the result into a native Nexgen Redux project.

| Build a game | Design an experience | Create a reusable system |
| :--- | :--- | :--- |
| First-person exploration, third-person adventures, 2D platformers, puzzle games and physics-driven prototypes | Animated HUDs, menus, interactive dashboards, camera sequences and scripted presentations | Actor classes, component assemblies, gameplay libraries, UI themes, sound effects and reusable templates |

The beta is built around real Nexgen Redux functionality rather than a separate simulated engine. Visual graphs compile to AngelScript, using the same native runtime and asset formats. A project can combine visual authoring with the underlying engine tools where necessary.

## The authoring workspaces

<p align="center">
  <a href="docs/blueprint-studio/art/vision.webp"><img src="docs/blueprint-studio/art/workspaces.webp" alt="Generated concept panels showing gameplay graphs, a scene viewport, widget layout, sequencing, sound design and starter templates" width="100%"></a>
</p>
<p align="center"><i>Concept illustration of the intended workflow — the current beta is not visually identical. <a href="docs/blueprint-studio/art/vision.webp">View the full concept poster.</a></i></p>

### Visual scripting

Author gameplay as connected events, actions, conditions and data. Build readable graphs with typed pins, variable controls, comments, functions, macros and reusable libraries. Create custom events and dispatchers, work with arrays, maps, sets and structures, and compose behaviour through class inheritance and reusable components.

The prospective workflow extends to more complete script-to-graph conversion, richer debugging and execution control, more native node coverage, and visual behaviour trees for AI. The editor should make complex systems approachable without concealing what the generated code does.

### Scenes, actors and components

Design a level in a 3D viewport and move seamlessly between the world, its actors and their graphs. Place cameras, meshes, lights, collision shapes and reusable actor classes; manipulate transforms with gizmos; organize objects in an outliner; and edit inherited components, instance properties and spawn parameters.

The intended beta evolution includes tighter native scene-file editing, improved placement and selection, construction previews, richer physics constraints, level tools, and more complete 2D authoring. Visual changes should become part of the project, not merely a separate preview.

### Widgets and game UI

Compose menus, inventory screens, health bars, interactive HUDs and reusable UI components. Use a widget hierarchy, responsive layouts, anchors, alignment, style themes, media, controller navigation and animated properties. Preview the design against target display sizes and connect widget events to gameplay graphs.

During beta, expect improvements to drag-and-drop composition, font and glyph authoring, nested component workflows, visual state previews, interaction design and animation tools. The goal is one coherent UI workflow, using the native Nexgen Redux UI system.

### Sequencing and cinematics

Arrange time-based actions, camera changes, keyframed properties, gameplay events and reusable sequences. A cinematic can introduce a boss, move a camera, animate a scene element and return control to the player. Timeline assets should eventually work naturally with the scene, actor, widget and graph editors.

Sequencer usability, multi-track editing, camera cuts and richer animation workflows remain areas of active beta development.

### Audio and asset authoring

Create and edit sounds with native waveform synthesis, envelopes, pitch and effects; preview them through the Nexgen Redux mixer; export game-ready assets; and construct editable runtime audio graphs. The long-term direction includes richer sound-effect recipes, musical cues, modulation, streaming audio graphs, visual synthesis routing and integrated font, sprite, material and asset workflows.

### Projects, templates and references

Start from a blank project or an editable starter such as first person, third person, cinematic showcase, flight, rolling ball, health HUD, bouncing sphere or native tiles. The permanent Nexgen Redux reference library contains original examples to study and convert into private editable copies where supported.

The reference library is a key part of beta development: every difficult conversion helps identify missing nodes, data types, editor tools and runtime workflows. Not every Nexgen Redux demo can yet be fully converted into an editable Blueprint project.

## From idea to playable project

```mermaid
flowchart LR
    A[Project library] --> B[Scene and actors]
    A --> C[Gameplay graphs]
    A --> D[UI and HUD]
    A --> E[Sequences and audio]
    B --> F[Compile and validate]
    C --> F
    D --> F
    E --> F
    F --> G[Preview and debug]
    G --> H[Cook and package]
    H --> I[Target runtime]
    G -->|Iterate| A
```

Blueprint Studio is a desktop editor; exported games run using the Nexgen Redux runtime. The native toolchain avoids a browser-based authoring dependency. The workflow is intended to make project iteration, inspection, validation, asset management and deployment increasingly seamless throughout beta.

## Designed with real hardware in mind

The original Xbox is a central design consideration: a 733 MHz CPU, 64 MB of unified memory, and a fixed-generation GPU. Blueprint Studio aims to make those limitations visible throughout authoring rather than discovering them after deployment.

The target-aware direction includes 640×480, 720×480 and 1280×720 UI design profiles, higher-resolution warnings, practical asset and runtime budgets, hardware validation, remote Xbox deployment and native tracing. These checks are guidance, not a guarantee of real hardware performance.

The desktop editor is built for Windows, Linux and macOS. The underlying Nexgen Redux runtime also supports original Xbox and other documented platform targets. The console does **not** run the desktop authoring editor.

## Beta roadmap

The roadmap is a direction of travel, not a release schedule or claim of complete feature parity.

| Area | Existing beta foundation | Prospective improvements |
| :--- | :--- | :--- |
| Gameplay | Typed graphs, events, functions, libraries, class inheritance | Broader native nodes, AI behaviour trees, deeper reverse import and graph debugging |
| World authoring | Scene and actor tools, transforms, camera components | Complete scene integration, reusable construction tooling, physics authoring and richer viewport controls |
| UI | Native layout, anchors, themes, widget events and animation foundation | More intuitive designer, font and glyph tools, reusable components and polished interactions |
| Cinematics | Timeline assets and camera/sequence workflows | Richer editing, track management, animation and camera blending |
| Sound | Native synthesis, effects, previews and sample/stream graphs | Game SFX recipes, multi-note synthesis, audio routing and visual sound graphs |
| Workspace | Project browser, tabs, panel layout and partial docking | Consistent resizable, detachable, movable panels across supported desktops |
| Deployment | Build, preview, export, validation and Xbox deployment tools | More reliable discovery, tracing, diagnostics, hardware budgeting and deployment UX |
| Templates | Native starter projects and permanent reference library | More complete editable Nexgen Redux demos, including the Digger template, and larger reusable examples |

> [!NOTE]
> The latest published beta is the reference point for what has actually shipped. Development branches may contain experimental work that has not passed all verification gates. See the [feature register](engine/tools/blueprint/FEATURE_REGISTER.md) for the detailed history, partial implementations, limitations and outstanding work.

## Getting started

1. Open the [Blueprint Studio beta releases](https://github.com/JayYardley/NexgenRedux-BlueprintStudio/releases) and choose the package for your desktop platform.
2. Extract the complete package and run the separate `nexgen-blueprint-studio` executable, or launch it from the Nexgen Redux desktop menu.
3. Create a project from a template or open an existing Blueprint project. Explore the graph, scene and UI tools.
4. Compile and preview your project before exporting. Use the native Cook and deployment workflows when targeting a console.
5. Verify checksums and keep project backups. Test on the hardware you intend to support.

Windows desktop executables are not Authenticode signed; macOS packages are ad-hoc signed, not notarized. Read the release-specific instructions. Beta CI verification does not replace interactive or physical hardware testing.

### Documentation and contribution

- [Studio documentation](engine/tools/blueprint/README.md)
- [Feature register and historical reconciliation](engine/tools/blueprint/FEATURE_REGISTER.md)
- [Visual authoring roadmap](engine/tools/blueprint/VISUAL_AUTHORING_ROADMAP.md)
- [Advanced widget authoring](engine/tools/blueprint/UMG_ADVANCED.md)
- [Audio authoring](engine/tools/blueprint/AUDIO_EDITOR.md)
- [Original Xbox target profiles](engine/tools/blueprint/TARGET_PROFILES.md)
- [Report an issue or suggest a feature](https://github.com/JayYardley/NexgenRedux-BlueprintStudio/issues)

Beta feedback is especially valuable when it describes a task that is difficult or impossible to achieve visually, a confusing workflow, a missing node, a regression or a hardware-specific problem. Include the beta version, platform, steps to reproduce, and a small project where practical.

## Built on Nexgen Redux

Blueprint Studio is a supplement to the native [Nexgen Redux engine](https://github.com/Team-Resurgent/NexgenRedux), not a replacement for it. Nexgen Redux supplies the rendering, scripting, UI, audio, platform and asset systems. Credit belongs to Team Resurgent and the upstream contributors for the engine and its original demos.

Read the [preserved upstream README](README-UPSTREAM.md) and [original engine documentation](https://team-resurgent.github.io/NexgenRedux-Docs/) for engine-specific information.

---

<p align="center"><b>Visual. Native. Reusable. Evolving.</b><br>Blueprint Studio remains in active beta — the tools, features and authoring experience will continue to change.</p>
