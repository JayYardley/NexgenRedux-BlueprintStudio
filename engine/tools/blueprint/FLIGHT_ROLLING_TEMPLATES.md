# Flight and Rolling Ball starter projects

Both starters are generated as native Blueprint documents, compiled, serialized and reopened before project creation. They use Redux primitives and have no external media dependencies.

## Flight
- WASD / left stick: move relative to heading. Mouse / right stick: steer.
- Point up or down and move forward to climb or descend.
- Edit speed and cameraDistance. Fly integrates position from input and delta time; this is an arcade flight starter, not a rigid-body aircraft simulation.
- Course markers are visual only. Camera has no collision avoidance.

## Rolling Ball
- WASD / left stick: apply a frame-rate-scaled impulse on the horizontal plane.
- A native 1 kg sphere with radius 0.5 uses Redux gravity and collision.
- Navigate the fixed gate and slalom obstacles. Edit driveStrength and cameraDistance.
- Accept jumps when grounded; alternate resets the run. Three ordered checkpoints and an elapsed-time meter; no camera collision avoidance.

Each graph has a task-level comment. The native additional-template runtime test checks document generation, compile, scene initialization, actual movement and portable package round-trip. Passing that test is required before calling either starter verified.

## Beta 9 development

Expanded the airfield/slalom with two gates, color-coded runway, rails, finish arch and control tower; rolling-ball obstacles now use unit local colliders with entity scale and wall behavior. Added a multi-part primitive aircraft and rolling ball bounce (0.62). Bouncing Sphere gains a laboratory plinth, drop pad, height marks and accents; its original historical fixture is unchanged. These remain starters; visual play testing is outstanding.

### Course iteration
Three ordered checkpoint volumes at z=-8, -25 and -30, constrained by X/Y and a one-unit Z tolerance; timer stops on completion. HUD displays three checkpoint segments and a bar that fills over 60 seconds. Alternate resets; Flight fire action boosts speed 1.8x and Rolling Ball accept jumps with native impulse. Checkpoint feedback uses controller rumble. No high-score persistence or physical aircraft collision.

## Beta 9.1 course lighting iteration

BuildCourse enables the existing native reflection node at strength 0.45 and gives the runway/slalom apron a smoother material (metal 0.22, roughness 0.38). UpdateCourse assigns each gate header an editable glow: 0.55 for the active amber gate, 0.18 for completed green gates, and 0 for waiting slate gates. All effects are ordinary Blueprint nodes; no new rendering path or forced hardware ray tracing. The runtime regression checks material parameters, generated reflection call, ordered gate glow and restart. Exact-revision Windows and visual acceptance remain required; physical Xbox rendering and performance are not certified.

### Compiler-safe course construction

The Windows Development run 48746774343 compiled successfully, but Rolling Ball exceeded the Blueprint execution complexity limit in the former monolithic BuildCourse graph. BuildCourse now calls BuildCourseStructures and BuildCourseDetails after setting up the environment. This preserves the original marker order, colliders and gate references while leaving room for further authored details. Compiler limits remain unchanged. Runtime regression additionally checks the separate compiled functions and representative solid/non-solid entities. Exact corrected commit `536c5352cb47596bece47fb9d2bbb69bfedc9442`: [Quick](https://github.com/JayYardley/NexgenRedux-BlueprintStudio/actions/runs/48748280865) and [Windows Development](https://github.com/JayYardley/NexgenRedux-BlueprintStudio/actions/runs/48748280866) passed, with a [Windows x64 development overlay](https://github.com/JayYardley/NexgenRedux-BlueprintStudio/actions/runs/48748280866/artifacts/16502094368). This confirms the course complexity correction and native runtime checks; visual and physical Xbox acceptance remain separate.
