# Changes

## Unreleased

- Original Xbox: long scrolling lists no longer lose boxes and text. Shapes scrolled out of sight were still using
  up the console's room for the frame.
- Xbox builds: choose a debug or release folder for FTP, a zip, a single default.xbe with everything inside, or an
  ISO. Cooked files are kept, so only changes are cooked again, and release builds carry the project's name.
- Details panel rebuilt: one scrolling list with folding headings and search, drag-or-type numbers, switches,
  colour swatches and X/Y/Z fields. An actor's own settings and its class settings are on the same page.
- Several actors at once: dragging a "Mixed" value moves each from where it is, and Collision applies to all of them
  as one undo step. The Details panel leaves more room for the World Outliner.
- UMG: the same reset arrows and hover help on widget properties, and clearer names for gap and the align settings.
- Details: a reset arrow appears beside anything changed, and resting on a setting's name explains it.
- Skies: select Sky in the World Outliner for eight presets, sliders and colours for sun, moon, stars, clouds, haze
  and fog, your own 2:1 panorama with rotation and panning, and a day cycle. All of it has script and graph nodes.
- Fixed: lighting sliders with small ranges (shadow strength, reflections, occlusion) moved in whole steps only.
- UMG text: each widget can have its own font, size, bold, italic, underline, quality (normal or crisp), a
  shadow with its own colour, strength and distance, and an outline. All of it can also be changed while the game runs.
- Text size and font render size are separate, and supersampling (1x to 4x) is built into the font renderer, on at
  2x by default.
- Drop a .ttf, .otf or .woff onto the desktop Studio and it is converted to the engine's font format, ready to pick.

- UMG: copy and paste widgets within and between pages, five ready-made pieces (health and stamina bars, pause menu, dialogue box, settings, inventory grid), and wired events are marked.

- UMG: bars and text can follow a variable ("Follows variable", with "Full at" for bars), so no graph is needed to keep a HUD up to date.
- New "Get widget" node, and a "Use this widget in the graph" button under Events that adds it with the ID filled in.

- Every meter setting can be changed while the game runs, from nodes or script: pictures, fill direction, shine, low and trail colours, and notches.
- The designer picks meter pictures from a list and meter colours from a colour wheel; nothing needs typing.

- Meters: a progress widget can be drawn from your own pictures (back, fill, shine, frame), fill right, left, up,
  down, from the centre or round a dial, stay inside the shape of the back (or a mask) picture, blend its shine, change tint when low, trail what was lost and show notches.
- New template, Meter HUD Lab: textured health and stamina, and pads to walk over that raise and lower them.

- Tidier editor: eye and padlock icons keep their shape when panels are resized, boxed +/- and list marks replace
  the small arrows, the jump button says Ctrl+K, and the UI designer uses plainer labels with first steps shown.

- UMG screen rules: a widget can change size, position, visibility or style by screen, such as
  `sd: width=200 style=caption; >=720: width=360`, and `fill` lays a page out at the screen's own shape.
  The designer previews them at the chosen target resolution.

- Original Xbox video settings: new nodes to check a mode is allowed, smooth the screen (2x, Quincunx, 4x MSAA)
  set the frame interval, and draw the 3D world at any render size (1024x576, 1152x648...) stretched to the screen. Set video mode now refuses modes the console doesn't allow, Set vsync works, and
  screen effects come back after a mode change. Not yet run on xemu or hardware.

- The right side matches the left: the node library lists colour-marked groups with counts, each node shows its
  category, and Details says where you are and what to do when nothing is selected.
