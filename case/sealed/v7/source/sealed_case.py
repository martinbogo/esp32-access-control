#!/usr/bin/env python3
"""Sealed FDM case for the reader board: base, lid, TPU gasket, plug and grommets, PETG light pipes.

Frame (same as board-reference / board-kicad): X along the 95 mm edge, Y = 0 at the WAGO edge,
Z = 0 at the board underside.
"""

import json
import sys
from pathlib import Path

READER = "--reader" in sys.argv  # case 2: HID ProxPoint Plus 6005 on the lid
MOCK = "--mock" in sys.argv  # add a reader mock-up for fit checks
OUT = next(a for a in sys.argv[1:] if not a.startswith("--"))

S = []


def cmd(command, **p):
    S.append({"command": command, "params": p})


# Cavity and walls. Thin walls; the bolts sit in corner bosses inside the box, and the gasket
# runs on a ledge round the rim, inboard of them (dry bolt pockets, flush outside).
CX0, CX1, CY0, CY1 = (
    -8.0,
    96.0,
    -14.0,
    67.0,
)  # compact: 15 mm wire fan-out to the WAGOs, jumper bends at the back
FLOOR, RIM, WALL, FLOOR_T, LID_T = -6.0, 30.0, 3.5, 3.0, 5.0
R_CAV = 3.0  # cavity corner radius; outer is R_CAV + WALL
G_C = 23.0  # gasket corner arcs are centred this far in from both cavity walls
BOT = FLOOR - FLOOR_T


def rr(inset, z, name, radius=None):
    """Sketch a rounded rectangle inset from the cavity (negative = outward) on XY at height z."""
    cmd("sketch.create", plane="XY", offset=z, name=name)
    rr_curve(inset, radius)


def rr_curve(inset, radius=None):
    cmd(
        "sketch.rectangle.rounded",
        p0=[CX0 + inset, CY0 + inset],
        p1=[CX1 - inset, CY1 - inset],
        radius=(R_CAV - inset) if radius is None else radius,
    )


def gr(inset):  # radius of a loop concentric with the gasket
    return G_C - inset


B_IN = 5.5  # bolt centres, in from both cavity walls
LUGS = [
    (CX0 + B_IN, CY0 + B_IN),
    (CX1 - B_IN, CY0 + B_IN),
    (CX0 + B_IN, CY1 - B_IN),
    (CX1 - B_IN, CY1 - B_IN),
]
BOSS_D = 9.0
# Optional mid-side bolts on 45 deg corbels. Not needed with the RTV seal (low force), so off.
MID_IN = 7.5
MIDS_ALL = [
    (17.5, CY0 + MID_IN, "-Y"),
    (70.5, CY0 + MID_IN, "-Y"),
    (17.5, CY1 - MID_IN, "+Y"),
    (70.5, CY1 - MID_IN, "+Y"),
    (CX0 + MID_IN, 23.0, "-X"),
    (CX1 - MID_IN, 23.0, "+X"),
]
MIDS = []
BOLTS = LUGS + [(x, y) for x, y, _ in MIDS]
CORB_D, CORB_W, CORB_V = (
    11.5,
    10.0,
    10.0,
)  # corbel depth from wall, width, straight drop at the tip
LEDGE_W, LEDGE_H = 5.5, 8.0  # seal ledge round the rim, 45 deg underneath
CH_BOT, CH_TOP, FIL_IN = 1.0, 0.8, 1.5  # 45 deg chamfers, inside fillet
G_IN, G_OUT, G_D = 4.3, 1.7, 2.0  # groove insets (inner, outer edge), depth
# Seal: neutral-cure RTV silicone filled flush into the groove and cured open overnight, then the
# lid closes on it. The lower half of the groove is 0.4 wider each side to key the silicone in.
G_KEY = 0.4
TG_IN, TG_OUT, TG_H = (
    3.4,
    2.6,
    0.6,
)  # 0.8 mm narrow tongue, 0.6 into a 2.0 gasket = 30 %
LIP_OUT, LIP_IN, LIP_H = (
    5.8,
    8.2,
    8.0,
)  # lid perimeter rib, also locates the lid inside the ledge
HOLES = [(2.5, 2.5), (92.5, 2.75), (92.5, 52.25), (2.5, 52.5)]
USB_Y, USB_Z = 27.5, 3.23
PORT = 6.0  # entry ports stand this far out of the wall
# Entry ports: (hole d, bore, z, port OD). TPU grommet: flange inside, lip on the port face.
RG = (12.0, 5.2, 8.0, 18.0)  # reader / power cable, about 5.5 mm OD, bottom wall
HG = (14.0, 8.0, 12.5, 20.0)  # jumper bundle, about 8.4 mm across, left wall
WAGO_X = [44.75, 69.74]  # reader ports in line with the WAGO blocks
HDR_Y = [6.0, 47.0]  # jumper ports, clear of the mount tab screw and the corner bosses
TAB_Y = (8.0, 38.0)
LEDS = [("PWR", 87.19, 14.5), ("IO8", 87.19, 7.75)]
LED_TOP = 2.4
R2 = 2**0.5

