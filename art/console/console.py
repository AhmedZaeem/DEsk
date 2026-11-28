"""The Control Panel at the back left of the desk (map_console, draw.c),
stowed, made in Blender -- and since rr/console (Red Ronin, 2026-11-26) a
lacquered tansu, the instrument cabinet of a ronin's night study: the panel
and the carcass in roiro (black urushi, rubbed and polished), the cheeks and
the lid in negoro (vermilion over black, rubbed through where hands take
hold of it), forged iron kanagu wrapped round the cheeks' front corners,
and in the plinth two shallow drawers, Wi-Fi's and Bluetooth's, each with a
small brass pull (draw.c draws their names and the drawers pulled out).
The tracer's materials and kanagu are the same (draw.c cc_kanagu,
MID_CC_IRON; room.glsl).

Blender is not on the machine the desk is built on; it is run in Docker:

    docker run --rm -u $(id -u):$(id -g) -e HOME=/tmp -v $PWD:/work -w /work \
        IMAGE blender -b --factory-startup -P art/console/console.py -- art/console \
        [--samples N] [--keep DIR]

where IMAGE is archlinux with `pacman -Syu blender` (made with Blender 5.3).

What follows is the set as it was before, as a radio console, which is the
shape it keeps: the room's tracer leaves it out of the desk's
sheet, and this picture of it, rendered once, is what is on the desk
instead. It slides out only in its own view, which is still traced.

Stowed, it has gone back into the desk's far edge as far as leaves the
front of it in view (cc_stow_at) -- the nameplate's ledge on the plinth,
the cheeks either end, and along the panel's lip the open tray of five
brass seals over their pads of vermilion (LOCK, SLEEP, AIRPLANE, POWER
SAVE, DISPLAY), the seal box's lid behind them -- and nothing of it past
the far edge exists. (2026-11-27, the redesign: the radio set's pilot
lenses, its glass-capped buttons and the walnut lid with four more on it
are gone; nothing on the cabinet is lit.) All of it is the tracer's to the
hundredth: the case and the panel in roiro, the cheeks, the tray and the
lid black over vermilion, worn red at the arrises, the kanagu in iron.
It stands in the room the pictures of the desk's things share
(art/case.py).

What the tracer cannot afford and Blender can: the lacquer's slow waves,
the wear, the brass gone over where nobody touches it, and the light the
desk and the machine throw into each other.

What is printed on it -- the nameplate and its legend -- is drawn over it
by draw.c (console_idle), as it was over the traced set.

How much of it shows, and how the lamp falls on it, follow the shape of the
screen and the width of the desk, so it is rendered for the twelve shapes
and three desks, and laid by its cheeks (front, top, the right one's side
and the left one's inside), its panel, its plinth and the desk at its foot
(console_case_pieces in draw.c).

    blender -b --factory-startup -P art/console/console.py -- art/console
        [--quick] [--samples N] [--only A[,A...]] [--hx H[,H...]] [--ppu N]
        [--dump DIR]

gives console-case.bin and console-case.h. Made with Blender 4.5, and
again (the tansu) with 5.3.
"""

import math
import os
import sys

import bpy

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import case  # noqa: E402

# ---- the set: map_console and RM_CC_* in draw.c, on the desk the room was
# designed on (it moves out with the corner of a wider one)
CC_X0 = -15.20
CC_X1 = -5.10
CC_PLATE_X0 = -15.05
CC_CHEEK = 0.72
CC_PLINTH = 0.50
CC_LEDGE = 0.95
CC_LEDGE_X1 = -11.50
CC_PY0, CC_PZ0, CC_PY1, CC_PZ1 = 0.95, -5.70, 3.30, -8.20
CC_TY0, CC_TZ0, CC_TY1, CC_TZ1 = 3.30, -8.20, 5.918, -9.447
CC_ZB = -10.60
CC_BODY_Z0 = -8.95        # the carcass's front, behind the tower's back
CC_SKIN = 0.17
CC_PLINTH_Z0 = CC_PZ0 - 0.05
# rr/console (2026-11-27, the redesign): the radio set's face is gone. What
# shows of it from the desk is the lip of the panel: the open tray of brass
# seals along it (draw.c CC_TRAY_*, CC[CC_LOCK..]: LOCK, SLEEP, AIRPLANE,
# POWER SAVE, DISPLAY, each standing over its pad of vermilion), and the
# front of the seal box's lid (CC_LID_*) behind them.
CC_SEAL_R = 0.19
CC_SEAL_S = -1.22
CC_SEALS = (-3.75, -2.95, -2.15, -1.35, -0.55)
CC_TRAY_U0, CC_TRAY_U1, CC_TRAY_HS = -4.20, -0.20, 0.34
CC_LID_U0, CC_LID_U1 = -4.05, -1.35
CC_LID_S0, CC_LID_S1 = -0.55, 1.50
CC_LID_N0, CC_LID_N1 = 0.40, 0.54
CC_LID_HINGE_S = 1.58
# how far round it the desk is rendered for its shadow -- to the left, away
# from the lamp (what its cheeks throw goes on back past the far edge), to
# the right, and in front of its ledge
SPILL = (3.0, 1.5, 1.5)