- New left panel: one tree for events, functions and components, with variables pinned underneath. Each section has its own + button, right-click deletes or edits, and the six buttons at the bottom are gone.
- Long starter graphs open folded into rows, with each value under the step that uses it, instead of as one thin strip.
- Comment box titles wrap and stay readable when zoomed out, instead of being cut off.
- Graph, Scene and UMG share one toolbar: Compile, Undo and Redo are in the same places, and Jump (Ctrl+K) works in all three.
- The Scene view says so when a level is built by script and would otherwise look empty.
- Undoing a new widget no longer leaves a dead "Closed widget" tab behind.
- Ctrl+K jumps to any graph, menu item, action or node. Ctrl+H shows a project guide that lists what each part does. Ctrl+Enter play tests, and play mode says how to get back.
- Starter graphs have short, consistent notes, and the First and Third Person levels are built by one small function per area.
- Fix rounded boxes from `make_models.py` having two open sides.
- Flight gets a jet, Flight and Rolling Ball a neon course, the cinematic stage an armoured boss among containers and lamps, and Terrain Lab a pine forest. All share a dusk sky.
- The First Person and Third Person starters are rebuilt: a dusk training yard with containers, crates, barriers, lamps and a skyline; soldiers that idle, run and fall over when hit; a rifle with arms, recoil and muzzle flash; fog, shadows and bloom. The models are original, vertex coloured and light enough for the original Xbox.
- Node search matches words in any order and knows common Unreal names such as Print String and Selector.
- Nodes the original Xbox can't run are marked [no Xbox] in the node menus.
- New projects get a ready-to-use name.
- Fix the menu bar disappearing while typing a node search.
- Add simple game AI nodes: Priority Selector, Cooldown and Is in view cone.
- Add original Xbox guards: warnings when adding nodes, a Tools > Check Xbox readiness report on nodes, settings, pictures, video and sound, and the same check after Compile and Export. See the Xbox guard guide.
- Add nodes for square root, power, absolute value, floor, ceiling, fraction, inverse trigonometry, tangent and logarithms; printing to the log; converting numbers to and from text; and text length, slicing and searching.
- Fix the windowless test build (`NX_HEADLESS_TESTS`), which failed to compile.
- Reorganise documentation into guides, design notes, project records and the legacy editor. Add getting started and contributing guides.
- Add `build-studio.sh` and `check.py`. `Build Studio.bat` now fetches third-party code when only that is missing.

## Beta 9

- Integrate Nexgen Redux 1.0.5: lighting, reflections, tessellation, HDR, animation blend spaces and morphs.
- Animation Blueprints, state machines, layered and additive poses, two-bone IK and ground contact.
- Retargeting profiles, side-by-side preview and GLB clip export.
- Larger editable starter templates and a built-in update check.
- No macOS packages for this release. See the [full notes](docs/project/BETA_9_RELEASE_DRAFT.md).

## Beta 8.9 release candidate (preparation)

- Persistent Studio themes, accessible graph palettes and appearance profiles.
- Persistent scene lighting, point and spot lights, independent raster probes and optional ray preview.
- HDR raster probes and spherical roughness mips across five modern backends; hybrid PBR UV2 lightmaps on D3D11/D3D12.
- Bounded static light baking, adaptive planar pair charts, diffuse colour bounce, mesh shadows and offline model sidecars with legacy diffuse fallback.
- Native selected collider visualization and compact property selectors, including the full-width scene viewport combo.
- Searchable Windows Editor Settings property grid with category captions, aligned labels/values, dark choice menus, checkboxes and individual resets. Linux supports individual resets in its native list. All 19 persisted setting keys have explicit defaults; reset affects only the selected preference.
- See [interactive acceptance checklist](docs/project/BETA_8_9_ACCEPTANCE.md) for tests, release gates and outstanding limitations. Native GPU and physical Xbox results are not yet certified.

## Beta 7 debugger and UMG hardening (development)

- Conditional breakpoints accept a boolean VM local, script member or global (optional `!`); arbitrary expressions and getters are not executed. Conditions persist per node. Right-click an execution node to configure, then Sync watches on a matching development runtime.
- Device Manager cycles telemetry, locals and a project-persistent list of up to 12 read-only VM variable watches. Inspect values while stopped; unsupported objects are not evaluated.
- Remote CPU-side update/draw submission timings are measured wall-clock values, not a CPU utilisation percentage. UI memory is tracked separately; scroll telemetry to view all counters.
- Console preview offers short authenticated virtual controller pulses for the installed development title. Physical pads take precedence, and pulses expire after 150 ms; no system/menu buttons or arbitrary remote commands. Trusted LAN only.
- UMG duplication creates fresh subtree IDs, retains shared event functions and remaps internal navigation links. Controller navigation shows explicit links; timeline cursor snaps to existing keys. UI report shows expanded widget count, editor-wide tracked UI memory and estimated target surface bytes.
- Designer and runtime use the same viewport-fitting helper; regression coverage exercises independent previews at 640x480, 720x480 anamorphic, 1280x720 and 1920x1080. Xbox hardware performance is not certified by these tests.