# ---- Base ----
rr(-WALL, BOT, "Base outline")
cmd("sketch.finish")
cmd(
    "solid.extrude",
    distance=RIM - BOT,
    operation="new",
    name="Base block",
    body_name="Base",
)
cmd(
    "solid.chamfer",
    edges=[[44, CY0 - WALL, BOT]],
    distance=CH_BOT,
    body="Base",
    name="Base bottom chamfer",
)
rr(0, FLOOR, "Cavity")
cmd("sketch.finish")
cmd(
    "solid.extrude",
    distance=RIM - FLOOR + 1,
    operation="cut",
    targets=["Base"],
    name="Cavity cut",
)
cmd(
    "solid.fillet",
    edges=[[44, CY0, FLOOR]],
    radius=FIL_IN,
    body="Base",
    name="Cavity floor fillet",
)
# Seal ledge: carries the groove, sloped 45 deg underneath so it prints without support
rr(-0.5, RIM - LEDGE_H, "Seal ledge")
rr_curve(LEDGE_W, gr(LEDGE_W))
cmd("sketch.finish")
cmd(
    "solid.extrude",
    distance=LEDGE_H,
    operation="join",
    targets=["Base"],
    name="Seal ledge",
)
cmd(
    "solid.chamfer",
    edges=[[44, CY0 + LEDGE_W, RIM - LEDGE_H]],
    distance=LEDGE_W - 0.1,
    body="Base",
    name="Seal ledge slope",
)
for i, (x, y) in enumerate(LUGS, 1):
    cmd(
        "solid.cylinder",
        diameter=BOSS_D,
        height=RIM - FLOOR,
        base=[x, y, FLOOR],
        operation="join",
        targets=["Base"],
        name=f"Corner boss {i}",
    )


def corbel(i, x, y, wall):
    """Mid bolt boss: a block off the wall, straight under the tip, then 45 deg back to the wall."""
    D, W, V = CORB_D, CORB_W, CORB_V
    if wall in ("-Y", "+Y"):
        w0, s_ = (CY0, 1) if wall == "-Y" else (CY1, -1)
        cmd(
            "sketch.create", plane="YZ", offset=x - W / 2, name=f"Mid boss {i}"
        )  # YZ: x = Y, y = Z
        pts = [
            [w0 - 0.5 * s_, RIM],
            [w0 + D * s_, RIM],
            [w0 + D * s_, RIM - V],
            [w0 - 0.5 * s_, RIM - V - D - 0.5],
        ]
    else:
        w0, s_ = (CX0, 1) if wall == "-X" else (CX1, -1)
        cmd(
            "sketch.create", plane="XZ", offset=y - W / 2, name=f"Mid boss {i}"
        )  # XZ: x = X, y = -Z
        pts = [
            [w0 - 0.5 * s_, -RIM],
            [w0 + D * s_, -RIM],
            [w0 + D * s_, -(RIM - V)],
            [w0 - 0.5 * s_, -(RIM - V - D - 0.5)],
        ]
    cmd("sketch.line", points=pts, closed=True)
    cmd("sketch.finish")
    cmd(
        "solid.extrude",
        distance=W,
        operation="join",
        targets=["Base"],
        name=f"Mid boss {i}",
    )


for i, (x, y, wall) in enumerate(MIDS, 1):
    corbel(i, x, y, wall)
