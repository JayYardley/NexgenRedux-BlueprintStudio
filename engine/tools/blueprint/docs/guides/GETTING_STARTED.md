# Getting started

[← All Studio documentation](../../README.md)

## 1. Get the editor

**Download:** pick a package from the [releases page](https://github.com/JayYardley/NexgenRedux-BlueprintStudio/releases), extract all of it, and run `nexgen-blueprint-studio`.

**Or build it.** First fetch the submodules:

```sh
git clone --recursive https://github.com/JayYardley/NexgenRedux-BlueprintStudio
cd NexgenRedux-BlueprintStudio
```

| System | You need | Then run |
| :--- | :--- | :--- |
| Windows | Visual Studio Build Tools with *Desktop development with C++*, and CMake | `"Build Studio.bat" --run` |
| Linux | A C++20 compiler, CMake 3.21+, `libx11-dev`, `libgl-dev` | `./build-studio.sh --run` |
| macOS | Xcode command line tools and CMake | `./build-studio.sh --run` |

You can also open the editor from the Nexgen Redux desktop menu, or start the engine with `nexgen --blueprint-studio`.

## 2. Make something

1. Studio opens on **My projects**. Choose **New project** and pick a starter.
2. The **Graph**, **Scene** and **UMG** buttons switch between logic, the level and the interface.
3. On a graph, right-click the canvas to add a node. Drag from one pin to another to connect them: white pins decide what runs next, coloured pins carry values.
4. Press **Play**. Press Escape to come back.
5. Save with **Ctrl+S**. **File → Export project** writes the game out as ordinary Nexgen Redux screen folders.

## Starter templates

Blank, First Person, Third Person, Cinematic Showcase, Flight, Rolling Ball, Segmented Health HUD, Bouncing Sphere, Redux Tiles, Digger, Lighting Lab, Physics Playground and Terrain Lab. A released build may have fewer than the latest source.

### My Blueprint (left side)

Events and functions are listed on top, variables underneath. Press **+** on a heading to add one. Click to open it, drag a variable onto the graph to use it, and right-click a row to edit or delete it.

### How starters are organised

Every graph has one comment reading `TITLE | what it does`. The project guide (Ctrl+H) is built from those comments, so your own graphs appear in it when you add one.

- `onEnter` only sets things up, usually by calling one function after another.
- Each function does one job (player, camera, weapon, one area of the level).
- Keep a note to one short line. Put the values worth changing in it.

## The events you build on

| Event | Runs |
| :--- | :--- |
| `onEnter` | Once, when the screen opens. Set things up here. |
| `update` | Every frame. Move things and read input. |
| `draw` | Every frame, after update. Draw the world and HUD. |
| `onSuspend`, `onResume` | When another screen covers this one, and when it returns |
| `onExit` | Once, when the screen closes |

Behaviours (reusable logic attached to an entity) have `start`, `update`, `onHit`, `onLeave` and `onGone`.

## Shortcuts

| Keys | Does |
| :--- | :--- |
| Ctrl+K | Jump to anything: graphs, menu items, actions, nodes |
| Ctrl+H | Project guide: what each part does, click to open it |
| Ctrl+Enter | Play test (Esc returns) |
| Ctrl+S | Save |
| Ctrl+Z / Ctrl+Y | Undo / redo |
| Ctrl+Shift+P | Floating panels |
| Escape (playing) | Stop |
| Ctrl+P / Ctrl+N (playing) | Pause / advance one update |
| Ctrl+R / Ctrl+O (playing) | Restart / profiler |

In the scene view, hold the right mouse button to look around, fly with W A S D (Shift goes faster), and press E to cycle the move, rotate and scale handles.

## When something goes wrong

- A compile error selects and centres the node that caused it.
- **Window → Output Log** shows compiler messages.
- A **Print to log** node shows which path your graph took.
- Keep a copy of your project before upgrading Studio.

## Making a game for the original Xbox

New projects already target it. The editor warns you as you work, and
**Tools > Check Xbox readiness** checks the whole project. See the
[Xbox guard](XBOX_GUARD.md).

## What it can't do yet

Studio is in beta and is much smaller than Unreal Engine. There is no behaviour tree editor for AI (see [simple game AI](EVERYDAY_NODES.md#simple-game-ai)), no built-in multiplayer replication, no material graph, and no free docking of every panel. The [feature register](../../FEATURE_REGISTER.md) records what is partial.
