# Physics Playground starter

Create from New Project > Physics Playground, using a unique name. This is an editable starter, not the bundled read-only Physics, Contraptions or Topple demo.

- Accept: push the rope bob sideways.
- Alternate: push the spring weight downward.
- Right: push the hinged door.
- The cyan meter displays rope bob speed (full at 6 m/s).

The native Space solver owns the rigid bodies, rope length, spring stiffness/damping and hinge limits. Edit them in BuildWorkshop; ApplyImpulses owns the action mappings and DrawHUD measures actual motion. The stands are visual only, with no rope/spring mesh or dynamic line yet. No external media assets are required. Actual Xbox performance and visual quality require hardware testing. Native runtime tests check real joint count, rope motion and constraint length, plus package round-trip.