def place(room):
    """The set's left and right ends, out with the corner of a wider desk,
    and the z it carries stowed (cc_dz(0, aspect): back far enough for a
    fifth of the way up its panel, just above the lamps, to be on the line
    of the frame's top)."""
    g = room.grow
    k = 0.15
    y = CC_PY0 + (CC_PY1 - CC_PY0) * k
    z = CC_PZ0 + (CC_PZ1 - CC_PZ0) * k
    dz = -(z - room.hidden_z(y))
    return CC_X0 - g, CC_X1 - g, dz


class Face:
    """cc_face_build: a sloped face of the set -- its middle, and across it,
    up it towards the back, and out of it."""

    def __init__(self, x0, x1, y0, z0, y1, z1):
        dy, dz = y1 - y0, z1 - z0
        ln = math.hypot(dy, dz)
        self.o = ((x0 + x1) * 0.5, (y0 + y1) * 0.5, (z0 + z1) * 0.5)
        self.s = (0.0, dy / ln, dz / ln)
        self.n = (0.0, -self.s[2], self.s[1])
        self.half = ln * 0.5
        # the turn about x that puts a box's y on n (and its z on -s)
        self.turn = math.atan2(self.n[2], self.n[1])

    def at(self, u, n, s, dz=0.0):
        """cc_world: a point on the face, in the room."""
        return (self.o[0] + u,
                self.o[1] + self.n[1] * n + self.s[1] * s,
                self.o[2] + self.n[2] * n + self.s[2] * s + dz)


def faces(room):
    x0, x1, dz = place(room)
    return (Face(x0, x1, CC_PY0, CC_PZ0, CC_PY1, CC_PZ1),
            Face(x0, x1, CC_TY0, CC_TZ0, CC_TY1, CC_TZ1), dz)


# ---- materials, their patterns fixed to the set (an empty at its middle)

TEX = []


def coords(g):
    tc = g.n.new('ShaderNodeTexCoord')
    TEX.append(tc)
    return tc.outputs['Object']


def finish(g, b, base, rough, geo, dust, edge, metal=False):
    """shade_surface's wear and dust over a base."""
    wear = g.math('MULTIPLY', g.arris(geo), min(edge * 0.4, 1.0))
    if metal:
        base = g.mix(g.math('MULTIPLY', wear, 0.45), base, (0.95, 0.80, 0.42))
        rough = g.math('SUBTRACT', rough, g.math('MULTIPLY', wear, 0.11))
    else:
        base = g.mix(g.math('MULTIPLY', wear, 0.55), base, g.vmath('SCALE', base, scale=1.30))
        rough = g.math('SUBTRACT', rough, g.math('MULTIPLY', wear, 0.14))
    settle = g.settle(geo, dust)
    base = g.mix(g.math('MULTIPLY', settle, 0.16), base, case.DUST)
    rough = g.math('ADD', rough, g.math('MULTIPLY', settle, 0.22), clamp=True)
    g.link(base, b.inputs['Base Color'])
    g.link(rough, b.inputs['Roughness'])


def crinkle(name, rough):
    """MID_CC_STEEL and MID_CC_PANEL: crinkle-finish black, a hard shell
    over a surface that is not quite flat -- the finish put on a panel so
    that it will not shine."""
    m = case.principled(name, (0.04, 0.04, 0.045), coat=0.12, coat_rough=0.40)
    g = case.Graph(m.node_tree)
    b = m.node_tree.nodes['Principled BSDF']
    geo = g.geometry()
    p = coords(g)
    t = g.smooth(g.noise(p, 30.0, detail=3.0), 0.30, 0.70, interp='LINEAR')
    crin = g.smooth(g.noise(p, 90.0, detail=2.0), 0.25, 0.75, interp='LINEAR')
    base = g.mix(t, (0.026, 0.027, 0.030), (0.062, 0.063, 0.069))
    base = g.vmath('SCALE', base, scale=g.math('ADD', 0.88, g.math('MULTIPLY', crin, 0.26)))
    n = g.bump(g.noise(p, 170.0, detail=3.0, rough=0.6), 0.12, 0.003)
    g.link(n, b.inputs['Normal'])
    g.link(n, b.inputs['Coat Normal'])
    finish(g, b, base, rough, geo, 0.65, 1.0)
    return m