## Cook release packages

- Use the original Nexgen Cook to prepare images and sounds for desktop or original Xbox when exporting a release. Keep source media and scripts untouched, preserve paths, and refuse failed or conflicting conversions. Models are copied unchanged; use the native tool separately for model dependencies. The same export is available in the command-line tool.

## Imported project play testing

- Run original or converted screens from a mixed project in a clean desktop test copy. Stage imported global files at their native paths and refuse existing screen and global entries, including case-only matches. Keep original scripts outside live Blueprint reloads. Remove staged files on exit.

## Convert individual handwritten functions

- Review and convert the current body of a retained function using the same importer, without rebuilding the class or other graphs. Keep the original source and the exact pre-conversion body, protect imported signatures, and undo or redo the conversion. Unsupported code leaves the Blueprint unchanged.

## Import existing project folders

- Review each existing screen before converting it. Keep unchecked or unsupported screens as original files. Preserve metadata, assets, extra scripts and global paths, with exact original main-script backups. Refuse automatic test staging when it could overwrite installed files.

## Mixed scripts and graphs

- Optionally retain unsupported function bodies when importing a supported class. Call handwritten methods from graph nodes, edit their bodies, and keep the original source. Protect imported names and signatures while handwritten functions remain. Use Nexgen to check the resulting script.

## Import AngelScript

- Review supported handwritten Screen and Behaviour scripts as editable graphs, keep the original source, and refuse unsupported syntax without changing the current graph. Optionally compile both scripts with Nexgen.

## Native API coverage and safer connections

- Add 84 existing platform APIs from the Nexgen reference, including availability checks and console information.
- Check that the catalogue and native compiler fixtures are current.
- Reject circular connections before changing the graph or its undo history.

## A tidier toolbar

- Keep common actions visible and group the rest under File, Game, Development and View. All existing commands remain available.
- Menus support arrow keys, Enter and Escape, and stay inside the window. The full toolbar can still be shown.

## Large graphs

- Draw wires once after node layout, pin visibility and folded groups have been updated. Keep existing wire elements when moving nodes instead of recreating them.
- Cancel a wire drag when the window loses focus or the pointer is cancelled.
- Added a browser regression test with 401 nodes and 400 wires, including folded groups and unchanged script output.

## Node library

- Search native functions by name, category, description or pin, with words in any order. Fold categories and use the keyboard to insert nodes. Open the original Nexgen reference from Details. Hide action nodes in value-only functions and prevent direct self-calls from the library.

## Use the engine first

- Removed Studio’s duplicate 3D renderer and camera; open the original Nexgen editor for visual 3D work. Kept project scene links and simple 2D layout.
- Bring supported dropped media back with a native scene. Keep recovery files if collection fails.
- Replace simple Space load nodes with the native Level loader after confirmation, retaining execution wires. Check scene asset references.
- Pick native 2D prefabs directly from project files.
- Use Nexgen’s existing script profiler from the Debug panel, including a mode without Blueprint trace logging.
- Added development rules to avoid rebuilding systems Nexgen already provides.

## Fly camera and native level editing

- Added a perspective view with right-mouse WASD movement, Q/E height, speed controls and near-plane clipping.
- Open scenes in a temporary copy of Team Resurgent’s original scene editor; import its saved JSON and keep the original showcase untouched.
- Use the existing Level helper for full scene files. Added native level load, update, HUD and entity nodes and warnings for using the wrong loader.
- Tested camera input, staging, scene import, cleanup and the Level method signatures. Full native graphical testing is still needed.

## Scene editor

- View and place native 3D shapes from orbit, top, front and side views. Move on the ground or change height, snap to a grid, pan and zoom.
- Edit transforms, colours, lights and Behaviour assignments. Choose model, texture and sprite files from the project. The preview uses placeholders for imported models and sprites.
- Undo and redo scene edits. Save native JSON and connect its load node to On Enter; graph undo restores the saved scene too.
- Added tests for projection, object placement, scene editing, and native loading of shapes, a collider, a light and a Behaviour.

## Shared media

