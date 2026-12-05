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

Equivalent AngelScript Entity calls are `poseParameter(index, value)`, `requestPoseState(id)`, and properties `poseState`, `posePhase`, `poseTransitioning`. A setter/request returns false while the model is loading or if no state machine is bound; retry after binding. A request does not bypass authored transition conditions. Queries return empty/zero/false without a bound machine. Ordinary clip/blend playback replaces the state machine. These are Studio extensions, not claims about upstream's stock API.

## Acceptance
Check exact CI, then import a real skeletal model with compatible clips. Test idle/run, a one-shot, zero duration and positive duration transitions, reverse links, parameter thresholds, independent actors, cancel, undo, export and real hardware resource/performance. Physical Xbox performance and state-machine root motion are not yet certified.