def brass():
    """MID_CC_BRASS: turned, lacquered once, handled since."""
    m = case.principled('brass', (0.70, 0.55, 0.24), metal=1.0)
    g = case.Graph(m.node_tree)
    b = m.node_tree.nodes['Principled BSDF']
    geo = g.geometry()
    p = coords(g)
    brush = g.smooth(g.noise(p, 40.0, detail=1.0), 0.30, 0.70, interp='LINEAR')
    # less handled the higher it is (lac), and the lip of the panel is low
    tarn = g.math('MULTIPLY', g.smooth(g.noise(p, 4.2, detail=3.0), 0.40, 0.68), 0.62)
    base = g.mix(g.math('MULTIPLY', tarn, 0.62), (0.800, 0.620, 0.266), (0.352, 0.286, 0.150))
    base = g.vmath('SCALE', base, scale=g.math('ADD', 0.90, g.math('MULTIPLY', brush, 0.18)))
    rough = g.math('ADD', g.math('ADD', 0.245, g.math('MULTIPLY', brush, 0.13)),
                   g.math('MULTIPLY', tarn, 0.30))
    finish(g, b, base, rough, geo, 0.35, 1.0, metal=True)
    return m


def walnut():
    """MID_CC_CHEEK: walnut_at, its rings across the depth of the cheek, a
    satin coat, and the set's been taken hold of by them."""
    m = case.principled('walnut', (0.15, 0.07, 0.03), coat=0.24, coat_rough=0.23)
    g = case.Graph(m.node_tree)
    b = m.node_tree.nodes['Principled BSDF']
    geo = g.geometry()
    p = coords(g)
    # rings across the depth of the cheek (walnut_at's u is the room's z),
    # seven to ten to a unit, wandering a little; latewood a narrow band
    wave = g.n.new('ShaderNodeTexWave')
    wave.wave_type = 'BANDS'
    wave.bands_direction = 'Y'          # Blender's y: the room's depth
    wave.wave_profile = 'SIN'
    wave.inputs['Scale'].default_value = 8.5
    wave.inputs['Distortion'].default_value = 1.6
    wave.inputs['Detail'].default_value = 2.0
    wave.inputs['Detail Scale'].default_value = 0.8
    g.link(p, wave.inputs['Vector'])
    ring = g.math('POWER', wave.outputs['Fac'], 2.7)
    tone = g.smooth(g.noise(p, 0.6, detail=2.0), 0.35, 0.65, interp='LINEAR')
    light = g.vmath('SCALE', (0.234, 0.114, 0.049),
                    scale=g.math('ADD', 0.80, g.math('MULTIPLY', tone, 0.44)))
    base = g.mix(ring, light, (0.052, 0.021, 0.009))
    pore = g.math('POWER', g.noise(p, 60.0, detail=1.0), 4.0)
    base = g.vmath('SCALE', base, scale=g.math('SUBTRACT', 0.92, g.math('MULTIPLY', pore, 0.3)))
    rough = g.math('ADD', 0.26, g.math('MULTIPLY', ring, 0.13))
    n = g.bump(g.noise(p, 26.0, detail=2.0), 0.06, 0.003)
    g.link(n, b.inputs['Normal'])
    finish(g, b, base, rough, geo, 1.0, 1.5)
    return m


def lens(name, tint):
    """The cast glass of a lens or a cap: lit by the compositor over the
    top, so here it has only to read as glass with a cold filament behind
    it."""
    m = case.principled(name, tuple(c * 0.34 for c in tint), rough=0.075, coat=1.0,
                        coat_rough=0.035)
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Emission Color'].default_value = (*tint, 1.0)
    b.inputs['Emission Strength'].default_value = 0.10
    return m


