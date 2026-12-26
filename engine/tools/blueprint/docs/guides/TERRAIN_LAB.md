# Terrain Lab (Beta 9 development)

Terrain Lab is an editable starter, not an original Redux reference. Open Projects > Templates > Terrain Lab. Play runs the native engine with continuous streamed terrain, a 12 by 12 grid of 144 native mesh copies, an orbiting camera and a live per-copy LOD toggle using the Alternate action.

## Author your own terrain

1. In the screen's On Enter graph, add **Endless terrain from functions**.
2. Create a local function such as Height with signature `float(x:float, z:float)`. Use math, constants, comparisons and Select nodes; connect its output to Return.
3. Optionally create Biome with signature `Color(x:float, z:float)` and return a color. Set the node's colorFunction input to its name, or leave it empty for the engine's default colors.
4. Set spacing in metres and region reach. The starter uses 2 and 2. The compiler emits the native LandRegion callback adapter; coordinates are world X/Z and shared corners are evaluated identically.
5. Play to inspect the live terrain. The static scene inspector lists these as runtime generators, not authored actors. The disposable startup snapshot deliberately rejects live callbacks.

Terrain functions must be local, stateless math; no world changes, timers, arbitrary nested calls or IO. Heights are bounded to +/-100000 metres and invalid samples become zero. Color components are clamped to 0–1. Bound functions cannot be deleted, converted to shared libraries/macros or changed to incompatible signatures until unbound. Function rename follows the reference.

## Instancing and shader rotation

Use **Add mesh copy (Euler degrees)** on one entity with a shape/model, then use the returned index with **Update mesh copy (Euler degrees)**. Copies are native instances, not independently editable actor entities or physics bodies. **Set copyDetail** is the actual runtime LOD switch. The editor Lighting inspector's **Force per-copy LOD (preview only)** temporarily enables it without modifying the document or disabling an authored setting.

**Set shader rotation (degrees)** uses the stock Quat constructor and native Effect.set overload. Supply an Effect handle, three Euler angles in degrees and a four-aligned base index from 0 through 20. It writes three float4 rows. Other indices and null effects are ignored. Alternatively use the new typed quaternion shader and mesh-copy nodes; construct Quat from Euler degrees, axis-angle or XYZW components and compose or slerp rotations. Existing Euler nodes remain compatible. Reverse-import supports quaternion constructors, literal identity/XYZW defaults, pure rotation methods, typed variables, functions and multiplication; unsupported mutation and arbitrary initializer expressions remain diagnostics. Raw callback reverse-import and arbitrary buffer allocation are not implemented.

## Validation

Test the actual Play view, terrain borders during camera movement, two biome bands, native copy visibility and the HUD LOD state. Compare desktop and original Xbox performance; the 144-copy starter is not a measured benchmark. All educational reference projects retain their original data and read-only treatment.

For headless regression fixtures, explicitly set a camera focus before advancing the world. Endless terrain streams around camera focus; height queries can sample nonresident regions, while groundColor uses callback colors from resident regions. The Terrain Lab itself already has an authored orbit camera.

## Region-buffer callbacks

For algorithms that need the whole native region, use **Endless terrain from region callback** in On Enter. Create a local function named FillRegion with signature `void(x:float, z:float, spacing:float, across:uint, heights:array<float>@, colors:array<Color>@)`. Connect the entry execution to a uint For loop with limit across multiplied by across. Its index is row-major; x and z denote the first corner in the supplied region, including border samples. Use Write region height sample / Write region color sample with the corresponding entry buffer and index. Read nodes allow inspecting previously written samples. Height buffers start at zero; enable the constant colors option to allocate the exact matching color buffer, initially white. Out-of-range writes are ignored and out-of-range reads return zero/white; sample values are sanitized. Loop iterations are capped at the sample count, and native VM statement limits still apply. The bound graph cannot allocate, resize or retain these buffers, call other graphs or mutate the world. Shared corners must agree between adjacent regions; Play is required to inspect streaming. The existing simpler Height/Biome functions remain supported.

