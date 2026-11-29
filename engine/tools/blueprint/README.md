# Blueprint Studio

Make games for Nexgen Redux using connected nodes instead of writing every line of AngelScript by hand. Keep each job in a small function, reuse behaviours between entities, and organise graphs the way you like.

The native editor is being migrated into Nexgen itself. The older browser editor is retained in source as a reference during the migration. Games continue to run in Nexgen without the editor, Node.js or a new scripting engine. Studio is a supplement to Nexgen, not a replacement. See [Development rules](DEVELOPMENT.md) for what belongs in the editor and what stays in Nexgen.

## Getting started

**Native version 2 editor:** open Nexgen's home-screen engine menu and choose Blueprint Studio, or start with `nexgen --blueprint-studio`. A new Screen starts with onEnter, update, draw, onSuspend, onResume and onExit event graphs. Search the node library by API name or category; click a result to create it. Click an output then an input to connect matching types; Ctrl+click a pin removes its connections. Clicking a primitive input without a pending wire opens a typed value editor (string, boolean, int, uint, float, double). A wire takes precedence over the stored value; disconnecting restores it. Reset removes the override and falls back to the API default or required input. Input edits participate in undo/redo and document saves. Drag nodes to move them; select a literal or reference node and click its value to edit (Enter confirms, Escape cancels). Undo/redo covers structural and layout changes. Save as creates a named native JSON document in Redux's own files folder. Open lists saved .bp.json documents, and Save (Ctrl+S) updates a managed document only when the bytes on disk still match the last opened or saved version. Imported and recovered files require Save as, so their originals are never implicitly replaced. Drop a version-2 file to reopen it. Unsaved changes are checkpointed approximately every two seconds and before returning to Redux, play testing or normal shutdown. The next Studio launch restores a valid unsaved draft, which must be saved explicitly; verified manual saves clear the recovery snapshot. Recovery uses Redux's atomic file replacement service. Version 1 browser prototype projects are intentionally unsupported.

The catalogue contains 804 Redux API definitions and 144 native flow/value/event/variable/function/operator definitions. Variables are typed per-instance screen fields declared by naming Get/Set variable nodes; use the same name and type across event and function graphs. Initialize values in onEnter. Names must be identifiers; a name cannot have conflicting types. New function creates a named method with an editable typed signature; Call function nodes refer to that method, and recursive calls or deletion of referenced functions are rejected. Sequence executes its branches in order; Repeat evaluates its count once and caps it at 10000 iterations, with the index accessible only inside its body. Values returned from side-effecting API calls and out parameters are stored in execution-scoped temporaries. 174 optional API defaults are generated from the upstream reference metadata; a wire overrides a default.

Export project generates standard Redux screen folders containing main.as and screen.json for every screen after validating the generated scripts. Copy the child folders into media/showcase without overwriting unrelated screens, then restart Redux and choose the desired screen. Play test starts from the currently selected screen and supports navigation within an isolated temporary project registry. Escape returns to Studio. Preview uses a temporary Save and restores the original settings; it is not a security sandbox. Named projects own a separate asset directory; native project-relative paths work in preview and exported screen folders contain copied assets. Advanced behaviour composition, integrated deployment and Xbox packaging remain pending.

The remaining instructions below describe the legacy browser reference implementation, available separately in the source tree during migration, not the new native workspace.

The toolbar keeps Save, Compile and Play test close at hand. Open **File** for documents and exports, **Game** for scenes, assets and project tools, and **Development** for debugging and recovery. Graph appearance and image export are under **View**. Choose **File > Show all toolbar commands** to use the full toolbar instead.

1. For the legacy reference only, open `index.html` directly. The Arcade example is loaded for you.
2. Choose an event from **My Blueprint**. Events run when something happens in the game, such as entering a screen, updating a frame or hitting another entity.
3. Right-click the canvas to find a node, or drag a node from the library.
4. Connect white execution pins to decide what runs next. Connect matching data pins to pass values between nodes.
5. Select a node to edit its values in Details. A connected input uses the wire instead of its default value.
6. Click **Compile** to check your graph. Click an error to find the offending node.
7. **Save graph** keeps the editable Blueprint. **Export .as** saves the script Nexgen runs.

**Screen** blueprints control menus, levels and other screens. **Behaviour** blueprints contain reusable entity logic, such as movement, damage or pickups. Import a Behaviour into a Screen and use its Attach node to add it to an entity. Each entity has its own copy of the behaviour's variables. Imported components and parents are saved copies by default. Use Shared behaviours to keep one Behaviour definition for several screens.

## Share behaviours between screens

Open a Screen in a project and select one of its Behaviours. **Share in project** adds it to the project library. On another screen, open **Shared behaviours** and choose **Link to screen**. The normal Attach node is available on both screens; each entity still has its own variables and state.

Double-click a linked Behaviour to edit it. Returning to the screen or saving updates all linked screens. Undo or redo the editing session from that screen to undo or redo the shared change. The library lists which screens use each definition. Choose **Make local copy** if a screen needs to keep a different version, or remove its component to stop using it. An unused library entry can be removed separately. Replacing an existing definition or a different local copy requires confirmation.

The project file keeps the shared definition and its links. Screen copies are refreshed from the library when opened, checked or packaged. Individual graph exports contain independent copies so they work outside the project. Sharing changes the editor's source management, not how Nexgen runs scripts.

**Check project** reports compile errors and warns about missing files in literal asset-loading calls. A shared Behaviour can use the current screen’s own `asset:` files or shared `global:` files from the project library. Paths built from variables or other code and files referenced inside models or scene JSON are not checked by this warning. The warnings do not prevent packaging. Existing projects with local components continue to work.

## Keep graphs small

A good event graph should read like a short list of instructions. For a player, for example, Update might call `ReadInput`, `MovePlayer` and `UpdateAnimation`. Put the details in their own functions. Use named variables to keep values you need in another event.

- Click **+** beside Functions to create one. Choose the name, folder, return type and any inputs using ordinary fields. A value-only function returns a result without action wires.
- Double-click a function or macro call to open its graph. Use the back arrow to return.
- Shift-click nodes or Shift-drag empty space to select several nodes. Drag a selected node to move the selection. Use Details to align, space or group nodes.
- **Move to function** turns a self-contained chain of actions into a new function and leaves one call behind. Include its value nodes; the selection needs one incoming execution wire and at most one outgoing execution wire. The editor adds inputs for values already available before the first action, and a return pin if one captured result is needed outside the function. Include live value nodes in the selection so they are still read at the right time. Selections that cannot be moved safely are refused.
- Give a group a name, then click its heading to select its nodes. Double-click the heading to change its name and colour. Remove the group without removing the nodes.
- Assign functions or macros to folders from Layout. Click a sidebar section heading to fold it away. Use **Focus** for a larger canvas.

## Find and tidy your work

- Search the node library using words in any order, such as `camera space` or `Scene::spawn`. Matching native functions appear first within the best matching categories. Click a category heading to fold its list. Use the arrow keys and Enter to insert a result, or Escape to close the right-click menu. Native API nodes have a link to the original Nexgen reference in Details. Value-only functions hide action nodes, and a function cannot insert a call to itself from the library.

- **Find** (Ctrl+F) searches function names, folders, node names, comments and default values across the current Blueprint. Click a result to jump to it.
- Open graphs appear as tabs. Switch between them without losing your zoom and position.
- The minimap shows the whole graph. Click or drag it to move around. Hide it from **Tools** if you prefer.
- **Tools → Arrange whole graph** lays out the nodes from left to right, following their connections. Undo if you prefer your original layout. The arrangement never changes a wire or the generated script.
- Copy selected nodes with Ctrl+C and paste with Ctrl+V, or use Tools. Internal wires and complete groups are kept; outside wires are left behind. You can paste into another graph or Blueprint in the same editor session, provided its required variables and functions exist.
- Select a node and use **Hide unused data pins** to keep just connected pins and action pins visible. Show them again to add new connections.
- Drag the inside edge of either side panel to resize it. You can also focus the divider and use the arrow keys.
- Save or load your own colour and layout theme from Tools.

