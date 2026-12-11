# Physics Playground starter

Create from New Project > Physics Playground, using a unique name. This is an editable starter, not the bundled read-only Physics, Contraptions or Topple demo.

- Accept: push the rope bob sideways.
- Alternate: push the spring weight downward.
- Right: push the hinged door.
- The cyan, amber and violet meters display the linear speed of the rope bob, spring weight and hinged door (full at 6 m/s).

The native Space solver owns the rigid bodies, rope length, spring stiffness/damping and hinge limits. Edit them in BuildWorkshop; ApplyImpulses owns the action mappings and DrawHUD measures actual motion. The stands are illustrative; live native diagnostic lines connect each body to its anchor and show the hinge axis. VisualizeConstraints refreshes them each update via the reusable DrawLink function, demonstrating read-only Vec3 and Color input references. They are diagnostic lines, not solid rope or spring meshes. No external media assets are required. Actual Xbox performance and visual quality require hardware testing. Native runtime tests check real joint count, rope motion and constraint length, plus package round-trip.

## Beta 9.1 motion and material study

BuildWorkshop configures native ambient light and reflections and gives the floor and three dynamic bodies distinct metal/roughness values. UpdateMotionFeedback maps actual linear body speed to a clamped 0–0.6 material glow; stationary bodies do not glow. It does not change impulses, mass or constraints. DrawHUD measures each body independently; the hinge meter reports linear motion of the door body rather than angular speed. The native regression exercises all three input-controlled joints, measures movement and bounded glow, checks material parameters and verifies package round-trip. No new assets or script-only behavior. Actual visual and hardware acceptance remain outstanding.