## Finite terrain scene brushes

For a screen with one literal finite Space.land generator, Scene > Terrain cycles Off, Raise, Lower, Smooth and Paint green. Radius cycles 4/8/16/32 metres. The brush switches to single Top view; click within the terrain for one undoable dab. Brush actions are saved as ordinary native graph nodes immediately after the generator, before its previous continuation, and replayed in the native preview and game. The first pass supports up to 256 literal dabs; unsupported or dynamic terrain edits disable brush authoring. Terrain Lab's streamed callback terrain still requires Play; freehand strokes, custom colors and live callback terrain editing remain outstanding.

### Brush stroke controls

Drag in Top view, release to save one stroke, Escape to discard. Each stroke is bounded to 32 dabs and the total to 256; repeat strokes to continue. Sampling uses half the radius in world units. Strength cycles 25/50/75/100%, applied as up to 2 metres of raise/lower or as smooth/paint blend. The Paint mode exposes the existing RGB/alpha picker through its swatch. Perspective and streamed callback terrain remain separate outstanding work.

### Perspective and seeded streamed terrain

The Terrain generator button switches the left palette to an inspector for a single literal finite or seeded endless generator. Edit seed, effective size/reach, spacing, height and roughness; finite land also has an island toggle. Enter commits, Escape cancels; wired values require graph editing. The engine rounds finite terrain sizes to 64-square multiples. Brushes now work in single Perspective or Top view. The isolated preview streams seeded endless terrain around the viewport focus, with reach capped at three for preview only; exported gameplay retains the authored reach. Native brush edits persist across streaming. Stroke and generator limits are 64/512 dabs respectively, subject to graph and engine memory limits. Arbitrary script-driven region/height callbacks still require Play. Perspective picking is bounded sampled heightfield intersection, not exact arbitrary triangle picking.

### Terrain bounds and regeneration safety

The document brush command enforces the same finite/seeded streamed authoring envelope as the viewport. If any dab is outside it, the whole stroke is rejected. Changing spacing or finite size in the generator inspector cannot strand existing replayable brush centers outside the new envelope; remove or reposition those brush graph actions first, or keep a larger terrain. No brush is silently deleted. These checks apply to the scene authoring commands, not arbitrary graph-only dynamic terrain actions.

### Isolated callback preview groundwork

The native compiler can now generate a separate terrain-only screen from a unique direct On Enter sourced generator with literal spacing and reach. Only its validated stateless height/biome or region graph is included; preview reach is capped at three, and gameplay actions are omitted. The scene viewport does not yet invoke this compiler. Play remains necessary until the isolated native world/delegate lifetime and brush replay are connected and verified.

### Callback terrain in the scene viewport

The Scene workspace now initializes a unique eligible height/biome or region callback in a dedicated terrain-only script module attached to its isolated preview world. The native land streams around the viewport camera; changing a graph rebuilds its delegate and landscape. The Terrain generator inspector displays callback status and the Script objects inventory identifies the live preview. No project gameplay events run. Invalid or ambiguous generators require Play; brush authoring for callback terrain is not yet enabled. Preview reach remains capped at three. Interactive and physical Xbox acceptance remain separate.

The native preview lifetime helper lives in the application layer, not the document compiler. The region callback regression additionally exercises the actual editor helper alongside a separate gameplay world, checks native region heights and colors, and verifies module teardown without changing that gameplay world.

### Callback terrain brushes (development)

Eligible direct, literal height/biome and region generators now use the same bounded native brush strokes as seeded terrain. The isolated viewport replays consecutive literal native raise/lower, smooth and paint actions immediately after initialization; exported gameplay executes those same graph actions. Unsupported edits keep the preview read-only. Callback parameters are still edited in the graph. Manual visual acceptance and original Xbox capacity remain unverified.