- Keep textures, sounds, models and other files in one project library. Use Nexgen’s native `global:` paths in graphs and UI pages.
- Import, preview, replace and remove shared files from Assets. Copy screen files into the library without breaking existing paths.
- Package shared files once. Play testing stages and removes only the project’s own shared folder and refuses collisions.
- Check managed global paths and total project asset limits. Added a native test that reads one shared file from two generated screens.

## Shared behaviours

- Keep one Behaviour definition in the project and link it to several screens.
- Edit a linked Behaviour once; all linked screens use the changes. Undo and redo keep the library and screen copies together.
- Make a local copy when a screen needs different logic. Import and export library entries and see where they are used.
- Warn about missing literal asset paths in screen and Behaviour graphs. Standalone graph exports keep their own copies.

## Game UI designer

- Build menus and HUDs with Nexgen widgets. Edit layout, colours, named styles and widget states; preview 16:9 and 4:3.
- Create Blueprint functions for widget events and add the native load and draw nodes to simple screen graphs.
- Save native pages and themes with the project. Undo/redo keeps those files and functions together; handler renaming updates connected pages.
- Check for missing UI files, assets and handlers before packaging. Added browser tests and a native gamepad callback test. The browser preview is approximate; actual rendering and Xbox testing remain outstanding.

## Play testing

- Run and stop a desktop game from Studio through the local bridge.
- Send updated scripts to Nexgen in dev mode without exporting a ZIP.
- Use a dedicated test copy and temporary saves; never overwrite an existing screen.
- The launcher is tested with a local process. Actual Nexgen window and reload tests remain outstanding.

## Project editing

- Edit or create behaviours inside their screen. Save the whole project without leaving the behaviour graph.
- Browse project assets, import folders, preview images/audio/text and choose an asset for a node input.
- Save and reopen unfinished projects. Check all screens before packaging.
- Reject conflicting file and folder paths.

## Organising graphs

- Fold nested groups into blocks with working external pins. Expand them to edit their contents.
- Edit function inputs and return types without losing compatible wires.
- Export the visible graph as an SVG image and choose a panel arrangement.
- Added tests for folded groups, function inputs and image export.

## Everyday editing

- Rename variables, local variables, functions and macros without breaking their existing references.
- Bookmark nodes, keep favourites in the node library, and add draggable bends to wires.
- Save the whole project from the main Save button or Ctrl+S.
- Keep local recovery copies of unsaved graphs and projects. Recovery UI tested with simulated browser storage; restart persistence still needs testing.
- Prevent graph shortcuts from acting behind open dialogs.

## Workspace

- Search across graphs, switch between open tabs, and use the minimap to navigate.
- Arrange a graph automatically, hide unused data pins, copy and paste node groups, and resize side panels.
- Save and load themes.
- Move action chains into functions with automatically added inputs and one return value when safe.
- Added tests for these tools and checked that visual changes leave gameplay code unchanged.

## Graph editing

- Select, move, align and space several nodes at once. Put related nodes in named, coloured groups.
- Move a self-contained action chain into its own function. Double-click calls to open their graphs.
- Create functions using name, type and input fields. Organise functions and macros into folders.
- Customise the canvas, nodes, pins, wires, colours, text and panel widths. Choose a light theme or reset to the original dark style.
- Added tests for graph appearance, function extraction, and browser editing. Appearance changes do not affect generated script code.

## Scene layouts

- Open native 2D/3D scene JSON, drag entity markers and edit properties.
- Save scenes with a project and add the native load node to a graph.
- The preview is top-down; a full rendered viewport is not included.

## v3 — 27 November 2026

- Interfaces for calling matching behaviours on other entities. Added `Entity.behaviourAt(uint)` to Nexgen; rebuild the engine to use these nodes.
- Timelines with several typed tracks, editable curves and playback modes.
- Gameplay and animation state machines for sprites and models.
- Reusable 2D/3D entity hierarchies.
- Includes the earlier graph compiler, reusable functions and macros, inheritance, local dispatchers, project packaging and debugger.

Upstream: `54bc84ce91be85d4c7e29b26f4d748547477266e`. Original Xbox, Windows and macOS builds and full graphical tests remain unverified. See README.md and ADVANCED.md for details.