### Fold groups and edit functions

Use **Fold** on a group heading to hide its nodes behind one block. Its connected inputs and outputs stay visible, so wires to other groups still work. **Expand** restores the original layout. Groups can contain smaller groups; partly overlapping groups must be separated before folding. Search and bookmarks open a folded group when you jump to one of its nodes.

Select the entry node of a function and choose **Edit function inputs**. Add, reorder or rename inputs, or change the return type. Wires follow renamed inputs at every call in the Blueprint. Disconnect a pin before removing it or changing its type. Parent overrides, interface methods and bound dispatcher handlers must keep their required signatures.

**Graph image** saves the whole visible graph as an SVG, including folded groups, without toolbars or editor panels. Use it for documentation or sharing. **Panels** offers standard, swapped and details-only layouts. These are presets, not free-form docking.

## Make it look the way you want

**Layout** controls the canvas, grid, node colours, wire colours and styles, text size, node width, panel colours and widths. Choose a light theme or set colours yourself. Hide the grid, category labels, default values or results panel. Enable snap to grid for precise placement.

Select one node to set its display title, header and body colours, title colour and width. Its real function and pins remain the same. Keep custom titles meaningful so other developers can understand the graph. Reset a node's style to use the Blueprint defaults again.

Graph positions, groups, folders and appearance are saved with the `.bp.json` file. Changing those settings does not change the generated gameplay script. Focus and panel visibility are editor controls, not game settings. Layout controls the Blueprint editor. Use UI Designer to change the appearance of a game menu or HUD.

## Editing and recovery

- Select a variable or a local variable and choose **Rename** in Details. To rename a function or macro, open its graph and select its entry node. Calls, reads, writes and local event handlers follow the new name. Parent overrides and interface methods must keep their original names.
- Use the star beside a library entry to keep it in Favourites. Bookmark important nodes in Details and jump to them from **Bookmarks**. Bookmarks are saved in the graph, while favourites belong to this browser.
- Click a wire and use **Add bend** in Details. Drag the blue handles to route it around other nodes. The bends move with the output pin. Reset the route to return to the selected wire style. Bends are saved and can be copied with a group of nodes.
- **Save project** appears in place of Save graph when a project screen is open. Ctrl+S then saves all screens and assets. To save just one graph, choose **Export current graph** in the Project window.
- **Recovery** keeps a local copy of unsaved graphs and projects (including assets), checking every two seconds. Open the Recovery menu to restore, export or delete a copy. A check mark means the last copy was saved; an exclamation mark means storage is unavailable or a write failed. Copies are local to the browser and address you opened Studio from. Clearing browser data can remove them. Keep regular graph or project files as your main backup.

## Work on a project

Open a screen's Behaviour Components list and double-click a behaviour to edit it without leaving the project. Use **New behaviour** to create one directly in the screen. **Back to screen** returns to the screen graph. Save keeps the whole screen or project, including your behaviour edits. Undo from the screen can undo the behaviour editing session. Components in different screens are still separate copies; editing one does not change the others.

Use **Assets** to import files or folders into the current screen. Search by name or folder, preview images, audio and text, copy the asset path or export a file. For an unconnected string input, open **Use a project asset** in Details to choose a file without typing its path. The editor prevents duplicate or unsafe file paths and asks before replacing files. Model files can be stored and exported but are not rendered in the browser.

### Share files between screens

In Assets, switch to **Shared project files** to import files that every screen can use. The project chooses a stable folder name from its name when you first add shared files. Select a shared file from a node's asset picker or the UI Designer's image picker; the resulting path starts with `global:blueprint_`, for example `global:blueprint_demo/textures/player.png`.

The package includes these files once under `media/global/blueprint_<name>/`. Nexgen already understands `global:` paths; no engine changes are needed. Replacing a shared file keeps its existing path (including letter case) and affects every screen that uses it. **Copy to shared** copies an existing screen file without changing or deleting the original. Update any old `asset:` references to use the new shared path before removing the local file. Shared files and local files together count towards the 64 MiB / 4096-file project limit. Save the project to keep the library; individual `.bp.json` exports do not include media.

Removing a shared file asks for confirmation and lists known references. Check project warns about missing managed global files in supported literal graph calls and checks registered UI image, font and sound paths. Other engine-wide global paths, computed filenames and arbitrary references inside models or scene files are not fully validated. Asset imports, replacements and removals are not graph undo steps; keep project backups.

**Check project** checks the graphs in every screen and lists any errors before packaging. Projects with unfinished graphs can be saved and reopened; only packaging requires every screen to compile. Checking a project does not run the game or prove that assets are valid for Nexgen or the Xbox.

## Design a menu or HUD

Open **UI Designer** while working on a Screen. The starter menu is ready to edit, or choose **Example HUD**, **New blank page** or open a native widget JSON asset from the project. Select a widget in the preview or tree. Add children to a container, drag a widget to another container or use Move up/down to change the order. Edit its text, ID, size, padding, alignment and other properties. The preview offers widescreen and 4:3 shapes; it is an approximation, not the actual Nexgen renderer.

Use **Game theme** to edit colours, named styles, text sizes, borders, padding and appearances for focus, hover and other states. A widget can use a built-in style or one you create. More native properties, fonts, images and sounds can be set in the advanced JSON fields. Import images through Assets first, then select them in the widget's image field. The designer works with the same native JSON that Nexgen reads, so the layout and themes need no extra runtime.

For a button, choose a click function or create one from **Widget events**. The function receives the actual Widget reference; wire its pins into normal Blueprint nodes. Save and open the function to edit it. Toggles, sliders, fields and choices can use change functions; custom widgets and lists can use native draw and row functions. List contents and custom drawings are not simulated by the browser. Use `Ui::find` with a widget ID and the Widget nodes to change text, progress, visibility and other properties from your gameplay graphs.

- **Save page** saves native JSON and any new functions with the project. It can save a draft even if a function is unfinished.
- **Save + connect to screen** adds native theme/load nodes to On Enter and a draw node to Draw if needed. It appends to simple action chains. If an event branches, or has disconnected matching nodes, save the page and connect those nodes yourself. The automatic command does not remove or replace existing gameplay logic.
- Save the project with Ctrl+S. The normal game package includes the page and theme in the screen's assets. Undo and redo UI Designer saves and handler renames restore both graph and UI files. Renaming a function updates registered pages; unlink a handler before deleting it or changing its required types.
- Check project reports missing page/theme files, missing local and project-managed shared image/font/sound paths, and invalid widget handlers or theme properties. It cannot check every dynamic asset path or guarantee how a screen will look. To remove a registered page or theme, first remove the matching load/theme node, then remove the asset in Assets.

Use Play test to see the actual game interface in a desktop Nexgen build. The null-GPU native tests load a generated page and theme and verify that gamepad Accept executes the connected function. Full rendering, custom fonts and on-console UI performance have not yet been verified.

## Run a game

Use **Project** to collect screens and their assets. **Package** exports a ZIP containing the scripts and media folders. Copy the `media/` contents into an existing Nexgen release. The package is game content, not an engine executable or XBE. Save the project separately if you want to edit it later.

For a quick test of the Arcade example, export the script as `media/showcase/blueprint_arcade/main.as` in a Nexgen release. Add a `screen.json` beside it:

```json
{"title":"Blueprint Arcade","description":"Arcade example","category":"Blueprints","order":1000}
```

Run `nexgen --screen blueprint_arcade`. Add `--dev` to use Nexgen's script reload support. On Xbox, copy the screen folder into the same media location. Keep the editable graph on your computer. Use File → Import AngelScript to review and convert supported handwritten scripts into graphs.

Most scripts work with the existing engine. Interface messages use the new `Entity.behaviourAt(uint)` binding; rebuild Nexgen from this branch before running them.

### Cook a release package

Use the original [Nexgen Cook](../cook-ui/README.md) command to prepare images and sounds for desktop or original Xbox. Start the local bridge with the `cook` executable from a Nexgen Cook release (not the `nexgen-cook` window):

