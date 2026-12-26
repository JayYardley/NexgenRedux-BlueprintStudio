# Everyday nodes: maths, text and logging

[← All Studio documentation](../../README.md)

Search the node library by the names below. Angles are in **radians**; multiply degrees by 0.0174533 to convert.

## Maths

| Node | Gives you |
| :--- | :--- |
| Absolute value | The size of a number, without its sign |
| Square root, Power | √a, and base raised to exponent |
| Floor, Ceiling | The whole number below or above |
| Fraction | The part after the decimal point |
| Sine, Cosine, Tangent | Trigonometry |
| Arc sine, Arc cosine, Arc tangent | The angle back from a ratio |
| Angle of (y, x) | The direction towards a point, correct in all four quadrants |
| Natural logarithm, Base 10 logarithm | Logarithms |

These work on `float`. Clamp, lerp, remap, wrap, min, max and random numbers are in the **Maths** category.

## Text

| Node | Gives you |
| :--- | :--- |
| Number to text | A number as text, with 2 decimal places unless you change `precision` |
| Format integer | A whole number as text |
| Text length | How many bytes the text holds (accented letters count as more than one) |
| Part of text | A slice, from `start`; `count` of -1 means to the end |
| Find in text | Where `find` first appears, or -1 |
| Text to whole number, Text to number | Reads a number from text; gives 0 if there is none |

**Number to text** takes a `double`. Put a *Convert float to double* node in front of a `float`.

## Logging

**Print to log** writes a line to the engine's log, prefixed with `script:`. It does not draw on screen; to show text in the game, use a canvas text or widget node.

## Simple game AI

These are in the Node Library under **Flow / AI** and **Math / AI**.

- **Priority Selector**: runs the first branch whose condition is true, else
  **otherwise**. For example: attack, else chase, else patrol.
- **Cooldown**: runs **body** at most once every so many seconds. Wire the
  update event's delta time into **dt**. Time only counts down while the flow
  reaches the node.
- **Is in view cone**: true when a target is within range and within
  **halfAngle** degrees of the way you face. It does not check for walls.

For movement, use **Distance (Vec3)** and **Move towards (Vec3)**.

This is not a behaviour tree editor; it is enough for simple enemies.