rr(G_OUT, RIM, "Gasket groove", gr(G_OUT))
rr_curve(G_IN, gr(G_IN))
cmd("sketch.finish")
cmd(
    "solid.extrude",
    distance=G_D,
    direction="negative",
    operation="cut",
    targets=["Base"],
    name="Gasket groove cut",
)
rr(G_OUT - G_KEY, RIM - G_D / 2, "Groove key", gr(G_OUT - G_KEY))
rr_curve(G_IN + G_KEY, gr(G_IN + G_KEY))
cmd("sketch.finish")
cmd(
    "solid.extrude",
    distance=G_D / 2,
    direction="negative",
    operation="cut",
    targets=["Base"],
    name="Groove key cut",
)
for i, (x, y) in enumerate(BOLTS, 1):
    cmd(
        "solid.cylinder",
        diameter=4.0,
        height=6.1,
        base=[x, y, RIM - 6],
        operation="cut",
        targets=["Base"],
        name=f"M3 insert hole {i}",
    )
for i, (x, y) in enumerate(HOLES, 1):
    cmd(
        "solid.cylinder",
        diameter=8,
        height=-FLOOR,
        base=[x, y, FLOOR],
        operation="join",
        targets=["Base"],
        name=f"Standoff {i}",
    )
    cmd(
        "solid.cylinder",
        diameter=3.2,
        height=4.6,
        base=[x, y, -4.5],
        operation="cut",
        targets=["Base"],
        name=f"M2 insert hole {i}",
    )
cmd(
    "solid.fillet",
    edges=[
        [x + 4, y, FLOOR] for x, y in HOLES if x < 50
    ],  # the other two merge into the wall
    radius=1.0,
    fit="reduce",
    body="Base",
    name="Standoff fillets",
)


def port(name, wall, pos, g):
    """Entry port: a teardrop boss (45 deg underneath, prints without support) standing PORT out
    of the -Y wall (pos = X) or the -X wall (pos = Y), with the grommet hole through it."""
    d, _, z, od = g
    r = od / 2
    if wall == "Y":
        face = CY0 - WALL
        cmd(
            "solid.cylinder",
            diameter=od,
            height=PORT + 1,
            axis="Y",
            base=[pos, face - PORT, z],
            operation="join",
            targets=["Base"],
            name=f"{name} boss",
        )
        cmd(
            "sketch.create", plane="XZ", offset=face + 1, name=f"{name} drip"
        )  # XZ: x = X, y = -Z
        cmd(
            "sketch.line",
            points=[
                [pos - r / R2, -(z - r / R2)],
                [pos + r / R2, -(z - r / R2)],
                [pos, -(z - r * R2)],
            ],
            closed=True,
        )
        cmd("sketch.finish")
        cmd(
            "solid.extrude",
            distance=PORT + 1,
            direction="negative",
            operation="join",
            targets=["Base"],
            name=f"{name} drip",
        )
        cmd(
            "solid.cylinder",
            diameter=d,
            height=WALL + PORT + 1,
            axis="Y",
            base=[pos, face - PORT - 0.5, z],
            operation="cut",
            targets=["Base"],
            name=f"{name} hole",
        )
    else:
        face = CX0 - WALL
        cmd(
            "solid.cylinder",
            diameter=od,
            height=PORT + 1,
            axis="X",
            base=[face - PORT, pos, z],
            operation="join",
            targets=["Base"],
            name=f"{name} boss",
        )
        cmd(
            "sketch.create", plane="YZ", offset=face + 1, name=f"{name} drip"
        )  # YZ: x = Y, y = Z
        cmd(
            "sketch.line",
            points=[
                [pos - r / R2, z - r / R2],
                [pos + r / R2, z - r / R2],
                [pos, z - r * R2],
            ],
            closed=True,
        )
        cmd("sketch.finish")
        cmd(
            "solid.extrude",
            distance=PORT + 1,
            direction="negative",
            operation="join",
            targets=["Base"],
            name=f"{name} drip",
        )
        cmd(
            "solid.cylinder",
            diameter=d,
            height=WALL + PORT + 1,
            axis="X",
            base=[face - PORT - 0.5, pos, z],
            operation="cut",
            targets=["Base"],
            name=f"{name} hole",
        )


for i, x in enumerate(WAGO_X, 1):
    port(f"Reader port {i}", "Y", x, RG)
for i, y in enumerate(HDR_Y, 1):
    port(f"Jumper port {i}", "X", y, HG)
