# Animation state machines — Studio development guide

Create a state machine in Project Assets (select an animation asset or empty selection). Add states, set entry, link source to destination, and edit each state's complete typed pose graph. A state can loop or stop at the end. Apply saves a single undoable edit; nested pose Apply affects only the parent draft until it is saved.

## Rules
- Requested: a named state request is considered only on a matching directed edge.
- Phase: checks the active state's normalized phase at the start of a tick; for completion at phase 1 use a one-shot state.
- At least / below: compare one of four scalar parameters (indices 0–3) with a finite threshold.
- Authored transition order determines priority; at most one starts per tick. Crossfades are noninterruptible, and use independently advancing local poses. Duration 0 switches immediately.
- Limits: 4 states, 12 transitions, 4 parameters; each state uses the existing 16-node/four-scratch-buffer pose graph budget.

## Test mode
Click Test state machine, cycle imported model, then Play or Step. Parameter rows accept minus/plus clicks or wheel in 0.1 increments; Reset restores entry and parameters. Select a state on the canvas and Request selected state. Green indicates active state/transition, progress shows blend fraction. This is isolated preview, not gameplay: no script execution, physics or project edits. Return to editing to change the draft.

## Runtime
Assign the saved asset to a model component using actor Details / Animation Blueprint. Export embeds the validated native state machine and binds after model loading. Studio's native Animation / State Machine category contains:
- Set animation parameter (Entity, uint index, float value -> bool).
- Request animation state (Entity, string ID -> bool).
- Get active animation state (string).
- Get animation state phase (float, 0–1).
- Is animation crossfading (bool).

Equivalent AngelScript Entity calls are `poseParameter(index, value)`, `requestPoseState(id)`, and properties `poseState`, `posePhase`, `poseTransitioning`. Use the four parameter name buttons in the state editor header to rename slots (unique 1–48-character IDs; default P0–P3). Transition rules still reference stable numeric slots, and test mode displays names. Set named animation parameter or `poseParameterNamed(name, value)` addresses a slot by exact case-sensitive name. Renaming preserves transition wiring but existing literal name callers must be updated. Legacy assets retain default names. Setters and requests accept validated inputs while an assigned state machine awaits its model; latest value per slot and latest valid request win. They return false without a bound or pending state machine, or for invalid inputs. Pending values apply before the first runtime tick; replacing the model/controller discards them. A request does not bypass authored transition conditions. Queries return empty/zero/false without a bound machine. Ordinary clip/blend playback replaces the state machine. These are Studio extensions, not claims about upstream's stock API.

## Acceptance
Check exact CI, then import a real skeletal model with compatible clips. Test idle/run, a one-shot, zero duration and positive duration transitions, reverse links, parameter thresholds, independent actors, cancel, undo, export and real hardware resource/performance. Physical Xbox performance and state-machine root motion are not yet certified.

## Layered blend and branch masks
In any Animation Blueprint or state's internal pose graph, add Layered blend. Connect base locomotion to the upper input and overlay animation to the lower input. Enter an exact model bone name (for example Spine) and set the weight from 0 to 1. Only that bone and all descendants blend toward the overlay; other local transforms retain the base pose. Missing or ambiguous bone names fail model binding. Both inputs use the same normalized phase, with the base duration controlling the clock unless it is zero. Masks are resolved once at binding and use the existing native pose mixer and four-buffer budget. This is a single branch mask per node, not additive animation, arbitrary per-bone weights or independent overlay timing. Chain nodes to layer more branches within the existing budget. Existing assets remain unchanged; new nodes use an optional maskRoot JSON field. Real model and physical Xbox validation remain outstanding.

## Gameplay-driven blend weights
Within a state's internal pose graph, select Blend or Layered blend and click Input: Fixed to cycle through the four named parameter slots. The authored slider remains the fallback and the isolated pose editor preview weight. Apply the pose, then use state-machine Test mode to exercise live values, or set the assigned actor's numeric/named parameter from gameplay. Values clamp to 0–1 at evaluation (the stored scalar itself remains unchanged for transition comparisons). Stable slot references survive parameter renaming. Both sides of a state crossfade read the current instance's parameters. A successful bound actor parameter write invalidates the cached skinned pose even without clock advancement. Standalone pose graphs have no gameplay parameter bank and use authored weights. Cycle duration remains the bind-time authored duration; no dynamic retiming or independent overlay clocks yet.

## Independent clip timing
Clip players now expose three timing modes: Synchronized (legacy normalized graph phase), Independent loop (native clip seconds modulo its length), and Independent once (native seconds clamped at clip end). Independent clips start when their containing graph/state starts, not when the blend weight changes. They continue across graph phase wraps; one-shot clips hold their final pose. A nonlooping containing graph/state stops all its clocks at its authored completion. Outgoing and incoming state clocks remain separate during crossfade. The pose canvas Play control advances elapsed seconds; scrubbing resets to the chosen time within the authored graph cycle. No gameplay retrigger, per-clip speed control or independent event dispatch yet. Existing assets without the optional timing field remain synchronized.

## Clip player rate and restart
Independent clip players expose a rate selector (0.25, 0.5, 1, 1.5, 2, 4x). Rate changes native sample time, not the containing state's authored cycle duration. The new Restart animation clip player gameplay node and Entity.restartPoseClip(nodeId) restart a single independent clip in the active state or standalone bound pose graph; use the stable node ID displayed in Node Details, not its model animation name. Returns false for unknown/synchronized clips or a pending/unbound controller. A restart resets that clip's elapsed origin and invalidates the actor skin cache; no other phase or blend changes. Outgoing crossfade clocks are untouched; state entry and seeks reset origins. Independent clips still respect the containing transport, including pause and completion. Gameplay restart does not automatically change blend weight or queue before model binding. Static rates only; per-clip dynamic rates, notifications and physical hardware acceptance remain pending.

## Two-bone IK foundation
The native two-bone solver binds a unique tip name and the two immediate parents. Target and pole are in the upper joint's parent coordinate system, not world space. Only the upper/lower local rotations change; translations, scales, tip local orientation and unrelated bones are retained. A target outside the limb's reach is clamped; degenerate bend direction uses the current limb plane or deterministic perpendicular. Positive uniform upper/lower scales are supported; nonuniform/negative scales and invalid/zero-length limbs are rejected. The solver uses constant temporary storage and no additional pose slots. This is a native implementation foundation only; no persisted IK node, editor control, gameplay target or world-space foot placement yet.

## Two-bone IK pose node
Add 2-bone IK between any local pose and its conversion/output. Enter the exact tip bone name; the immediate two parents form the limb. TX/TY/TZ set target, PX/PY/PZ set pole in the upper bone parent's space. Click left/right half to decrement/increment by 0.1 units, or hold Shift for 1 unit. Click the weight slider for influence. Unsupported animated scale or degenerate lengths preserve the input pose. The saved node also supports a scalar weightParameter in state assets, though the current IK details controls expose fixed influence only. Target/pole are authored constants; world-space targets and gameplay updates are future work. Existing four-slot budget remains enforced.

## Interactive IK preview
Select an IK node and switch the live preview to Bones. Green T is target and amber P is pole. Drag either in the view plane; animation pauses and the view fit stays fixed until release. Drag uses the actual upper-parent transform entering that node, and preserves unobservable local depth; adjust XYZ in details for depth changes. The preview fits both handles and skeleton, including unreachable targets. IK bypassed indicates unsupported sampled pose. Changes remain in the draft until Apply. Mesh mode still supports orbit/zoom; no mesh or world-space gizmo yet.