```sh
node debug_bridge.js --cook /path/to/cook
```

Open the bridge address, choose **File > Package**, then choose a cooked desktop or original Xbox release. This compiles the graphs, stages a snapshot of the media in a private temporary folder and invokes the existing native Cook tool. The download contains cooked media, normal scripts, metadata and the unchanged editable Blueprint sources. A failed conversion does not produce a package. Original source assets, existing game installations and the open project are never changed. Normal release/debug exports still work without Cook. You can combine `--cook` and `--preview-engine` when starting the bridge.

Models are copied unchanged in this integration: the native model importer can follow external file references, so use the existing Nexgen Cook window or command separately for trusted models and their dependencies before importing them into Studio. No second image, sound or model converter is included. Output paths are preserved; the internal `.cooked` marker is not packaged. Output is limited to 128 MiB of cooked media, with a two-minute limit per run.

For the same workflow without the browser:

```sh
node cli.js project Game.bp.project.json --out Game-xbox.zip --cook /path/to/cook --platform xboxog
```

Use `--platform desktop` for a desktop package. Cooked packages are release builds, not debug builds. Check the resulting game on the target hardware; cooking does not guarantee that its assets fit in console memory.

### Play test from Studio

To avoid exporting files by hand each time, make a separate copy of a desktop Nexgen release for testing. Keep its `media/showcase` folder. Start the local bridge from the Blueprint tools directory:

```sh
node debug_bridge.js --preview-engine /path/to/test-copy/nexgen
```

On Windows use the path to `nexgen.exe`. For a macOS app bundle use the executable inside `Contents/MacOS`. Put quotes around paths with spaces. Open `http://127.0.0.1:8765/`, choose **Play test**, select the starting screen and click **Run game**. This launches the desktop engine, not an emulator inside the browser.

While it is running, edit your graphs and choose **Update scripts** to send the latest compiled scripts to Nexgen's existing `--dev` reload system. Changes to assets, screen names or the list of screens need a stop and restart. **Stop** closes the test and removes the screen folders and temporary saves created for that run. The bridge refuses to overwrite any existing screen folder or the project’s shared media folder. Stop and restart after changing shared files. If the bridge is killed abruptly, leftover test folders may need manual removal; it will not delete them on the next run. Do not put irreplaceable files in test folders.

The launcher and script updates have been tested with a real local child process. A full Nexgen window, live game reload and platform-specific launches still need testing. The standalone HTML editor can be used without the bridge, but cannot start a game process by itself.

### Profile scripts

The Debug panel uses Nexgen's built-in script profiler. Install the normal exported `.as` (without node tracing), start Nexgen with its debugger enabled, then use **Attach for profiling**. Click **Start profile**, play the game, then **Stop profile**. The report shows the native sample counts for functions and script lines. Where the reported function belongs to the open Blueprint, click it to open its graph. Save the native report as JSON. These counts are script samples, not GPU timing or total CPU usage. Profiling is also available while graph debugging, but trace logging adds overhead.

## Import existing AngelScript

Open **File → Import AngelScript**. Choose a UTF-8 `.as` file (up to 256 KiB), or paste a script, and choose **Review conversion**. Studio shows the generated script and graph/node counts. If the local debug bridge has a native validator, **Check with Nexgen** compiles both the original and converted scripts. Open the converted graph only when you are happy with the result. The original source is retained in the saved Blueprint and can be downloaded from the import window. Keep your original game files as well.

This first importer supports one Screen or Behaviour class with scalar fields, normal event signatures, typed functions, simple assignments, scalar local variables in functions, arithmetic, comparisons, braced `if`/`else` blocks, returns and native calls with exact argument types. It uses the existing node catalogue and graph compiler. Names and source-line references are retained; the original text retains comments and formatting. A function call that has side effects is only supported as a standalone action. In strict mode the importer refuses unsupported syntax, unknown or ambiguous calls, implicit type conversions, constructors, includes, extra classes, loops, reference parameters and other unsupported features. It does not guess at missing logic or drop unsupported functions. A rejected conversion leaves the open graph unchanged. It does not import a complete folder or assets, or execute user code.

This is a reviewed conversion, not lossless round-trip editing or proof of equal gameplay. The regenerated script has a new layout and may differ in internal variables and debug information. Keep the original script and test the game before replacing it. Source-line references refer to the original import, not later graph edits. Full AngelScript parsing is not supported yet. For importing multiple screens and their files, see Import existing Nexgen folders; for mixed code and graphs, see below.

## Other tools

| Tool | Use it for |
|---|---|
| Variables and arrays | Health, score, inventory and other saved values |
| Branches, loops and delays | Decisions, repeated jobs and waiting |
| Macros | Reusing a small group of nodes with custom pins |
| Parent Blueprints | Sharing common functions and variables between classes |
| Interfaces | Sending a named message to an entity with a matching behaviour |
| Event dispatchers | Notifying several handlers on the same object |
| Tween / Timeline | Native Tween for simple changes; Timeline for multiple tracks and graph events |
| State machines | Idle, walking, attacking and other gameplay or animation states |
| Entity hierarchies | Spawning a player, weapon or other group of related entities |
| Scenes | Open the original Nexgen 3D editor, link Behaviours and manage scene files; simple 2D layout |
| Debugger | Pausing at a node and inspecting values while the game runs |

See [Advanced use](ADVANCED.md) for the detailed instructions and limits of these tools.

## Mixed AngelScript and graphs

In **File → Import AngelScript**, enable **Keep unsupported function bodies as AngelScript**. Studio attempts the supported graph conversion method by method. A method that cannot be translated keeps its original body and parameter names; it appears as Script in the graph list. Open it to read or edit the body, and call it from ordinary function nodes in other graphs. The original source is still available separately. The game uses ordinary AngelScript for both kinds of function.

The import still requires one Screen or Behaviour class with supported scalar fields and supported method signatures. Includes, other classes, constructors, complex member declarations and unsupported signatures are not imported. Some errors in the complete converted graph still cause the entire import to be refused. Handwritten bodies are not interpreted by Studio; check the original and result with Nexgen before using them. Editing a body checks its boundaries and graph structure, not AngelScript semantics. Class names, member names and method signatures are protected because handwritten code may refer to them. Automatic scene and UI wiring leaves handwritten events alone; add those calls in code. Keep original files and assets.

To turn an individual retained function into a graph, open it, edit its body if necessary, then choose **Review conversion to graph**. Studio uses the current body and the current class members, not the original file. The review shows the body and generated script; the optional native check compiles both versions. Unsupported syntax or an invalid Blueprint leaves the project unchanged. Convert only when satisfied, and use Undo to return to the handwritten body. The saved graph keeps the exact pre-conversion body; select its entry node in Details to export that text. Original source-line links are not reused for the edited body. Other graphs and the original imported source stay unchanged. Imported signatures remain protected, even after the last retained body is converted, because other scripts may still refer to them.

## Build and test

From this directory, with Node.js 18 or newer:

```sh
node bundle.js NexgenBlueprintStudio.html
node cli.js check examples/arcade.bp.json
node cli.js screen examples/arcade.bp.json --out /path/to/media/showcase/blueprint_arcade
node cli.js project examples/showcase.bp.project.json --out BlueprintShowcase.zip
node test_compiler.js
node test_scene_editor.js
node test_layout.js
node test_workspace.js
node test_polish.js
node test_organise.js
node test_game_tools.js
node test_playtest.js
node test_ui_design.js
node test_shared_behaviours.js
node test_shared_media.js
node test_scene_viewport.js
node test_native_scene.js
node test_node_library.js
node test_script_import.js
node test_mixed_script.js
```