# USB-C opening in the +X wall (YZ sketch: x = Y, y = Z)
cmd("sketch.create", plane="YZ", offset=CX1 + WALL, name="USB-C opening")
cmd(
    "sketch.rectangle.rounded",
    p0=[USB_Y - 6.25, USB_Z - 3.5],
    p1=[USB_Y + 6.25, USB_Z + 3.5],
    radius=2,
)
cmd("sketch.finish")
cmd(
    "solid.extrude",
    distance=WALL + 1,
    direction="negative",
    operation="cut",
    targets=["Base"],
    name="USB-C cut",
)
# Wall-mount tabs
TETHER = (12.0, 1.0)  # USB plug tether pin (Y, Z), in a blind hole in the +X wall face
for i, x0 in enumerate([CX0 - WALL - 14, CX1 + WALL], 1):
    cmd(
        "solid.box",
        length=15.5,
        width=TAB_Y[1] - TAB_Y[0],
        height=5,
        corner=[x0 if i == 1 else x0 - 1.5, TAB_Y[0], BOT],
        operation="join",
        targets=["Base"],
        name=f"Mount tab {i}",
    )
    cmd(
        "solid.cylinder",
        diameter=4.5,
        height=5.2,
        base=[x0 + 7, sum(TAB_Y) / 2, BOT - 0.1],
        operation="cut",
        targets=["Base"],
        name=f"Mount hole {i}",
    )
cmd(
    "solid.cylinder",
    diameter=3.0,
    height=2.5,
    axis="X",
    base=[CX1 + WALL - 2.4, TETHER[0], TETHER[1]],
    operation="cut",
    targets=["Base"],
    name="USB tether hole",
)

# ---- Lid ----
rr(-WALL, RIM, "Lid outline")
cmd("sketch.finish")
cmd("solid.extrude", distance=LID_T, operation="new", name="Lid plate", body_name="Lid")
cmd(
    "solid.chamfer",
    edges=[[44, CY0 - WALL, RIM + LID_T]],
    distance=CH_TOP,
    body="Lid",
    name="Lid top chamfer",
)
rr(TG_OUT, RIM, "Lid tongue", gr(TG_OUT))
rr_curve(TG_IN, gr(TG_IN))
cmd("sketch.finish")
cmd(
    "solid.extrude",
    distance=TG_H,
    direction="negative",
    operation="join",
    targets=["Lid"],
    name="Lid tongue",
)
rr(LIP_OUT, RIM, "Lid lip", gr(LIP_OUT))
rr_curve(LIP_IN, gr(LIP_IN))
cmd("sketch.finish")
cmd(
    "solid.extrude",
    distance=LIP_H,
    direction="negative",
    operation="join",
    targets=["Lid"],
    name="Lid lip",
)
for i, (x, y, wall) in enumerate(MIDS, 1):  # notch the rib round each mid boss
    a, b = CORB_W / 2 + 0.5, CORB_D + 0.5
    if wall in ("-Y", "+Y"):
        y0 = CY0 + 5.0 if wall == "-Y" else CY1 - b
        c, L_, Wd = [x - a, y0, RIM - LIP_H - 0.2], 2 * a, b - 5.0
    else:
        x0 = CX0 + 5.0 if wall == "-X" else CX1 - b
        c, L_, Wd = [x0, y - a, RIM - LIP_H - 0.2], b - 5.0, 2 * a
    cmd(
        "solid.box",
        length=L_,
        width=Wd,
        height=LIP_H + 0.2,
        corner=c,
        operation="cut",
        targets=["Lid"],
        name=f"Lid rib notch {i}",
    )
for i, (x, y) in enumerate(BOLTS, 1):
    cmd(
        "solid.cylinder",
        diameter=3.4,
        height=LID_T + 0.2,
        base=[x, y, RIM - 0.1],
        operation="cut",
        targets=["Lid"],
        name=f"M3 clearance {i}",
    )
    # DIN 7984 low-head M3 (head 5.5 x 2.0) sits flush
    cmd(
        "solid.cylinder",
        diameter=6.2,
        height=2.4,
        base=[x, y, RIM + LID_T - 2.3],
        operation="cut",
        targets=["Lid"],
        name=f"M3 counterbore {i}",
    )
