# Original Xbox guard

The original Xbox has a 733 MHz processor, 64 MiB of memory and an older graphics
chip. The guard tells you early when a project asks more of it than it can give.
It warns; it never stops you compiling or exporting.

## Say what you are building for

Every project stores its target (console, memory and resolution) and saves it
with the project. New projects start as **Original Xbox, 64 MiB, 640 x 480**.
Change it under **Tools > Build / export manager**. The guard is active only when
the target is the original Xbox.

## Where warnings appear

- **Node menus** mark nodes the console can't run with **[no Xbox]**.
- **Adding a node** the console can't run shows why in the status line.
- **Compile** lists the node warnings in the Output Log.
- **Tools > Check Xbox readiness** checks nodes, settings and project files.
- **Export project** runs the same full check after a successful export.

In the Output Log, select a node warning and press **Go to source** to jump to it.

## What is checked

| Area | Problem or warning |
|---|---|
| Nodes | Other consoles and desktop-only nodes, tessellation, shader effects, ray tracing |
| Nodes (notes) | Threads, more than four light nodes on one owner |
| Settings | Memory other than 64 MiB, 1080i |
| Pictures | A side over 2048 px; DDS that isn't DXT1/DXT5 with power-of-two sides |
| Memory | Pictures adding up to more than 32 MiB (a budget, not a hardware limit) |
| Video | Anything but MPEG-1 `.mpg`; a side over 1024 px; larger than 640 x 360 |
| Sound | MP3 and FLAC, which should be cooked to WAV or Ogg |

Severity: **Problem** will not work as it is, **Warning** is likely to look wrong
or run badly, **Note** is worth knowing.

## What it can't tell you

- It reads files and graphs. It does not measure frame rate or memory use.
- Hand-written or imported AngelScript is not analysed.
- Picture memory is estimated from image headers, as if everything were loaded at once.
- A clean result is not proof. Test on [xemu](../project/XEMU_EVIDENCE.md) and, before
  release, on [real hardware](../project/XBOX_HARDWARE_ACCEPTANCE.md).