No npm packages are needed. To run the optional browser tests, install Python Playwright and Chromium, then run `python test_browser.py` and `python test_layout_browser.py` and `python test_workspace_browser.py` and `python test_polish_browser.py` and `python test_organise_browser.py` and `python test_game_tools_browser.py` and `python test_playtest_browser.py`, `python test_ui_design_browser.py` , `python test_shared_behaviours_browser.py` and `python test_shared_media_browser.py`, `python test_scene_viewport_browser.py` and `python test_native_scene_browser.py` and `python test_profile_browser.py`, `python test_node_library_browser.py` and `python test_graph_performance_browser.py` and `python test_command_bar_browser.py`. Set `CHROMIUM_PATH` if Chromium is installed outside Playwright's usual location. The recovery test uses real browser storage by default; `BLUEPRINT_MOCK_STORAGE=1` checks its UI with a simulated storage backend on restricted test hosts. Actual storage across a browser restart has not been verified on this branch.

The 804 engine API definitions are based on Nexgen's script reference. The compiler checks data types and graph structure; the native engine compiler checks the resulting AngelScript. Neither check guarantees that all assets are present or that a game performs well on real hardware.

## Build a scene

Open **Scenes** while editing a Screen. For 3D, choose **Open in Nexgen** to use Team Resurgent's [original scene editor](https://github.com/Team-Resurgent/NexgenRedux-Media/tree/main/media/showcase/editor). Studio does not have a second 3D renderer. Nexgen already handles models, terrain, lights, sky, water, roads, triggers and play modes, with a right-mouse fly camera.

Start the local bridge with `--preview-engine` pointing to a dedicated desktop Nexgen release that includes the media and original editor (see Play test above). Studio opens a temporary copy of the original showcase with your project files and isolated saves. The original editor is never overwritten. Conflicting file names are refused.

In Nexgen, hold the right mouse button and use the movement keys (W/A/S/D with the default bindings) to fly. Move the mouse to look, use the wheel to move in and out and middle-drag to pan. Save the level there, then choose **Import saved scene** in Studio. Select a named object in the list to connect its Behaviour or pick a project asset. Advanced native JSON remains available when needed.

Dropped files referenced with `own:` are brought back from the isolated saves folder and given project-local `asset:` paths. Self-contained models and common image/audio files are supported; use [Nexgen Cook](../cook-ui/README.md) for models with external dependencies. Other scenes created during the native editing session are not imported. If collection fails when Nexgen closes, the bridge keeps its scene and saves folders and reports their paths in the play-test log instead of deleting them. Keep a saved project as a backup; the original editor may normalise scene properties.

**Save to project** stores the native JSON and imported files. **Save + connect On Enter** also adds the native load node. Undo in Studio restores the changed files and graph together. The scene dialog also has local undo and redo. For manual editing, import/export JSON; the editor lists only scene JSON assets, not unrelated widget or theme files.

For 2D, Studio retains a simple layout for placing rectangles, discs and image bounds in native scene files. It is not a game renderer. Use native `prefabs` and `children` in scene JSON for reusable 2D objects. The existing `Scene::spawn(prefab, position)` node offers a picker for prefab names in project scene files; load the file with `Scene::load` first. Blueprint hierarchy templates remain available for graphs that need separate output pins for named children, and existing templates still work.

### Use a full level in a graph

A file made by the native editor can contain terrain, roads, sky, triggers and a HUD. `Space::load` creates entities only; it cannot run those extra features. **Save + connect On Enter** chooses **Load level** for a full native level. This uses the existing `Level` class from `global:scene.as`; it does not add a new level runtime. Existing plain 3D scene files still use `Space::load`.

The Native level nodes include Update level, Draw level HUD, Find level entity, Is level object on, Set HUD number/text, Show/Hide level entity and Clear level. Wire Update level to Update's dt and an optional player reference; it returns the next scene and arrival when the player enters a way out. Draw the space, then Draw level HUD using the Draw event's canvas. Studio creates these calls for empty Update/Draw graphs; it leaves existing graphs alone. If a basic Space load node already uses this file with default position/streaming and no data connections, Studio can replace it in place after confirmation. More complicated connections must be updated manually. Check project warns about rich levels connected to `Space::load`.

Generated scripts include the original `global:scene.as` and need the Nexgen media containing that script and `global:ai.as`. The local native compiler can read both from the configured desktop test copy. The test suite checks the emitted calls against the helper's method signatures, not the full helper's runtime. The original editor and actual graphical level rendering still need to be tested in a complete desktop release.

## Current limits

Studio uses the original editor for visual 3D editing; the native launch/import workflow has been tested with a substitute desktop process, not a full rendered Nexgen release. Timelines cannot yet be controlled from other graphs. Dispatchers work within one object, and there is no automatic network replication or remote procedure call system. Graph debugging uses Nexgen's existing debugger and currently highlights the active graph only. There is no skeletal blend-tree editor.

Linux headless tests and Chromium tests have been run. Windows, macOS, RXDK builds, graphical rendering and real Xbox gameplay are still unverified for this branch. No rebuilt XBE is included.

### Platform-specific nodes

The Xbox, Xbox 360, Xbox One, Windows, Mac and Linux categories expose Nexgen's own platform APIs, including temperature readings, console controls and desktop integration. Use the corresponding **Get available** node before platform-only operations. On other platforms, the original engine supplies the documented fallback values or no-op behaviour. These calls are not emulated by Studio.

Studio rejects a connection that would create an execution or data cycle before changing the graph. Use a loop node for repeating actions and a variable for retaining a previous value.

## Import an existing Nexgen project folder

Choose **File > Import Nexgen folder**. Select a single screen folder, `showcase`, `media`, or a project folder containing `media/showcase`. Studio lists the screens and checks which scripts can be converted with the current AngelScript importer. Review the generated code, then tick the screens you want to convert. At least one screen must be convertible and selected. Unchecked screens are kept as original files, even when they contain unsupported classes or includes.

The original files are never written to. The project retains screen metadata, assets, extra script files and selected `media/global` files under their original paths. The unconverted main script of each edited screen is kept in the package's `blueprints/` folder as an exact backup. Other files outside supported folders are listed as excluded. Limits are 128 screens and 64 MiB / 4096 files, including original source backups. Screen IDs must follow the existing Studio ID rules.

The project window lists unconverted screens separately and lets you export their original files. They are packaged unchanged, not compiled, edited or traced by Studio. Converted screens still need native compilation and gameplay testing. Play test can start either converted or original screens. It stages original screens and imported global files at their native paths in the dedicated test copy, with isolated saves. Any existing screen or top-level global file or folder (even a case-only match) is refused before staging; Studio never merges into an existing folder. Use a clean test copy or install a package manually if paths conflict. Update scripts only replaces generated Blueprint main scripts; changes to original scripts, dependencies, metadata or assets require a restart. Stop removes newly staged files and folders. Native scene editing still requires a manual setup for projects with imported global files. A complete project with no convertible screen, arbitrary directory layouts, and conversion of multiple classes or include chains are not supported yet.

To test the Cook integration with the actual native executable, set `NEXGEN_COOK` to its absolute path and run `node test_cook_package.js` and `python test_cook_browser.py`. The browser test can use `BLUEPRINT_FORWARD_HTTP=1` on a restricted host; that forwards the request through Python to the real local bridge.

Native regression coverage includes a simulated mouse/keyboard authoring session through the actual workspace on Redux's null GPU, including node insertion, typed pin entry, save, preview and external-file conflict recovery. Desktop CI also starts the native window independently of the runtime test outcome.

Compiler diagnostics select and centre the failing graph node. Generated executable statements have an editor-only source map; AngelScript compile/runtime errors with a known generated section and line can highlight the corresponding action node. This is diagnostic navigation, not a live breakpoint debugger. Exported scripts remain ordinary AngelScript.

Built-in typed operations cover arithmetic, comparisons, integer remainder, signed negation, boolean logic, string concatenation/equality and explicit conversions between numeric types. The compiler consumes operator metadata from the same catalogue as the editor; expressions cannot be supplied as arbitrary script text. Integer division by zero and invalid conversions retain ordinary AngelScript runtime semantics.