# Stiffening ribs under the lid, clear of the jumpers and the reader cable
cmd(
    "solid.box",
    length=CX1 - CX0 - 2 * LIP_IN,
    width=1.6,
    height=6,
    corner=[CX0 + LIP_IN, 37.2, RIM - 6],
    operation="join",
    targets=["Lid"],
    name="Lid rib X",
)
cmd(
    "solid.box",
    length=1.6,
    width=45 - CY0 - LIP_IN,
    height=6,
    corner=[29.2, CY0 + LIP_IN, RIM - 6],
    operation="join",
    targets=["Lid"],
    name="Lid rib Y",
)
# Light pipe guides hanging from the lid, 1 mm above the LEDs
g0 = LED_TOP + 1.0
cmd(
    "solid.box",
    length=1.5,
    width=LEDS[0][2] - LEDS[1][2],
    height=RIM - g0,
    corner=[LEDS[0][1] - 0.75, LEDS[1][2], g0],
    operation="join",
    targets=["Lid"],
    name="Light pipe web",
)
for tag, x, y in LEDS:
    cmd(
        "solid.cylinder",
        diameter=4.5,
        height=RIM - g0,
        base=[x, y, g0],
        operation="join",
        targets=["Lid"],
        name=f"Light pipe guide {tag}",
    )
    cmd(
        "solid.cylinder",
        diameter=1.85,
        height=RIM + LID_T + 1 - (g0 - 0.1),
        base=[x, y, g0 - 0.1],
        operation="cut",
        targets=["Lid"],
        name=f"Light pipe bore {tag}",
    )
    # Epoxy countersink; the lid top stays flat so it prints face down
    cmd(
        "solid.cylinder",
        diameter=3.2,
        height=0.8,
        base=[x, y, RIM + LID_T - 0.7],
        operation="cut",
        targets=["Lid"],
        name=f"Epoxy countersink {tag}",
    )

# ---- Reader plate (case 2) ----
# HID ProxPoint Plus 6005, long side along Y, same numbers as case/config.scad.
RDR_W, RDR_H, RDR_T, RDR_R = 43.7, 79.6, 16.8, 4.0
RDR_DY = 68.3  # between the two screws
RDR_CX, RDR_CY = (
    44.0,
    (CY0 + CY1) / 2,
)  # centred; clear of the corner bolts, jumpers and light pipes
RDR_SCREWS = [(RDR_CX, RDR_CY - RDR_DY / 2), (RDR_CX, RDR_CY + RDR_DY / 2)]
TOP = RIM + LID_T
GSK_T = 1.0
if READER:
    for i, (x, y) in enumerate(RDR_SCREWS, 1):
        # Short M3 x 3 insert, blind from the outside, 1.5 mm floor left so the lid stays sealed.
        # No boss: the screws sit over the seal ledge in the compact case.
        cmd(
            "solid.cylinder",
            diameter=4.0,
            height=3.6,
            base=[x, y, TOP - 3.5],
            operation="cut",
            targets=["Lid"],
            name=f"Reader M3 insert hole {i}",
        )
    cmd(
        "solid.cylinder",
        diameter=10,
        height=LID_T + 0.2,
        base=[RDR_CX, RDR_CY, RIM - 0.1],
        operation="cut",
        targets=["Lid"],
        name="Reader cable hole",
    )

# ---- TPU and PETG parts, in place ----
rr(G_OUT, RIM - G_D / 2, "RTV seal", gr(G_OUT))
rr_curve(G_IN, gr(G_IN))
cmd("sketch.finish")
cmd(
    "solid.extrude",
    distance=G_D / 2,
    operation="new",
    name="RTV seal top",
    body_name="Seal (RTV)",
)
rr(G_OUT - G_KEY, RIM - G_D, "RTV seal key", gr(G_OUT - G_KEY))
rr_curve(G_IN + G_KEY, gr(G_IN + G_KEY))
cmd("sketch.finish")
cmd(
    "solid.extrude",
    distance=G_D / 2,
    operation="join",
    targets=["Seal (RTV)"],
    name="RTV seal key",
)