def urushi(name, coat_rough):
    """rr/console, MID_CC_STEEL and MID_CC_PANEL: roiro, black urushi rubbed
    down and polished between coats -- a warm black with brown in it, the
    long slow waves of a levelled brush, a polish not a mirror."""
    m = case.principled(name, (0.017, 0.011, 0.009), rough=0.36, coat=0.58,
                        coat_rough=coat_rough)
    g = case.Graph(m.node_tree)
    b = m.node_tree.nodes['Principled BSDF']
    geo = g.geometry()
    p = coords(g)
    t = g.smooth(g.noise(p, 6.0, detail=2.0), 0.30, 0.70, interp='LINEAR')
    base = g.mix(t, (0.062, 0.044, 0.034), (0.100, 0.070, 0.053))   # (rr/console2: twice as light, to read)
    n = g.bump(g.noise(p, 22.0, detail=1.0), 0.04, 0.002)
    g.link(n, b.inputs['Normal'])
    finish(g, b, base, 0.36, geo, 0.55, 0.6)
    return m


def negoro(name):
    """rr/console, MID_CC_CHEEK: negoro -- vermilion urushi over a black
    ground, the black coming up in soft islands where it has been rubbed
    through, and along every arris where hands take hold of a cabinet."""
    m = case.principled(name, (0.27, 0.042, 0.022), rough=0.42, coat=0.46, coat_rough=0.17)
    g = case.Graph(m.node_tree)
    b = m.node_tree.nodes['Principled BSDF']
    geo = g.geometry()
    p = coords(g)
    t = g.smooth(g.noise(p, 5.0, detail=2.0), 0.30, 0.70, interp='LINEAR')
    rub = g.smooth(g.noise(p, 2.4, detail=4.0, rough=0.6), 0.66, 0.74)
    edge = g.math('MULTIPLY', g.arris(geo, 0.08), 0.9)
    thru = edge   # (red only at the arrises: islands on the posts read as stains)
    del rub
    shu = g.mix(t, (0.236, 0.034, 0.018), (0.318, 0.052, 0.027))
    # (2026-11-27, the redesign: roiro black over the vermilion, the red
    # coming through where it has worn -- draw.c MID_CC_CHEEK)
    roiro = g.mix(t, (0.054, 0.038, 0.030), (0.083, 0.058, 0.045))   # (rr/console2)
    base = g.mix(thru, roiro, shu)
    rough = g.math('ADD', 0.40, g.math('MULTIPLY', thru, 0.14))
    settle = g.settle(geo, 0.7)
    base = g.mix(g.math('MULTIPLY', settle, 0.14), base, case.DUST)
    g.link(base, b.inputs['Base Color'])
    g.link(rough, b.inputs['Roughness'])
    return m


def iron():
    """rr/console, MID_CC_IRON: kurogane, the kanagu forged and blackened
    over a fire, a bloom of rust where the blackening wore off."""
    m = case.principled('iron', (0.15, 0.14, 0.13), metal=0.85)
    g = case.Graph(m.node_tree)
    b = m.node_tree.nodes['Principled BSDF']
    geo = g.geometry()
    p = coords(g)
    t = g.smooth(g.noise(p, 18.0, detail=2.0), 0.30, 0.70, interp='LINEAR')
    rust = g.smooth(g.noise(p, 3.1, detail=3.0), 0.55, 0.75)
    base = g.mix(t, (0.120, 0.115, 0.108), (0.215, 0.205, 0.190))   # (rr/console2)
    base = g.mix(g.math('MULTIPLY', rust, 0.45), base, (0.160, 0.072, 0.034))
    rough = g.math('ADD', g.math('ADD', 0.30, g.math('MULTIPLY', t, 0.12)),
                   g.math('MULTIPLY', rust, 0.30))
    finish(g, b, base, rough, geo, 0.8, 1.0, metal=True)
    return m


MAT = {
    'steel': urushi('steel', 0.10),
    'panel': urushi('panel', 0.085),
    'brass': brass(),
    'walnut': negoro('negoro'),
    'iron': iron(),
    'shu': case.principled('shu', (0.50, 0.075, 0.045), rough=0.75),
}


def on_face(name, f, u, n, s, dz, half, r, mat, seg=6):
    """A box on a face, in its frame: half across, out and up it."""
    return case.rbox(name, f.at(u, n, s, dz), half, r, mat, seg=seg, rot_x=f.turn)


def cyl_on(name, f, u, n, s, dz, radius, half, mat, r=0.0):
    """sd_cyl_y in a face's frame: about the face's normal."""
    return case.cylinder(name, f.at(u, n, s, dz), f.n, radius, half, mat, r=r)