Multi-screen projects: New screen adds six lifecycle graphs with a unique screen ID. Functions and variables are local to each screen. Select an event graph to start play testing from that screen; Screens::push/replace/pop/home operate within the project's temporary screen registry, without exposing the original Redux home. Export project writes one ordinary Redux screen folder per screen into a new export directory. Copy the child folders into media/showcase without replacing unrelated screens. The default screen ID is `Screen`; additional IDs are lowercase. Assets are copied from the project's dedicated screen asset folders. Delete screen is undoable; inline and wired literal navigation references prevent deletion; compilation rejects unknown constant targets. Dynamic string targets cannot be statically verified.

Reusable behaviours: New behaviour creates start, update, onHit, onLeave and onGone graphs. Owning entity is available throughout a behaviour; Collision partner is available in hit/leave. Variables and functions are scoped to each behaviour instance. Use Attach behaviour in a screen graph, connect an Entity@, then choose the behaviour name in Details. Every screen module includes the shared generated Behaviour classes. Attachments from inside behaviours are intentionally not yet supported. The original World owns lifetime and collision dispatch; no new component runtime is used.

Play test now validates every generated screen module before entering the temporary project, so an invalid script on a later level is reported immediately rather than during navigation. Behaviour regression coverage exercises real native collision dispatch and independent state for two entities.

Typed function signatures: select a function graph and click Signature. Use `int(amount:int, bonus:int)` or `void()`. Up to eight named parameters appear on the Entry outputs and Call function inputs; non-void calls produce a result pin. Return terminates the function and requires a matching value for non-void functions. Every execution path in a non-void function must return. Signatures are saved, undoable, and incompatible changes are rejected until affected connections/values are removed. Supported types are bool, int, uint, float, double, string, Vec2, Vec3, Color and Entity@. Calls use ordinary AngelScript methods, not shared temporary variables.

Branch now has a continuation (then) pin: after either non-returning path, execution continues there. Return ends the containing function, including when inside a branch, sequence or repeat. A non-void function is rejected if any path could fall through, and connected continuations after unconditional returns are diagnosed instead of silently ignored.

## Native project assets

Save as creates a unique project asset directory under Redux's own files folder. Choose a screen graph, click Assets, and drop native files into the window. The browser displays their `asset:` paths and the physical folder relative to Redux's saves directory. Names must use portable lowercase letters, digits, underscores, hyphens and dots. Existing assets are not overwritten by importing. Use Refresh after adding nested folders manually. Native scenes saved by the original Scene editor can be imported as JSON without translation, then loaded through the corresponding Scene/Space API nodes. Preview uses those project files and ignores saved JSON overlays; writes are suppressed by the read-only preview save. Export copies the complete visible asset tree before publishing manifests. Save as clones the asset files so copies do not share writable directories. Keep the .bp.json and its referenced asset root together when moving a project. Asset edits are filesystem changes, not graph undo operations. Limits: four nested asset subfolders, 1024 directories and 4096 files per screen, 64 MiB per file and 256 MiB per screen copy; hidden files are excluded by native platform listing. This is not an asset cooker; use the original Cook tool for conversion.

## Original scene editor inside Studio

Save a named project, select a screen, open Assets and choose Scene editor. Studio launches the original installed Redux scene editor script and theme, using the selected screen's native asset directory. A new scene starts empty; existing scene.json and scenes.json are validated and reused. The original scene editor's Save button writes project scene JSON directly and retains a hidden previous version. Escape/Start opens a return confirmation; Enter/A returns to the same asset browser, while Escape/B keeps editing. Save before returning. The original scene editor's Scenes, terrain, object placement and Play tools are unchanged. Files removed from the scene list are preserved on disk; a later save may replace a numbered scene and retain its previous version. Imports of common model, picture and sound formats are organized into `asset:model/`, `asset:picture/` and `asset:sound/` respectively so the original editor can discover them. Import through Studio before opening the editor; loose own: files and dropped files are not offered in the project scene editor, to avoid machine-local references. Existing imported scenes may still contain external references and need review. The project uses the installed tool's global assets; no separate renderer, scene schema, or scene runtime was added.

### Loading authored scenes from graphs

The Level category contains 15 nodes using Redux's existing `global:scene.as` helper. Connect Load native level in onEnter and set file to `asset:scene.json`; connect Update native level in update and wire Delta time to dt (who, shot and shotAt are optional). Use Space::draw and Draw level HUD in draw. Level nodes also expose named entities, arrivals, triggers, visibility, HUD values and messages. The compiler adds the original include and one Level instance to only those screens using Level nodes; compile validation uses the same include resolver as the screen manager. This preserves terrain, roads, triggers and other scene-helper semantics rather than implementing another loader. Level events can be added from the toolbar.

Click Level events on a screen graph to add the optional onLevelTouch and onLevelAgent graphs. The compiler binds the original Level delegates before onEnter runs and releases them onExit. Level event name, Trigger visitor and Agent event nodes expose the native callback arguments. These callbacks execute synchronously inside Level.update, so loading, clearing or recursively updating the Level is rejected in callback graphs and functions they call; set a variable to request a transition after update instead. Attach behaviour to named level entity resolves the currently spawned entity through Level.find, attaches a native behaviour, and returns false for an absent or dead entity. Run it after Load native level (or after the entity is shown). It is an explicit attachment, not an automatic respawn binding.

Both attachment nodes expose a boolean result and evaluate the entity only once, returning false for null or destroyed handles instead of attempting a call on them. Agent callbacks additionally reject Level show/hide, including indirect calls, because those operations can modify the Crowd while it is updating. The Level events toolbar button navigates to existing trigger events when they have already been added.

## Native execution trace

Trace on enables Redux's existing ScriptDebugger statement watcher locally, without opening a network port. Select an execution node and click Watch to mark it; the mark is saved and undoable, and never changes generated code. During Play test, a watched statement records a scalar snapshot and requests a pause at the next safe update boundary. Ctrl+T can also request a pause. The graph is read-only while paused; Continue resumes, Step update executes one fixed update before pausing again (preserving its first mapped statement sample, if present), and Stop preview returns to editing. Recent statement locations and scalar locals/instance fields are copied from the real VM, not evaluated by a second interpreter. The displayed snapshot precedes the sampled statement; subsequent statements may already have executed before the safe pause. The trace is bounded (32 locations, up to 128 samples per update and 24 scalar values per snapshot). It does not suspend inside a native draw or callback, inspect complex object graphs, or replace Redux's TCP debugger for exact statement breakpoints and step-in/out. Local trace and external debugging cannot run simultaneously.

Frame-boundary pause does not run game update or draw callbacks while the graph inspection view is open. Continue restores the previous input pointer/typing preferences; any mouse capture released to inspect a graph must be reacquired by the game. The first watched sample is preserved rather than being displaced by later statements in the same update. Watches on pure data nodes are not offered because those expressions can be inlined without a distinct statement.

## Import existing AngelScript

Drop a standalone `.as` file outside the Assets browser to convert it to native editable graphs. Studio validates the original and generated scripts with the installed AngelScript engine before replacing the current clean document. Save as creates a new project; the source file is never overwritten. The first conservative importer accepts one `class Name : Screen` with standard void lifecycle methods, uninitialized primitive fields, exact typed native API calls/properties, supported primitive operators and explicit numeric casts, full vector/colour constructors, braced or single-statement if/else bodies (including else-if chains and nested conditionals), and uniquely named typed reusable methods. Custom calls may be standalone statements or the entire right-hand side of an assignment or return; nested or compound custom calls are deliberately rejected. Fields may appear before or after methods. Explicit `this.field` references bypass method parameters of the same name; `this.Method(...)` supports the same complete-value and standalone-call forms as unqualified methods. Implicit conversions, unsupported overloads, uninitialized local declarations, overloaded methods, additional classes, includes, arbitrary loops, initialized fields, and other unsupported syntax are rejected with a diagnostic; no statement is silently discarded. It is not a general AngelScript decompiler or a whole-project importer. If a portable lowercase source name such as `original.as` has a companion `own/original/asset/` directory, Studio copies that entire bounded tree into the new project's private asset root, retaining relative paths and binary bytes. Other assets must be imported separately; arbitrary include and dependency resolution is not supported. Imported graphs remain ordinary native v2 documents. Automatic import layout places execution nodes in source order with typed value dependencies in adjacent columns sized for their pins.