P = "USB plug (TPU)"
cmd("sketch.create", plane="YZ", offset=CX1, name="USB plug stem")
cmd(
    "sketch.rectangle.rounded",
    p0=[USB_Y - 6.2, USB_Z - 3.45],
    p1=[USB_Y + 6.2, USB_Z + 3.45],
    radius=1.9,
)
cmd("sketch.finish")
cmd("solid.extrude", distance=WALL, operation="new", name="USB plug stem", body_name=P)
cmd("sketch.create", plane="YZ", offset=CX1 - 0.7, name="USB plug barb")
cmd(
    "sketch.rectangle.rounded",
    p0=[USB_Y - 6.5, USB_Z - 3.75],
    p1=[USB_Y + 6.5, USB_Z + 3.75],
    radius=2.1,
)
cmd("sketch.finish")
cmd("solid.extrude", distance=0.7, operation="join", targets=[P], name="USB plug barb")
cmd("sketch.create", plane="YZ", offset=CX1 + WALL, name="USB plug cap")
cmd(
    "sketch.rectangle.rounded",
    p0=[USB_Y - 8, USB_Z - 5.5],
    p1=[USB_Y + 8, USB_Z + 5.5],
    radius=3,
)
cmd("sketch.finish")
cmd("solid.extrude", distance=1.5, operation="join", targets=[P], name="USB plug cap")
cmd(
    "solid.box",
    length=1.2,
    width=7,
    height=4,
    corner=[CX1 + WALL + 0.3, USB_Y + 6, USB_Z - 2],
    operation="join",
    targets=[P],
    name="USB plug pull tab",
)
# Tether: a flat strip in the cap's outer plane to a barbed pin in the wall face, so the whole plug
# prints cap face down with no support. The strip flexes when the plug is pulled out.
TX = CX1 + WALL + 1.5  # cap outer face
cmd(
    "solid.box",
    length=0.8,
    width=USB_Y - 8 + 1 - TETHER[0],
    height=2.5,
    corner=[TX - 0.8, TETHER[0], TETHER[1] - 1.25],
    operation="join",
    targets=[P],
    name="USB plug tether",
)
cmd(
    "solid.cylinder",
    diameter=5,
    height=0.8,
    axis="X",
    base=[TX - 0.8, TETHER[0], TETHER[1]],
    operation="join",
    targets=[P],
    name="USB tether pad",
)
cmd(
    "solid.cylinder",
    diameter=2.8,
    height=TX - 0.8 - (CX1 + WALL - 2.3),
    axis="X",
    base=[CX1 + WALL - 2.3, TETHER[0], TETHER[1]],
    operation="join",
    targets=[P],
    name="USB tether pin",
)
cmd(
    "solid.cylinder",
    diameter=3.4,
    height=0.6,
    axis="X",
    base=[CX1 + WALL - 2.3, TETHER[0], TETHER[1]],
    operation="join",
    targets=[P],
    name="USB tether barb",
)


def grommet(name, wall, pos, g):
    """TPU grommet through the wall and its port: flange inside (pull-out), lip on the port face."""
    d, bore, z, _ = g
    L = WALL + PORT
    ax = "Y" if wall == "Y" else "X"
    c_in = CY0 if wall == "Y" else CX0

    def at(c):
        return [pos, c, z] if wall == "Y" else [c, pos, z]

    cmd(
        "solid.cylinder",
        diameter=d,
        height=L,
        axis=ax,
        base=at(c_in - L),
        operation="new",
        name=f"{name} body",
        body_name=name,
    )
    cmd(
        "solid.cylinder",
        diameter=d + 4,
        height=2.0,
        axis=ax,
        base=at(c_in),
        operation="join",
        targets=[name],
        name=f"{name} flange",
    )
    cmd(
        "solid.cylinder",
        diameter=d + 1.4,
        height=1.2,
        axis=ax,
        base=at(c_in - L - 1.2),
        operation="join",
        targets=[name],
        name=f"{name} lip",
    )
    cmd(
        "solid.cylinder",
        diameter=bore,
        height=L + 6,
        axis=ax,
        base=at(c_in - L - 3),
        operation="cut",
        targets=[name],
        name=f"{name} bore",
    )


grommet("Reader 1 grommet (TPU)", "Y", WAGO_X[0], RG)
grommet("Reader 2 grommet (TPU)", "Y", WAGO_X[1], RG)
grommet("J1 grommet (TPU)", "X", HDR_Y[0], HG)
grommet("J2 grommet (TPU)", "X", HDR_Y[1], HG)

for tag, x, y in LEDS:
    cmd(
        "solid.cylinder",
        diameter=1.75,
        height=RIM + LID_T + 0.3 - (LED_TOP + 0.3),
        base=[x, y, LED_TOP + 0.3],
        operation="new",
        name=f"Light pipe {tag}",
        body_name=f"Light pipe {tag} (PETG)",
    )