def build(room):
    x0, x1, dz = place(room)
    panel, tower, _ = faces(room)
    cx, chx = (x0 + x1) * 0.5, (x1 - x0) * 0.5
    inner = chx - CC_CHEEK
    ref = bpy.data.objects.new('set', None)
    case.COLL.objects.link(ref)
    ref.location = case.B(cx, 1.5, CC_PZ0 + dz)
    for tc in TEX:
        tc.object = ref
    parts = []

    # the plinth, set back at the sides and the front, and run out at the
    # front as the nameplate's ledge as far across as the plate goes
    plz0, plz1 = CC_PLINTH_Z0, CC_ZB + 0.30
    parts.append(case.rbox('plinth', (cx, CC_PLINTH * 0.5, (plz0 + plz1) * 0.5 + dz),
                           (chx - 0.10, CC_PLINTH * 0.5, (plz0 - plz1) * 0.5), 0.06,
                           MAT['steel'], seg=4))
    lx0, lx1 = CC_PLATE_X0 - room.grow + 0.10, CC_LEDGE_X1 - room.grow
    lz0, lz1 = CC_PZ0 + CC_LEDGE, CC_PLINTH_Z0 - 0.20
    parts.append(case.rbox('ledge', ((lx0 + lx1) * 0.5, CC_PLINTH * 0.5, (lz0 + lz1) * 0.5 + dz),
                           ((lx1 - lx0) * 0.5, CC_PLINTH * 0.5, (lz0 - lz1) * 0.5), 0.06,
                           MAT['steel'], seg=4))
    # the carcass under both faces, and the faces
    parts.append(case.rbox('carcass', (cx, (CC_PLINTH + CC_TY1 * 0.72) * 0.5,
                                       (CC_BODY_Z0 + CC_ZB) * 0.5 + dz),
                           (inner, (CC_TY1 * 0.72 - CC_PLINTH) * 0.5,
                            (CC_BODY_Z0 - CC_ZB) * 0.5),
                           0.10, MAT['steel'], seg=4))
    parts.append(on_face('panel', panel, 0.0, 0.0, 0.0, dz, (inner, 0.17, panel.half), 0.06,
                         MAT['panel']))
    parts.append(on_face('tower', tower, 0.0, 0.0, 0.0, dz, (inner, 0.17, tower.half), 0.06,
                         MAT['panel']))
    # walnut cheeks either end, tall at the back, low at the front
    for sx in (x0 + CC_CHEEK * 0.5, x1 - CC_CHEEK * 0.5):
        prof = case.rbox('cheek', (sx, (CC_PLINTH + CC_TY1) * 0.5, (CC_PZ1 + CC_ZB) * 0.5 + dz),
                         (CC_CHEEK * 0.5, (CC_TY1 - CC_PLINTH) * 0.5, (CC_PZ1 - CC_ZB) * 0.5),
                         0.10, MAT['walnut'], seg=6)
        front = case.rbox('cheek', (sx, (CC_PLINTH + CC_PY1) * 0.5, (CC_PZ0 + CC_PZ1) * 0.5 + dz),
                          (CC_CHEEK * 0.5, (CC_PY1 - CC_PLINTH) * 0.5, (CC_PZ0 - CC_PZ1) * 0.5),
                          0.10, MAT['walnut'], seg=6)
        parts += [prof, front]
        # rr/console: the iron corner wraps (draw.c cc_kanagu)
        hw, leg, t, r = CC_CHEEK * 0.5 + 0.015, 0.30, 0.022, 0.012
        for (y, z, hy, hz) in ((CC_PY1 - leg, CC_PZ0 + 0.012, leg, t),
                               (CC_PY1 + 0.012, CC_PZ0 - leg, t, leg),
                               (CC_PLINTH + leg, CC_PZ0 + 0.012, leg, t),
                               (CC_TY1 - leg, CC_PZ1 + 0.012, leg, t),
                               (CC_TY1 + 0.012, CC_PZ1 - leg, t, leg)):
            parts.append(case.rbox('kanagu', (sx, y, z + dz), (hw, hy, hz), r, MAT['iron'],
                                   seg=2))

    # rr/console: the two drawers in the plinth (draw.c cab_front_pts), each
    # front in roiro with the vermilion worn through at its arrises, and an
    # iron kan -- a ring hanging from a round plate
    fx0, fx1 = CC_LEDGE_X1 - room.grow + 0.30, x1 - 0.34
    fmid, gap = (fx0 + fx1) * 0.5, 0.14
    fy0, fy1 = 0.05, 0.72
    fz = CC_PLINTH_Z0 + 0.012 + dz
    for (a, b) in ((fx0, fmid - gap * 0.5), (fmid + gap * 0.5, fx1)):
        parts.append(case.rbox('drawer', ((a + b) * 0.5, (fy0 + fy1) * 0.5, fz),
                               ((b - a) * 0.5, (fy1 - fy0) * 0.5, 0.012), 0.008,
                               MAT['walnut'], seg=2))
        py = fy0 + (fy1 - fy0) * 0.70
        parts.append(case.cylinder('kan-plate', ((a + b) * 0.5, py, fz + 0.02), (0, 0, 1),
                                   0.075, 0.010, MAT['iron'], r=0.004))
        parts.append(case.rbox('kan-ring', ((a + b) * 0.5, py - 0.11, fz + 0.035),
                               (0.07, 0.012, 0.012), 0.010, MAT['iron'], seg=3))

    # the open tray along the lip, and its five brass seals standing up in it,
    # each over its pad of vermilion (draw.c cc_seal, lift 1)
    tu, thu = (CC_TRAY_U0 + CC_TRAY_U1) * 0.5, (CC_TRAY_U1 - CC_TRAY_U0) * 0.5
    rim = on_face('tray', panel, tu, CC_SKIN + 0.05, CC_SEAL_S, dz, (thu, 0.05, CC_TRAY_HS),
                  0.03, MAT['walnut'])
    well = on_face('tray-well', panel, tu, CC_SKIN + 0.10, CC_SEAL_S, dz,
                   (thu - 0.06, 0.06, CC_TRAY_HS - 0.06), 0.0, MAT['walnut'])
    case.cut(rim, well, 'DIFFERENCE')
    parts.append(rim)
    for u in CC_SEALS:
        parts.append(cyl_on('pad', panel, u, CC_SKIN + 0.006, CC_SEAL_S, dz, CC_SEAL_R + 0.05,
                            0.006, MAT['panel'], r=0.003))
        parts.append(cyl_on('ink', panel, u, CC_SKIN + 0.013, CC_SEAL_S, dz, CC_SEAL_R + 0.025,
                            0.002, MAT['shu']))
        n0 = CC_SKIN + 0.012 + 0.15
        parts.append(cyl_on('seal', panel, u, n0 + 0.15, CC_SEAL_S, dz, CC_SEAL_R, 0.15,
                            MAT['brass'], r=0.012))

    # and behind them the seal box's lid, shut, on its floor: from the desk,
    # at most its front edge shows
    lu, ls = (CC_LID_U0 + CC_LID_U1) * 0.5, (CC_LID_S0 + CC_LID_S1) * 0.5
    hn = (CC_LID_N0 + CC_LID_N1) * 0.5
    parts.append(on_face('subplate', panel, lu, CC_SKIN + 0.035,
                         (CC_LID_S0 + CC_LID_HINGE_S + 0.04) * 0.5, dz,
                         ((CC_LID_U1 - CC_LID_U0) * 0.5 + 0.04, 0.035,
                          (CC_LID_HINGE_S - CC_LID_S0 + 0.08) * 0.5), 0.05, MAT['panel']))
    parts.append(on_face('lid', panel, lu, hn, ls, dz,
                         ((CC_LID_U1 - CC_LID_U0) * 0.5, (CC_LID_N1 - CC_LID_N0) * 0.5,
                          (CC_LID_S1 - CC_LID_S0) * 0.5), 0.035, MAT['walnut']))

    # and nothing of it past the desk's far edge
    case.behind_desk(room, parts)
    return parts


def reach(room):
    """The front of the set that shows, and the desk round it as far as its
    shadow could reach."""
    x0, x1, dz = place(room)
    z0 = CC_PZ0 + CC_LEDGE + dz
    pts = [(x, y, z) for x in (x0, x1) for y in (0.0, CC_PY1)
           for z in (room.zf, z0)]
    pts += [(x, 0.0, z) for x in (x0 - SPILL[0], x1 + SPILL[1])
            for z in (room.zf, z0 + SPILL[2])]
    return pts


def centre(room):
    x0, x1, dz = place(room)
    return ((x0 + x1) * 0.5, 1.2, CC_PZ0 + dz)


case.run('console', 'The Control Panel, stowed,', [16.0, 24.0, 36.0], build, reach,
         centre)