Capture value nodes preserve a typed value at an explicit execution point, including primitive, vector, color and Entity@ types. Their results are available only after the capture and within its execution scope. They are named for readability, not persistent instance fields. The importer accepts initialized locals of these types, including direct namespace action results such as Save::get and Scene::spawn. It rejects shadowing and unsupported assignments rather than changing semantics. A direct function or action call must constitute the whole assignment/return value; expressions with embedded actions are not hoisted. This preserves the value at declaration instead of re-evaluating getters later.

Assign local nodes accept a dedicated typed local-reference pin from Capture, not an ordinary value or inline literal. They update the captured storage within its original execution scope, including from nested branches. The importer supports ordinary local assignments, explicit Entity@ handle reassignment with `@`, same-type compound arithmetic on locals and primitive fields, and standalone prefix and postfix increment/decrement. Capture's result reads the current local value; use another Capture to preserve a separate snapshot. The compiler rejects assignments before declaration or outside the declaration's branch. Compound property assignments and parameter reassignment remain unsupported.

Reverse conversion also supports braced or single-statement `for(int i=0; i<N; ++i)` or `i++` loops, where N is a literal decimal integer between 0 and 10000. Nested loops and mutations of outer locals are supported. Each loop becomes the original bounded Repeat node and uses its typed index output. Inclusive literal bounds (`i<=N`) are accepted when the resulting count is at most 10000. Standalone lexical blocks are supported without leaking local names. Nonzero starts, dynamic limits, index mutation, break/continue and index shadowing are rejected rather than silently changing the original execution count.

Recovery safeguards: a damaged or unreadable recovery file is not overwritten by the next autosave. Studio first copies and verifies its bytes in a uniquely named `own/blueprint-recovery-damaged-*.bak` archive. If the original cannot be read or the archive cannot be verified, automatic checkpointing is deferred; the current draft remains in memory and can still be saved as a named project.

If the recovery file changes externally after Studio reads it, Studio compares the last known bytes before overwriting or clearing it. Changed nonempty drafts are archived in a unique `own/blueprint-recovery-conflict-*.bak` file before replacing them, while saving a named project leaves an externally changed recovery file untouched. This is sequential conflict protection, not a guarantee against simultaneous writers; avoid running two Studio processes against the same save directory.

Studio now acquires an operating-system-backed exclusive authoring lease on `own/.blueprint-studio.lock` before opening. A second Studio using the same directory is refused; separate save directories are independent. The lock is released when Studio closes or the process terminates, including forced termination. Do not delete the lock file while a process is running. This is cooperative protection for Studio instances, not a lock against arbitrary external tools. The earlier advice about simultaneous Studio writers is superseded by this lease.

The dedicated Native Blueprint CI workflow also builds and runs the native document/runtime suites on Windows x64 and macOS (in addition to Linux). A portable subprocess test checks exclusive authoring leases, independent directories, forced process termination and normal release using the actual executable and null GPU. Full interactive desktop automation currently uses Linux/X11; passing the portable test does not establish Windows/macOS GUI interaction coverage.

The Linux X11 operational suite also resizes the actual application to a non-16:9 window, edits via scaled mouse coordinates, verifies undo clears a clean-state recovery draft and redo recreates it, and launches/returns/reopens Studio using the ordinary Redux menu rather than only the command-line flag. A failed deferred menu launch returns to the engine menu and displays the existing launch-failure message.

The real-window suite also creates a new graph from an empty document, searches the node library, connects execution pins, enters typed values, saves and checks the exact persisted graph, rejects an externally changed project on Save, preserves both versions via Save As, and exports and playtests the authored result. The existing engine runtime test additionally checks that the generated Save action executes against isolated preview state.

The status bar shows whether graph edits are saved, protected by a verified recovery checkpoint, or pending. Failed recovery writes remain visible instead of only appearing in logs. Returning to the Redux menu is refused while dirty edits cannot be checkpointed; retry after fixing storage or use Save As. This cannot prevent loss if the operating system forcibly terminates a process before a successful checkpoint.

Recovery protection is revalidated at the checkpoint interval even without graph edits, and again before leaving Studio. If a verified checkpoint is removed, Studio recreates it; if replaced, it preserves the conflicting file before restoring protection. The unchanged-graph path reads the checkpoint but avoids reserializing or rewriting it. The status indicator reflects the most recent verification, not an instantaneous filesystem monitor.

Desktop drag-and-drop now preserves existing files for all Blueprint document drops and for other files dropped during an active Studio session. Reserved managed/recovery names are staged with an `import-` prefix, collisions use numbered names, and byte-identical drops reuse the existing file. POSIX publishes a completed temporary file without replacing its destination; Windows uses fail-if-exists copying. A renamed source import may require placing companion assets under the renamed source stem. Non-Blueprint drops outside Studio retain the engine's existing behaviour.

The dedicated native CI suite includes a real-filesystem drop test on Linux, Windows and macOS. It calls the actual platform staging implementation, verifies binary preservation of recovery and managed files before a lease is taken, collision numbering and identical-file reuse during a lease, near-limit filenames and lease release. It uses an isolated temporary directory and does not need a window or TestPlatform.

Open now lists saved projects first, then recovery archives and standalone AngelScript files already placed in `own/`. Selecting a valid archived draft restores it as unsaved work with a fresh checkpoint and requires Save As for a named project; the original archive is never modified. Invalid archives remain untouched and report the validation failure. Selecting source uses the same validated reverse-import path as drag-and-drop, including the exact matching companion asset folder. This does not guess associations between differently named source and asset folders.

Multi-screen native project import: place a folder such as `own/project-demo/` containing `intro/main.as`, `level/main.as` and their optional respective `asset/` subtrees. Select PROJECT FOLDER in Open. Native export folders (`own/bp-<timestamp>-<sequence>/`) are also recognized directly without renaming; this is a source conversion, not a lossless restoration of the original Blueprint graph. Screen IDs must be valid native lowercase IDs or the canonical initial `Screen` ID used by native Blueprint exports (`main` is supported and imported first when present; lowercase `screen` remains reserved to avoid case-insensitive collisions with `Screen`); every immediate subfolder must contain a supported standalone Screen script. Up to 10 screens and 64 graphs are accepted, with existing asset size/path limits applied across the import. Static screen navigation is checked against the imported screens before replacing the current document. Original files are not changed, graph/asset import is staged and verified, and Save As creates a named project. This is a conservative folder convention, not full arbitrary Redux project import: original `screen.json` files up to 64 KiB with a valid nonempty title are retained byte-for-byte in the native document and exported unchanged (including custom fields); absent manifests receive generated defaults. Play preview uses the generated or preserved manifest title, description, category, demo instructions, duration and order, with the existing runtime field limits; screen listing is ordered by order then title without changing the selected start screen. Metadata is not yet editable inside Studio. An optional `_global/` sibling of screen folders is copied as private shared assets, with the same cumulative import bounds. Save As and export retain it; play preview resolves matching portable `global:` paths from this private tree first and falls back to installed global media for missing files. The original scene editor continues to use installed global media. For standalone exported projects, install the contents of `_global/` into the target media/global directory after checking for conflicts, not as a screen. Source import resolves portable `asset:` and `global:` AngelScript includes from the screen companion assets, staged `_global` tree and installed global media (in that priority for global paths). Nested and duplicate includes are supported up to 32 files, five nested levels and 512 KiB expanded source; missing, cyclic and unsafe paths fail before document replacement. Included code must still fit the supported graph language. Non-overloaded standalone functions with supported typed signatures and bodies are converted into editable owner-local function graphs, including forward references and calls between helpers. They cannot access Screen fields, use `this`, call instance methods, or collide with instance member/lifecycle names. The conversion lowers these functions to Screen methods, not a separate shared graph library. Sources and project folders can also convert native Behaviour classes with supported lifecycle callbacks, collision arguments, primitive fields and owner-local functions. Explicit primitive field declarations (including unused fields) and exact typed literal initializers are preserved on the owner lifecycle graph and emitted at object construction, not on lifecycle entry. Expressions in field initializers remain unsupported. Imports support mutable primitive module variables with exact typed literal initializers, shared across Screen methods, standalone helpers and Behaviour instances in the same native module. Global get/set nodes are editable. The native Variables dialog supports explicit primitive declaration creation, initialization, rename and unused declaration removal with undo/redo. Select a graph, open Variables, select an existing or inferred primitive field or use the new instance/module buttons, choose the type and optional initial value, then Apply. Scroll through the complete declaration list. Referenced type changes and deletion are rejected. Strings are plain text without quotes. The persistent My Blueprint variable list beside the graph supports scrolling and dragging a named variable onto the canvas, then choosing Get or Set. Placement uses the exact scoped declaration and is one undoable operation. Drag either pin to a compatible opposite pin or to empty graph space for a searchable contextual menu. Right-click the canvas without dragging to open the general add-node menu; right-button dragging still pans. Contextual search lists named functions, their typed arguments and results, named primitive variables, and individual matching pins. Selecting a result places and connects it in one undo operation. Exact matches precede lossless numeric conversions (int, uint or float to double), which insert a visible cast node; other conversions require an explicit cast. Multi-screen imports retain independent per-screen module variables. Behaviours imported alongside globals are scoped to that screen module; attachment references cannot cross module boundaries, and conflicting scoped classes are renamed rather than deduplicated. Older single-screen global documents migrate dependent Behaviour scopes on load. Behaviour class names and generated class names are mapped by the native compiler; Direct `entity.add(BehaviourName())` statements on typed entity receivers import as editable direct-attachment nodes, preserving the original unguarded call (the existing guarded attachment node is unchanged). Multi-screen import deduplicates structurally identical same-named independent Behaviour graphs and deterministically renames conflicting classes, remapping attachment references. Classes with Behaviour attachment dependencies are conservatively kept separate when names collide. Imported Behaviour graphs are project-wide definitions, as in the native graph compiler. Constructor arguments and stored Behaviour handles are not yet supported. Other class types and non-primitive global variables remain unsupported. External dependencies, unsupported language constructs and reserved IDs are not migrated automatically. Install exports into a separate Redux project rather than overwriting the installed showcase, especially when the exported project has its own `main` screen. A failed copy may leave an unused fresh asset directory.

