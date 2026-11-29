# Blueprint Studio feature register

Baseline: published Beta 8 (324c5a3f890aeb8634a9a8c86572a35113b6d0b7).
Reconciliation source: blueprint/integrated-workspaces (7e081b0759bec7d4e57533f5d7f6a6a920dd83e7), including blueprint/node-parity, and blueprint/test-bouncing-sphere.
The old workflow definitions are intentionally not restored; current numbered beta publication gates remain authoritative.

| Feature | Integration state | Required verification |
|---|---|---|
| Standalone project library, template picker, deletion and recovery | Restored / updated in development | Native X11 startup, create, reopen, cancel delete, delete, recover |
| Graph / Scene / UMG workspace navigation | Restored in development | Native X11 interaction |
| Scene primitive palette, placement, outliner and details | Restored in development | Native X11 placement and document compile |
| Editable first- and third-person arena geometry | Restored in development | Runtime character movement, collisions, camera |
| Launchpad and component overlap event graph | Restored in development | Real World collision and launch test |
| Safe literal conversion, pure pin promotion, vector defaults and private collapsed graphs | Restored in development | Document and runtime regression |
| UMG drag/drop, wrap/replace and extra widgets | Reconciled with Beta 8 Size/Scale Box and resolution support | Native GUI insertion and document regression |
| Bouncing Sphere starter and example | Restored in development | Load, roundtrip, compile, native physics rebound |
| Multi-adapter Xbox debugger and shared-media migration | Retained from Beta 8 | Platform compilation and physical Xbox verification |
| Universal docking, cross-platform detachable tools and full native scene-file editing | Partial, not claimed complete | New design and native platform interaction testing |
| Full UMG and Sequencer visual redesign | Partial; initial icon and palette improvements | User review and broader interaction coverage |

Before publishing a beta, compare active feature branches to the proposed release SHA, review unmerged functional commits, verify each recovered feature in the current code and record CI evidence. Successful packaging alone does not prove feature completeness.
