# Tracing and debugging

Reference notes for the **native** editor. They were written as features landed, so where two passages disagree, trust the later one and the editor itself.

[← All Studio documentation](../../README.md)

## Native execution trace

Trace on enables Redux's existing ScriptDebugger statement watcher locally, without opening a network port. Select an execution node and click Watch to mark it; the mark is saved and undoable, and never changes generated code. During Play test, a watched statement records a scalar snapshot and requests a pause at the next safe update boundary. Ctrl+T can also request a pause. The graph is read-only while paused; Continue resumes, Step update executes one fixed update before pausing again (preserving its first mapped statement sample, if present), and Stop preview returns to editing. Recent statement locations and scalar locals/instance fields are copied from the real VM, not evaluated by a second interpreter. The displayed snapshot precedes the sampled statement; subsequent statements may already have executed before the safe pause. The trace is bounded (32 locations, up to 128 samples per update and 24 scalar values per snapshot). It does not suspend inside a native draw or callback, inspect complex object graphs, or replace Redux's TCP debugger for exact statement breakpoints and step-in/out. Local trace and external debugging cannot run simultaneously.

Frame-boundary pause does not run game update or draw callbacks while the graph inspection view is open. Continue restores the previous input pointer/typing preferences; any mouse capture released to inspect a graph must be reacquired by the game. The first watched sample is preserved rather than being displaced by later statements in the same update. Watches on pure data nodes are not offered because those expressions can be inlined without a distinct statement.

### Trace history inspection

During a frame-boundary trace pause, scroll/select recent statement samples to inspect their copied primitive fields, globals, locals and bounded native call stack. Switch between sampled values and stack; Focus node centers the selected node in the graph above the trace panel. Directly observed consecutive execution links are highlighted. These are historical samples, not a live suspended context or statement-level stepping. Step update retains its frame-boundary semantics. No VM pointers survive a callback.

### Xbox debugger window (Windows desktop)

Click Xbox debug on the editor toolbar, Xbox Debugger in Build & Package, or the device button on the graph. On Windows this opens a separate native window: move it onto another monitor while editing. Enter the IPv4 address of the running development title and choose Connect to Xbox. Highlight running nodes shows sampled execution without stopping the game. Mark execution nodes using Watch, then Send breakpoints. Pause game, Next statement, Enter function and Finish function operate on the remote script; Resume game continues gameplay. Show paused node navigates to matching exported source only. Closing the window hides it without disconnecting; reopen it to resume or disconnect. The editor and debugger share one connection. Other desktop platforms currently use the in-editor panel. More tools reveals preview, actor editing, live script replacement and installation; these still open their existing editor panels. A trusted LAN is required.