### Graph organisation

Use Shift+click on node bodies for multi-selection and the Layout menu to arrange a graph, align selected nodes, or create a named comment group. Comment group headers can be dragged to move their members, clicked to rename, or Ctrl+clicked to remove the group without deleting its nodes. Ctrl+right-click near a wire adds an editor-only routing point; drag it to reposition or Ctrl+click it to remove it. Up to 16 points per link, 128 non-overlapping membership groups per graph. Automatic arrangement uses topological columns and resets manual wire routes; Undo restores the original layout. Comments and routing points are optional v2 metadata and do not change compiled logic. Groups do not nest and alignment does not automatically distribute nodes.

### Reusable function graphs

Select a connected execution region and its expression dependencies, then Layout > Collapse to function. The source selection is replaced by a call, with up to eight distinct typed stable inputs and one executed return value inferred from crossing wires. Selection, rewiring and new graph creation are atomic and undoable. Include whole comment groups. Live external expression getters, event/return nodes, partial branching/loop/sequence regions, mutable local assignments, multiple execution boundaries or multiple returned values are rejected rather than changing semantics. Layout also supports function rename (updates call references), duplication, opening the selected call, and returning to its caller. Complete branch, repeat and sequence regions can also be extracted when all nested bodies are included, with a single outer continuation and no data return. Layout > Convert to inline macro converts a void reusable graph without return nodes into an inline expansion; existing call sites remain connected. Arguments are evaluated once, each expansion has its own lexical scope, and recursion, expansion depth and generated source limits remain enforced. Macro nodes share function signatures and owner scope; multi-exit macros, returned values and cross-owner libraries remain unsupported.

### Trace history inspection

During a frame-boundary trace pause, scroll/select recent statement samples to inspect their copied primitive fields, globals, locals and bounded native call stack. Switch between sampled values and stack; Focus node centers the selected node in the graph above the trace panel. Directly observed consecutive execution links are highlighted. These are historical samples, not a live suspended context or statement-level stepping. Step update retains its frame-boundary semantics. No VM pointers survive a callback.

### Array variables

Native instance and module declarations support empty arrays of int, uint, float, bool, string, Vec2 and Color. The variable editor exposes these types; drag a named array onto the graph as a Get node and connect its typed target to Length, Get element, Set element, Append, Remove at, Resize or Clear. Native AngelScript bounds behavior is preserved. Reverse import supports `array<T>` and `T[]` fields, `.length()`, `.insertLast(value)`, `.removeAt(index)`, `.resize(size)`, indexing and element assignment; int indices and sizes use visible uint conversion nodes. List/size initializers, local arrays, arbitrary array expressions, array parameters/returns and whole-array assignment are not supported by this initial model.

### Camera orbit: first 3D Blueprint exercise

