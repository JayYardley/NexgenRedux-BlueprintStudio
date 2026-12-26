"""Makes the models used by Blueprint Studio's starter templates.

Original low-poly, vertex-coloured art: no textures, so it stays cheap on the original Xbox.
Needs numpy. The .glb files are kept in the repository; run this only to change them:

    python tools/blueprint/media/make_studio_models.py
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
import make_models as mm  # noqa: E402  (the engine's own glb writer and robot rig)

Mesh, box, lathe, ball, put, matter, rotation = mm.Mesh, mm.box, mm.lathe, mm.ball, mm.put, mm.matter, mm.rotation


def rgb(r, g, b):
    return (r / 255, g / 255, b / 255, 1)


GUN, GUN_LIGHT, GUN_DARK = rgb(52, 58, 66), rgb(96, 104, 114), rgb(28, 31, 36)
SAND, GLOVE, SLEEVE = rgb(176, 148, 104), rgb(44, 42, 40), rgb(78, 86, 70)
CYAN, ORANGE, WARM = rgb(70, 230, 255), rgb(255, 140, 40), rgb(255, 214, 150)


def chamfer(w, h, d, bevel):
    """A closed box with its edges cut. (make_models' rounded box leaves large side faces open.)"""
    half = (w / 2, h / 2, d / 2)
    bevel = min(bevel, 0.45 * min(half))
    points, index = [], {}

    def v(corner, face):
        # The corner's vertex lying on the face of one axis: full out on that axis, cut in on the others.
        key = (corner, face)
        if key not in index:
            index[key] = len(points)
            points.append([corner[i] * (half[i] - (0 if i == face else bevel)) for i in range(3)])
        return index[key]

    polygons = []
    for axis in range(3):
        a, b = (axis + 1) % 3, (axis + 2) % 3
        for sign in (-1, 1):
            face = []
            for sa, sb in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                c = [0, 0, 0]
                c[axis], c[a], c[b] = sign, sa, sb
                face.append(v(tuple(c), axis))
            polygons.append(face)
        for sa in (-1, 1):
            for sb in (-1, 1):
                ends = []
                for end in (-1, 1):
                    c = [0, 0, 0]
                    c[axis], c[a], c[b] = end, sa, sb
                    ends.append(tuple(c))
                polygons.append([v(ends[0], a), v(ends[0], b), v(ends[1], b), v(ends[1], a)])
    for x in (-1, 1):
        for y in (-1, 1):
            for z in (-1, 1):
                polygons.append([v((x, y, z), 0), v((x, y, z), 1), v((x, y, z), 2)])
    tris = []
    for poly in polygons:
        for i in range(1, len(poly) - 1):
            tri = [poly[0], poly[i], poly[i + 1]]
            pa, pb, pc = (np.array(points[k]) for k in tri)
            if np.dot(np.cross(pb - pa, pc - pa), pa + pb + pc) < 0:
                tri = [tri[0], tri[2], tri[1]]
            tris.append(tri)
    return points, [p for p in points], tris


def block(mesh, size, at, color, turn=None, bevel=0.0, bones=None):
    put(mesh, chamfer(*size, bevel) if bevel > 0 else box(*size), color, at, turn, bones=bones)


def tube(mesh, r, z0, z1, at, color, sides=8):
    """A round bar along z."""
    put(mesh, lathe([(0.001, z0), (r, z0), (r, z1), (0.001, z1)], sides), color, at, rotation(x=90))


def glowing(mesh):
    """One part per glow colour: the light a material gives off is its own, not the vertex colour."""
    parts = {}
    for tri in mesh.t:
        colour = tuple(mesh.c[tri[0]])
        part = parts.setdefault(colour, Mesh())
        base = len(part.p)
        for i in tri:
            part.p.append(mesh.p[i])
            part.n.append(mesh.n[i])
            part.c.append(mesh.c[i])
            part.j.append(mesh.j[i])
            part.w.append(mesh.w[i])
        part.t.append([base, base + 1, base + 2])
    out = []
    for colour, part in parts.items():
        material = matter(glow=True)
        material['emissiveFactor'] = [round(c, 3) for c in colour[:3]]
        out.append((part, material))
    return out


def save(name, body, glow=None):
    mm.save(name, [(body.flat(), matter())] + (glowing(glow.flat()) if glow is not None else []))


# --- Guns. They point along +z, the grip near the origin. ---

def rifle_parts(body, glow, at=(0, 0, 0)):
    o = np.array(at, float)

    def b(size, p, color, turn=None, bevel=0.008):
        block(body, size, o + p, color, turn, bevel)

    b((0.07, 0.10, 0.34), (0, 0.05, 0.08), GUN, bevel=0.015)            # receiver
    b((0.074, 0.03, 0.30), (0, 0.105, 0.09), GUN_DARK)                  # top rail
    for i in range(7):
        b((0.05, 0.012, 0.018), (0, 0.126, -0.03 + i * 0.04), GUN_LIGHT, bevel=0)
    b((0.082, 0.088, 0.24), (0, 0.05, 0.37), SAND, bevel=0.018)         # handguard
    for i in range(4):
        b((0.086, 0.018, 0.028), (0, 0.05, 0.29 + i * 0.05), GUN_DARK, bevel=0)
    tube(body, 0.018, 0.0, 0.18, o + (0, 0.062, 0.48), GUN_DARK)        # barrel
    tube(body, 0.028, 0.0, 0.07, o + (0, 0.062, 0.64), GUN)             # muzzle brake
    b((0.012, 0.055, 0.022), (0, 0.14, 0.45), GUN_DARK, bevel=0)        # front post
    b((0.052, 0.19, 0.085), (0, -0.085, 0.13), GUN_DARK, rotation(x=-14))  # magazine
    b((0.056, 0.14, 0.066), (0, -0.055, -0.035), GUN_DARK, rotation(x=18))  # grip
    b((0.062, 0.095, 0.20), (0, 0.035, -0.19), SAND, bevel=0.015)       # stock
    b((0.066, 0.13, 0.045), (0, 0.02, -0.30), GUN_DARK)
    # Sight: an open frame with a glowing dot.
    b((0.062, 0.02, 0.085), (0, 0.135, 0.03), GUN)
    for side in (-1, 1):
        b((0.01, 0.062, 0.07), (side * 0.03, 0.172, 0.03), GUN, bevel=0)
    b((0.07, 0.01, 0.07), (0, 0.207, 0.03), GUN, bevel=0)
    block(glow, (0.008, 0.008, 0.004), o + (0, 0.17, 0.03), rgb(255, 60, 40))
    for side in (-1, 1):
        block(glow, (0.003, 0.012, 0.09), o + (side * 0.037, 0.055, 0.06), CYAN)


def limb(mesh, a, b, r, color):
    """A six-sided bar from a to b."""
    a, b = np.array(a, float), np.array(b, float)
    d = b - a
    length = float(np.linalg.norm(d))
    y = d / length
    x = np.cross(y, (0, 0, 1) if abs(y[2]) < 0.9 else (1, 0, 0))
    x /= np.linalg.norm(x)
    turn = np.column_stack([x, y, np.cross(x, y)])
    put(mesh, lathe([(0.001, 0), (r * 1.15, 0.01), (r, length), (0.001, length + 0.01)], 8), color, a, turn)


# The first person view: rifle and arms, placed as seen from an eye at the origin looking along +z.
# x is to the player's left, so the gun sits on the right at negative x.
HOLD = np.array((-0.2, -0.23, 0.46))


def viewmodel():
    body, glow = Mesh(), Mesh()
    rifle_parts(body, glow, HOLD)
    # Right hand on the grip, left hand under the handguard.
    block(body, (0.085, 0.08, 0.09), HOLD + (-0.008, -0.055, -0.04), GLOVE, rotation(x=18), 0.025)
    limb(body, HOLD + (-0.16, -0.2, -0.34), HOLD + (-0.02, -0.075, -0.07), 0.052, SLEEVE)
    block(body, (0.11, 0.06, 0.10), HOLD + (0.012, -0.012, 0.35), GLOVE, bevel=0.022)
    limb(body, HOLD + (0.34, -0.2, -0.05), HOLD + (0.045, -0.035, 0.33), 0.052, SLEEVE)
    block(glow, (0.035, 0.006, 0.035), HOLD + (0.17, -0.085, 0.165), CYAN, rotation(z=28))  # wrist screen
    save('studio-viewmodel', body, glow)


def muzzle_flash():
    body, glow = Mesh(), Mesh()
    at = HOLD + (0, 0.062, 0.76)
    block(body, (0.001, 0.001, 0.001), at, GUN_DARK)
    for turn in (0, 45, 90, 135):
        block(glow, (0.16, 0.018, 0.012), at, ORANGE, rotation(z=turn))
    block(glow, (0.05, 0.05, 0.11), at, WARM, rotation(z=45), 0.015)
    save('studio-flash', body, glow)


def rifle_world():
    body, glow = Mesh(), Mesh()
    rifle_parts(body, glow)
    save('studio-rifle', body, glow)


# --- Soldiers: the robot's bones and animations with a different body. ---

def soldier(name, cloth, vest, visor, plate, legs_only=False):
    captured = {}
    real = mm.save
    mm.save = lambda _n, _parts, bones=None, animations=None: captured.update(bones=bones, animations=animations)
    try:
        mm.robot()
    finally:
        mm.save = real
    bones = captured['bones']
    at = []
    for _, parent, place in (b[:3] for b in bones):
        at.append(np.array(place, float) + (at[parent] if parent >= 0 else 0))
    body, glow = Mesh(), Mesh()
    skin, boot, strap = rgb(190, 142, 112), rgb(40, 34, 30), rgb(34, 36, 38)

    def b(bone, size, offset, color, bevel=0.03, mesh=body):
        if legs_only and bone not in (0, 7, 8, 9, 10):
            return
        block(mesh, size, at[bone] + offset, color, bevel=bevel, bones=bone)

    b(0, (0.36, 0.2, 0.24), (0, 0, 0), cloth, 0.06)
    b(0, (0.38, 0.06, 0.26), (0, 0.08, 0), strap, 0.01)
    b(1, (0.42, 0.44, 0.24), (0, 0.16, 0), cloth, 0.08)
    b(1, (0.45, 0.30, 0.30), (0, 0.19, 0.005), vest, 0.06)             # body armour
    b(1, (0.26, 0.16, 0.04), (0, 0.22, 0.165), plate, 0.012)
    for x in (-0.13, 0, 0.13):
        b(1, (0.1, 0.11, 0.07), (x, 0.06, 0.17), strap, 0.016)         # pouches
    b(1, (0.3, 0.34, 0.13), (0, 0.18, -0.21), strap, 0.05)             # pack
    b(1, (0.05, 0.008, 0.01), (0.11, 0.31, 0.19), visor, 0, glow)
    b(1, (0.12, 0.12, 0.12), (0, 0.42, 0), skin, 0.04)
    b(2, (0.25, 0.25, 0.25), (0, 0.10, 0), skin, 0.08)
    b(2, (0.31, 0.17, 0.32), (0, 0.22, -0.01), vest, 0.075)            # helmet
    b(2, (0.33, 0.035, 0.34), (0, 0.155, -0.01), strap, 0.01)
    b(2, (0.27, 0.10, 0.06), (0, 0.05, 0.11), strap, 0.025)            # face cover
    b(2, (0.24, 0.045, 0.02), (0, 0.125, 0.13), visor, 0.006, glow)
    for upper, lower, side in ((3, 4, 1), (5, 6, -1)):
        b(upper, (0.19, 0.12, 0.2), (side * 0.01, 0.0, 0), plate, 0.05)
        if not legs_only:
            limb_bone(body, at[upper], at[lower], 0.072, cloth, upper)
            limb_bone(body, at[lower], at[lower] + (0, -0.2, 0), 0.062, cloth, lower)
        b(lower, (0.1, 0.11, 0.11), (0, -0.25, 0), strap, 0.035)
    for upper, lower in ((7, 8), (9, 10)):
        limb_bone(body, at[upper], at[lower], 0.095, cloth, upper)
        limb_bone(body, at[lower], at[lower] + (0, -0.29, 0), 0.08, cloth, lower)
        b(lower, (0.13, 0.11, 0.05), (0, 0.0, 0.085), plate, 0.02)     # knee pad
        b(lower, (0.18, 0.15, 0.3), (0, -0.31, 0.04), boot, 0.05)
    b(11, (0.012, 0.1, 0.012), (-0.02, -0.02, -0.06), strap, 0)        # radio aerial
    real_dir = mm.MEDIA
    mm.save(name, [(body.flat(), matter())] + glowing(glow.flat()), bones, captured['animations'])
    mm.MEDIA = real_dir


def limb_bone(mesh, a, b, r, color, bone):
    a, b = np.array(a, float), np.array(b, float)
    d = a - b
    length = float(np.linalg.norm(d))
    put(mesh, lathe([(0.001, -length), (r * 0.82, -length + 0.02), (r, -0.02), (0.001, 0.03)], 8), color, a, bones=bone)


# --- The level. Each is centred on its own middle, matching its box collider. ---

CONCRETE, CONCRETE_DARK, STEEL = rgb(128, 132, 140), rgb(86, 90, 100), rgb(62, 70, 84)


def crate():
    body, glow = Mesh(), Mesh()
    w, h, d = 1.6, 1.6, 1.6
    block(body, (w - 0.08, h - 0.08, d - 0.08), (0, 0, 0), rgb(96, 104, 82), bevel=0.04)
    edge = rgb(52, 58, 50)
    for x in (-1, 1):
        for z in (-1, 1):
            block(body, (0.12, h, 0.12), (x * 0.74, 0, z * 0.74), edge)
        for y in (-1, 1):
            block(body, (0.12, 0.12, d), (x * 0.74, y * 0.74, 0), edge)
            block(body, (w, 0.12, 0.12), (0, y * 0.74, x * 0.74), edge)
        block(body, (0.5, 0.18, 0.02), (0, 0.2, x * 0.775), rgb(212, 190, 120))
        block(glow, (0.16, 0.035, 0.02), (x * 0.45, -0.45, 0.776), ORANGE)
    save('studio-crate', body, glow)


def barrier():
    body = Mesh()
    block(body, (2.4, 0.3, 0.7), (0, -0.4, 0), CONCRETE_DARK, bevel=0.06)
    block(body, (2.4, 0.8, 0.36), (0, 0.1, 0), CONCRETE, bevel=0.08)
    for i in range(12):                                                 # a hazard stripe along the top
        block(body, (0.19, 0.12, 0.4), (-1.05 + i * 0.19, 0.3, 0), rgb(214, 164, 44) if i % 2 == 0 else GUN_DARK)
    save('studio-barrier', body)
    save('studio-barrier-side', turned(body))


def container(name, colour, dark):
    body, glow = Mesh(), Mesh()
    block(body, (6.0, 2.6, 2.4), (0, 0, 0), colour, bevel=0.04)
    for i in range(13):
        for z in (-1.22, 1.22):
            block(body, (0.16, 2.2, 0.06), (-2.7 + i * 0.45, 0, z), dark)
    for y in (-1.27, 1.27):
        block(body, (6.06, 0.14, 2.46), (0, y, 0), STEEL)
    for x in (-3.0, 3.0):
        for z in (-1.17, 1.17):
            block(body, (0.14, 2.66, 0.14), (x, 0, z), STEEL)
        for z in (-0.6, -0.2, 0.2, 0.6):
            block(body, (0.05, 2.3, 0.05), (x * 1.008, 0, z), GUN_LIGHT)
    block(glow, (0.7, 0.05, 0.02), (-2.1, 0.85, 1.265), WARM)
    save(name, body, glow)


def floor():
    body, glow = Mesh(), Mesh()
    rng = np.random.default_rng(3)
    n, s = 20, 2.0
    block(body, (n * s, 0.02, n * s), (0, -0.03, 0), rgb(34, 38, 46))
    for i in range(n):
        for k in range(n):
            shade = int(rng.integers(-6, 7))
            base = 66 if (i + k) % 2 else 74
            x, z = (i - n / 2 + 0.5) * s, (k - n / 2 + 0.5) * s
            put(body, ([(-0.97, 0, -0.97), (0.97, 0, -0.97), (0.97, 0, 0.97), (-0.97, 0, 0.97)], [(0, 1, 0)] * 4, [[0, 2, 1], [0, 3, 2]]),
                rgb(base + shade, base + 5 + shade, base + 15 + shade), (x, 0, z))
    for z in (-12, 0, 12):
        for i in range(-8, 9):
            block(body, (1.1, 0.01, 0.14), (i * 2.0, 0.006, z), rgb(196, 160, 60))
    for x in (-13, 13):
        block(glow, (0.08, 0.012, 34), (x, 0.008, 0), rgb(30, 120, 150))
    save('studio-floor', body, glow)


def wall():
    """40 metres of panelled wall, 3.2 high and 1 thick."""
    body, glow = Mesh(), Mesh()
    block(body, (40, 3.2, 0.8), (0, 0, 0), CONCRETE_DARK)
    for i in range(10):
        x = -18 + i * 4
        for z in (-0.44, 0.44):
            block(body, (3.5, 2.2, 0.1), (x, -0.15, z), CONCRETE)
            block(body, (0.5, 3.2, 0.2), (x + 2, 0, z), STEEL)
        for z in (-0.5, 0.5):
            block(glow, (2.4, 0.06, 0.03), (x, 1.18, z), CYAN if i % 2 else ORANGE)
    block(body, (40.2, 0.22, 1.1), (0, 1.55, 0), STEEL)
    save('studio-wall', body, glow)
    save('studio-wall-side', turned(body), turned(glow))


def turned(mesh):
    """A quarter turn about y, so a prop can run north to south with a matching box collider."""
    mesh.p = [[p[2], p[1], -p[0]] for p in mesh.p]
    mesh.n = [[n[2], n[1], -n[0]] for n in mesh.n]
    return mesh


def lamp():
    body, glow = Mesh(), Mesh()
    block(body, (0.7, 0.3, 0.7), (0, -1.85, 0), CONCRETE_DARK, bevel=0.07)
    block(body, (0.16, 3.7, 0.16), (0, 0, 0), STEEL, bevel=0.04)
    block(body, (0.9, 0.18, 0.4), (0, 1.9, 0), GUN_DARK, bevel=0.06)
    block(glow, (0.75, 0.05, 0.3), (0, 1.79, 0), WARM)
    block(glow, (0.03, 2.2, 0.03), (0, -0.2, 0.09), CYAN)
    save('studio-lamp', body, glow)


def tower():
    """A distant building with lit windows, 8 x 18 x 8."""
    body, glow = Mesh(), Mesh()
    rng = np.random.default_rng(9)
    block(body, (8, 18, 8), (0, 0, 0), rgb(34, 42, 64))
    block(body, (5, 2, 5), (0, 10, 0), rgb(28, 34, 52))
    block(body, (0.2, 3, 0.2), (1.5, 12.5, 0), STEEL)
    for row in range(11):
        for col in range(5):
            for z in (-4.03, 4.03):
                if rng.random() < 0.4:
                    block(glow, (0.8, 0.5, 0.04), (-2.8 + col * 1.4, -7.5 + row * 1.5, z), WARM if rng.random() < 0.75 else CYAN)
    block(glow, (0.3, 0.3, 0.3), (1.5, 14.1, 0), rgb(255, 50, 50))
    save('studio-tower', body, glow)


# --- Flight and rolling ball course. Each is exactly the size of the collider it replaces. ---

NEON = {'cyan': CYAN, 'orange': ORANGE, 'green': rgb(70, 255, 140)}


def beam(name, size, trim, color=STEEL):
    """A steel block with glowing lines along its longest axis, on both faces."""
    body, glow = Mesh(), Mesh()
    w, h, d = size
    block(body, size, (0, 0, 0), color, bevel=0.06)
    axis = int(np.argmax(size))
    for side in (-1, 1):
        line, at = [w * 0.9, h * 0.9, d * 0.9], [0.0, 0.0, 0.0]
        face = 0 if axis == 2 else 2
        for i in range(3):
            if i != axis:
                line[i] = 0.07
        line[face] = 0.03
        at[face] = side * (size[face] / 2 + 0.01)
        block(glow, tuple(line), tuple(at), trim)
    save(name, body, glow)


def hangar():
    body, glow = Mesh(), Mesh()
    block(body, (5, 3, 8), (0, 0, 0), rgb(70, 80, 100), bevel=0.25)
    for i in range(8):
        block(body, (5.04, 2.7, 0.18), (0, -0.05, -3.5 + i), rgb(52, 62, 82))
    for side in (-1, 1):
        block(glow, (0.04, 0.12, 7.4), (side * 2.53, 0.9, 0), WARM)
        for z in (-2.4, 0, 2.4):
            block(glow, (0.04, 0.6, 0.9), (side * 2.53, -0.5, z), CYAN)
    save('studio-hangar', body, glow)


def control_tower():
    body, glow = Mesh(), Mesh()
    block(body, (1.7, 10, 1.7), (0, 0, 0), rgb(86, 94, 112), bevel=0.3)
    block(body, (2.5, 1.6, 2.5), (0, 3.9, 0), GUN_DARK, bevel=0.2)
    block(glow, (2.54, 0.55, 2.2), (0, 4.0, 0), CYAN)
    block(glow, (2.2, 0.55, 2.54), (0, 4.0, 0), CYAN)
    for y in (-3, -1, 1):
        block(glow, (0.25, 0.5, 1.75), (0, y, 0), WARM)
    save('studio-control-tower', body, glow)


def course():
    beam('studio-gate-post', (0.7, 4, 0.7), NEON['cyan'])
    beam('studio-gate-header', (6.7, 0.4, 0.7), NEON['cyan'])
    beam('studio-gate-post-tall', (0.7, 6, 0.7), NEON['cyan'])
    beam('studio-finish-post', (0.5, 3, 0.5), NEON['green'])
    beam('studio-finish-header', (7.5, 0.4, 0.5), NEON['green'])
    beam('studio-finish', (7, 0.5, 2), NEON['green'])
    beam('studio-rail', (0.45, 0.7, 22), NEON['orange'])
    beam('studio-tower-cap', (4, 0.4, 4), NEON['cyan'])
    hangar()
    control_tower()
    body, glow = Mesh(), Mesh()                                        # slalom block
    block(body, (2, 2, 2), (0, 0, 0), rgb(150, 82, 40), bevel=0.2)
    block(glow, (2.02, 0.16, 1.7), (0, 0.3, 0), ORANGE)
    block(glow, (1.7, 0.16, 2.02), (0, 0.3, 0), ORANGE)
    save('studio-slalom', body, glow)


# --- The jet. Its nose points along -z, the way the flight template starts. ---

def wedge(mesh, points, thick, color):
    """A flat plate from an outline in x and z (anticlockwise seen from above), 'thick' tall."""
    n = len(points)
    p = [(x, thick / 2, z) for x, z in points] + [(x, -thick / 2, z) for x, z in points]
    tris = []
    for i in range(1, n - 1):
        tris += [[0, i, i + 1], [n, n + i + 1, n + i]]
    for i in range(n):
        j = (i + 1) % n
        tris += [[i, n + i, n + j], [i, n + j, j]]
    centre = np.mean(np.array(p), axis=0)
    fixed = []
    for tri in tris:
        a, b, c = (np.array(p[k]) for k in tri)
        out = np.cross(b - a, c - a)
        fixed.append(tri if np.dot(out, (a + b + c) / 3 - centre) >= 0 else [tri[0], tri[2], tri[1]])
    put(mesh, (p, [(0, 1, 0)] * len(p), fixed), color)


def jet():
    hull, hull_dark, accent = rgb(176, 186, 200), rgb(92, 102, 120), rgb(232, 120, 44)
    body, glow = Mesh(), Mesh()                                        # fuselage and engines
    put(body, lathe([(0.001, -1.35), (0.07, -1.1), (0.2, -0.7), (0.3, -0.1), (0.31, 0.6), (0.24, 1.05), (0.001, 1.05)], 10),
        hull, (0, 0, 0), rotation(x=90), (1, 1, 0.78))
    for side in (-1, 1):
        block(body, (0.22, 0.24, 1.1), (side * 0.3, -0.03, 0.45), hull_dark, bevel=0.07)
        block(glow, (0.13, 0.13, 0.05), (side * 0.3, -0.03, 1.02), ORANGE)
    save('studio-jet', body, glow)
    body, glow = Mesh(), Mesh()                                        # main wing
    for side in (-1, 1):
        wedge(body, [(side * 0.2, -0.4), (side * 1.65, 0.3), (side * 1.65, 0.52), (side * 0.2, 0.42)], 0.07, hull)
        block(body, (0.09, 0.09, 0.55), (side * 1.66, 0, 0.38), accent, bevel=0.03)
        block(glow, (0.04, 0.04, 0.04), (side * 1.7, 0, 0.09), rgb(255, 60, 50) if side < 0 else rgb(60, 255, 120))
    save('studio-jet-wing', body, glow)
    body = Mesh()                                                      # tail plane
    for side in (-1, 1):
        wedge(body, [(side * 0.15, -0.22), (side * 0.75, 0.1), (side * 0.75, 0.24), (side * 0.15, 0.2)], 0.06, hull_dark)
    save('studio-jet-tail', body)
    body = Mesh()                                                      # fin
    block(body, (0.07, 0.62, 0.3), (0, 0, 0.06), accent, rotation(x=30), 0.025)
    save('studio-jet-fin', body)
    body, glow = Mesh(), Mesh()                                        # canopy
    block(body, (0.001, 0.001, 0.001), (0, 0, 0), GUN_DARK)
    put(glow, ball(0.2, 10), rgb(40, 120, 160), (0, -0.04, 0), None, (0.85, 0.7, 2.0))
    save('studio-jet-cockpit', body, glow)


def tree():
    """A pine, 1.6 tall and centred, for scattering as copies."""
    body = Mesh()
    put(body, lathe([(0.001, -0.8), (0.1, -0.8), (0.08, -0.35), (0.001, -0.35)], 6), rgb(96, 70, 48))
    for low, high, r, shade in ((-0.5, 0.15, 0.55, 0), (-0.15, 0.5, 0.43, 10), (0.2, 0.8, 0.3, 20)):
        put(body, lathe([(0.001, low), (r, low), (0.001, high)], 7), rgb(46 + shade, 94 + shade, 62 + shade))
    save('studio-tree', body)


def main():
    mm.MEDIA = HERE
    viewmodel()
    muzzle_flash()
    rifle_world()
    soldier('studio-soldier', rgb(64, 82, 104), rgb(44, 58, 78), CYAN, rgb(120, 140, 164))
    soldier('studio-body', rgb(64, 82, 104), rgb(44, 58, 78), CYAN, rgb(120, 140, 164), legs_only=True)
    soldier('studio-enemy', rgb(108, 62, 50), rgb(62, 36, 34), rgb(255, 70, 40), rgb(160, 92, 60))
    crate()
    barrier()
    container('studio-container-red', rgb(150, 62, 48), rgb(116, 46, 38))
    container('studio-container-blue', rgb(48, 92, 132), rgb(36, 70, 104))
    floor()
    wall()
    lamp()
    tower()
    course()
    jet()
    tree()


if __name__ == '__main__':
    main()