if READER:
    G = "Reader gasket (TPU)"
    cmd("sketch.create", plane="XY", offset=TOP, name="Reader gasket")
    cmd(
        "sketch.rectangle.rounded",
        p0=[RDR_CX - RDR_W / 2 + 1, RDR_CY - RDR_H / 2 + 1],
        p1=[RDR_CX + RDR_W / 2 - 1, RDR_CY + RDR_H / 2 - 1],
        radius=RDR_R - 1,
    )
    cmd("sketch.finish")
    cmd(
        "solid.extrude",
        distance=GSK_T,
        operation="new",
        name="Reader gasket",
        body_name=G,
    )
    for i, (x, y) in enumerate(RDR_SCREWS, 1):
        cmd(
            "solid.cylinder",
            diameter=3.4,
            height=GSK_T + 0.2,
            base=[x, y, TOP - 0.1],
            operation="cut",
            targets=[G],
            name=f"Reader gasket screw hole {i}",
        )
    cmd(
        "solid.cylinder",
        diameter=12,
        height=GSK_T + 0.2,
        base=[RDR_CX, RDR_CY, TOP - 0.1],
        operation="cut",
        targets=[G],
        name="Reader gasket cable hole",
    )
    # Grommet in the lid: flange inside, lip under the gasket
    R = "Reader pigtail grommet (TPU)"
    cmd(
        "solid.cylinder",
        diameter=10,
        height=LID_T,
        base=[RDR_CX, RDR_CY, RIM],
        operation="new",
        name="Pigtail grommet body",
        body_name=R,
    )
    cmd(
        "solid.cylinder",
        diameter=14,
        height=1.5,
        base=[RDR_CX, RDR_CY, RIM - 1.5],
        operation="join",
        targets=[R],
        name="Pigtail grommet flange",
    )
    cmd(
        "solid.cylinder",
        diameter=11.4,
        height=GSK_T,
        base=[RDR_CX, RDR_CY, TOP],
        operation="join",
        targets=[R],
        name="Pigtail grommet lip",
    )
    cmd(
        "solid.cylinder",
        diameter=5.2,
        height=LID_T + 4,
        base=[RDR_CX, RDR_CY, RIM - 2],
        operation="cut",
        targets=[R],
        name="Pigtail grommet bore",
    )

if READER and MOCK:
    M = "ProxPoint Plus mock"
    cmd("sketch.create", plane="XY", offset=TOP + GSK_T, name="Reader mock")
    cmd(
        "sketch.rectangle.rounded",
        p0=[RDR_CX - RDR_W / 2, RDR_CY - RDR_H / 2],
        p1=[RDR_CX + RDR_W / 2, RDR_CY + RDR_H / 2],
        radius=RDR_R,
    )
    cmd("sketch.finish")
    cmd(
        "solid.extrude",
        distance=RDR_T,
        operation="new",
        name="Reader mock",
        body_name=M,
    )
    cmd(
        "solid.cylinder",
        diameter=5,
        height=TOP + GSK_T - 20,
        base=[RDR_CX, RDR_CY, 20],
        operation="new",
        name="Reader pigtail mock",
        body_name="ProxPoint pigtail mock",
    )

# Print materials, so the model shows the filament colours and gives real masses
MATS = [
    (
        "PETG",
        1.27,
        "#2e3033",
        1.0,
        {"metallic": 0, "roughness": 0.75, "dielectric_ior": 1.57},
    ),
    (
        "TPU 90A",
        1.21,
        "#f26a1b",
        1.0,
        {"metallic": 0, "roughness": 0.6, "dielectric_ior": 1.5},
    ),
    ("RTV silicone", 1.05, "#e4e7ea", 0.7, None),  # clear neutral-cure, translucent
    ("PETG clear", 1.27, "#dcecff", 0.5, None),
]
for name, rho, col, op, pbr in MATS:
    p = {"name": name, "density_g_cm3": rho, "color": col}
    if op < 1:
        p["opacity"] = op
    if pbr:
        p["pbr"] = pbr
    cmd("material.create", **p)
bodies = [st["params"]["body_name"] for st in S if st["params"].get("body_name")]
cmd("material.assign", bodies=["Base", "Lid"], material="PETG")
cmd("material.assign", bodies=[b for b in bodies if "(TPU)" in b], material="TPU 90A")
cmd("material.assign", bodies=["Seal (RTV)"], material="RTV silicone")
cmd(
    "material.assign",
    bodies=[b for b in bodies if "(PETG)" in b],
    material="PETG clear",
)
if READER and MOCK:
    cmd("appearance.assign", bodies=[M, "ProxPoint pigtail mock"], color="#8a8d91")
Path(OUT).write_text(json.dumps(S, indent=1))
print(len(S), "steps")