Open [examples/camera-orbit.bp.json](examples/camera-orbit.bp.json) in native Studio (copy into the application's own directory). It creates a colored floor and cube without external models or script files. On Enter: Spawn 3D floor plane → Spawn 3D box. Update: elapsed = min(elapsed + Delta time, 8). Draw: Orbit position around (0, 0.5, 0) with radius 6, relative height 2, turns = elapsed / 8 → Space camera (look at the same center) → Space draw. The camera makes one full revolution and stops. The example is 17 nodes across the three populated graphs, including event entries, and 15 wires. The original catalogue required manual shape enumeration and trigonometry; the new general-purpose primitive and orbit nodes avoid that overhead while leaving time and look-at behaviour editable. Primitive nodes expand into native Space spawn / name / size / shape calls; they create visual objects, not collision bodies. Runtime tests author the graph from scratch via document operations, check native object geometry and projection at quarter turns, and verify the stationary endpoint. The X11 exercise opens, previews and captures screenshots of the same editable project on the actual renderer.

#### Simpler version: Timeline

[examples/camera-orbit-timeline.bp.json](examples/camera-orbit-timeline.bp.json) is the same scene with 11 active nodes and 10 wires, no user-managed elapsed variable, and one duration value. A reusable Update-only Timeline node owns a per-instance clock, exposes progress (0–1), elapsed seconds and finished, and supports loop and reset inputs. Delta defaults to the Update event delta; a nonpositive duration completes immediately, a reset starts from zero, and a looping timeline wraps. The camera consumes progress directly in Update, and Draw renders the scene. The initial sample is zero before advancing the clock, so the first frame starts at the exact initial orbit location. The shared native runtime test runs both versions. Timeline output values are execution-ordered and cannot be read from other graphs or before execution.

The real X11 authoring exercise also starts from a blank native Studio workspace, adds all eight non-entry nodes using right-click search, sets the scalar inputs through actual pin clicks, drags all ten connections, checks checkpointed graph structure, exports AngelScript, and launches the resulting project. Its artifact contains the GUI-authored Blueprint and exported source alongside native screenshots. No handwritten game script is injected into this authoring run.

### Timed camera action

[Camera Orbit - Timed Action](examples/camera-orbit-timed.bp.json) uses seven active nodes (including lifecycle entries) and four wires. On Enter spawns the floor and cube. Update executes Orbit camera around entity (timed), which resolves a named entity on every update, uses its live position and advances an internal Timeline. Draw executes Render 3D scene, with implicit Canvas. Set name, radius, height, duration, signed turns, FOV, looping and reset on the orbit node; its optional progress, elapsed, finished and found outputs can drive other logic. Missing/dead targets leave the current camera unchanged, while the Timeline continues. A minimum positive radius avoids a degenerate look-at. These are reusable native compiler operations, not special cases for the example. The low-level and Timeline examples remain editable alternatives. All three share the native runtime and X11 renderer evidence harness.

Both simplified variants can also be authored from a blank native workspace using the X11 harness `--author`. It inserts nodes through the native right-click palette, edits literal pins, drags connections, validates checkpoint topology, exports actual script and records the authoring operations as JSON. The Timeline variant requires 8 insertions, 10 wires, 5 value edits and 2 graph switches; the timed action requires 4 insertions, 4 wires, 3 value edits and 2 graph switches (excluding save/export/play and pointer gestures within each operation).

### Direct component editing and target selection

Click an unwired Vec2, Vec3 or Color input pin to edit its individual components, initialized from its current literal or recognized constructor default. Click a component or Tab to focus it, type a replacement, then Enter to apply all components as one undoable change. Reset restores the native default. Component literals are validated as finite typed floats and emitted as constructors, never executable document strings. This avoids Make Vec3/Color nodes for constant values; dynamic values still use wires. The timed camera target name editor lists known constant names of primitive spawn nodes in the same owner, with scroll and click selection. This list is an authoring hint, not a runtime object browser; dynamic names or externally loaded scene entities may still be typed manually.

The timed GUI exercise also explicitly edits the cube position and RGBA color using the new component controls, then selects Cube from the camera target picker. Its operation report therefore includes two additional optional value edits (15 operations rather than the 13 minimum); the same runtime test moves and removes the target after completion to verify live tracking and safe missing-target behavior.

For review, the timed fixture and blank-workspace timed authoring exercise record a 12-second native X11 window capture (`native-preview.mp4`, 15 fps), beginning just before Play. This is an actual renderer recording, with the launch transition, orbit and held endpoint, not a simulated animation. It is retained alongside PNG frames, logs and the GUI-authored document in the `camera-orbit-native-evidence` CI artifact. The recorder is optional for local harness runs (`--record`) and requires FFmpeg with X11 capture and libx264.

The X11 harness holds Enter/Escape across multiple frames, matching the general native desktop test. This fixes intermittent lost synthetic action keypresses observed after successful camera captures. It also retains per-frame central cube pixel counts, frame dimensions and checksums (`frame-metrics.json`), captures a final diagnostic screenshot on errors, and checks that rendered motion occurred and the endpoint remains stationary.

The selected node Details panel now opens Inspect inputs: a scrollable typed list of effective custom values, native defaults, required inputs and connected source pins. Click an editable row to use the same native scalar, component or target editor as a pin click. Wired inputs are read-only in this view, so editing does not silently disconnect existing logic. Compact node titles and available full-width input rows improve readability without shifting pin hitboxes or stored node positions.

The timed native authoring test also opens the selected camera node input inspector and retains a screenshot, verifying that inspection alone does not modify the saved draft.


### Camera Sequencer (initial implementation)

A screen owns its camera sequence through its `update` event. Add **Camera Sequence (Sequencer)**, connect the execution wire from Update, and double-click the node (or choose Open Sequencer). A rising edge on `play` starts playback; `stop` interrupts it. `active` is true while the sequence writes the camera, including its final frame; `finished` pulses on that final frame; `elapsed` reports time. Gate any normal camera update with `active` so gameplay takes over on the next frame. To trigger a boss introduction during a level, set a screen boolean in the encounter logic and connect its getter to `play`; reset the boolean before requesting another play. The example `examples/boss-introduction-sequence.bp.json` uses a box stand-in for the boss and starts once on scene entry. Camera keys store absolute world-space position, look target, FOV, time and an optional hard cut. The editor previews an XZ schematic; actual 3D playback uses the existing Redux playtest. Sequences are node-owned, not independent reusable assets yet. Actor animation, audio, event tracks, moving-actor bindings and automatic player input or camera restoration are not implemented.


### Scene browser and reusable cinematics

Open **Scenes** in My Blueprint. The scene list represents existing Redux screen IDs; the right list contains reusable camera sequence assets with stable IDs. New Sequence creates an asset, Edit Sequence opens the timeline, and Place in Scene inserts a reference into the selected screen's Update. Only an empty Update graph is automatically connected; otherwise wire execution and the Play trigger explicitly. Delete is blocked while an asset is referenced. Existing node-owned camera sequences can be promoted with Save as reusable sequence. Editing or renaming an asset leaves references intact.

The Camera Sequence node's optional `anchor` is a scene entity name. Empty uses world coordinates. With an anchor, both authored camera position and target are offsets from the live entity's position (translation only). A missing anchor stops playback without firing Finished and returns `found=false`. Trigger again after the entity exists. The interpolation selector cycles Linear, Cut, Ease in/out. An optional key marker names a local zero-argument void Blueprint function; it executes once when playback crosses that key, even if a frame skips over it. A marker requires the same function name in each consuming scene, and missing or incompatible functions are compile errors. It is not a separate generic actor/audio track yet. Gameplay input/camera ownership remains explicit Blueprint logic using `active` and `finished`.


### Create a project from a template

The Projects library creates named, independently saved projects from Blank, First Person, Third Person or Cinematic Showcase. Character templates share documented arena, movement, input and HUD graphs and stage the bundled robot model; Third Person adds a yaw/pitch chase camera and editable camera distance (no camera obstacle avoidance yet). Cinematic Showcase builds a simple stage and references a reusable six-second boss introduction sequence with a timed function marker. Open its Update node or Scenes to edit the sequence. All templates run the native compiler and script validation before saving. Flight and Rolling Ball remain planned.

### Xbox debugger window (Windows desktop)

Click Xbox debug on the editor toolbar, Xbox Debugger in Build & Package, or the device button on the graph. On Windows this opens a separate native window: move it onto another monitor while editing. Enter the IPv4 address of the running development title and choose Connect to Xbox. Highlight running nodes shows sampled execution without stopping the game. Mark execution nodes using Watch, then Send breakpoints. Pause game, Next statement, Enter function and Finish function operate on the remote script; Resume game continues gameplay. Show paused node navigates to matching exported source only. Closing the window hides it without disconnecting; reopen it to resume or disconnect. The editor and debugger share one connection. Other desktop platforms currently use the in-editor panel. More tools reveals preview, actor editing, live script replacement and installation; these still open their existing editor panels. A trusted LAN is required.

### Floating editor panels (Windows)

Layout > Floating panels, or Ctrl+Shift+P, opens a window picker. Open My Blueprint, Components, Variables, Node Library, Node Details, Content Browser, Widget Hierarchy, Widget Palette Widget Details, Scene Outliner or Sequence Key Editor independently. Each native tool window can be moved, resized and used while the main graph or designer remains open. Detach left/right column hides the corresponding graph column only after all companion windows open; closing a member restores the column. The tool host validates the current document context before acting, uses normal undoable document methods, and does not create a second project instance. The search field filters each tool. Close / Dock back hides the tool. Layout > Reset editor layout closes floating tools and restores defaults. Drag horizontal separators between Components, My Blueprint, Variables, Node Library and Details to adjust visible rows. The row sizes are saved with editor preferences. In UMG, drag either side divider or the animation panel's top divider to resize the designer and timeline. The canvas retains its target aspect ratio. Scene Outliner edits instance positions, and Sequence Key Editor edits shared cinematic keys without opening a modal Sequencer. Full GPU-backed graph/scene/designer/Sequencer detachment and native floating hosts on macOS/Linux are not implemented yet.


### Restored development features (post Beta 8)

The standalone executable now starts at My projects. New project is a separate template picker; Import & recover lists packages, sources and recovery archives. Delete moves a managed project's manifest to a uniquely named backup under own/ and keeps media. Open a deleted backup from Import & recover and Save copy to restore it. Explicit --blueprint-studio still opens the graph for existing automation. The Bouncing Sphere starter is also available as a portable editable example in examples/.

Primary Graph / Scene / UMG controls restore persistent scene and widget workspace tabs. Scene places linked primitives, actors and editable template geometry; Launch Pad adds an overlap component with its own event graph. UMG preserves Size/Scale Box, target guides and timeline from Beta 8, adds native icons, click or drag to insert, additional palette widgets, Wrap with and Replace. Scroll the palette to see more widgets. Graph parity restores safe literal conversions, pure output promotion, vector defaults and private collapsed-graph ownership. Native scene JSON remains read-only context; the original scene editor remains available through legacy assets.
