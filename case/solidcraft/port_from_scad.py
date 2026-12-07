#!/usr/bin/env python3
"""Write SolidCraft build scripts that rebuild the OpenSCAD case.

    python3 case/solidcraft/port_from_scad.py OUTDIR
    solidcraft-cli run OUTDIR/kiosk-portrait.json --save case/solidcraft/kiosk-portrait.sc
    solidcraft-cli run OUTDIR/kiosk-landscape.json --save case/solidcraft/kiosk-landscape.sc

The .sc files are the SolidCraft source; this script is only how they were
first made from case/*.scad. Edit the .sc files in SolidCraft from now on, or
change this script and rebuild them.

One design per layout. Each holds three bodies: Shell, Bezel and Stand.
Every dimension in config.scad is a parameter of the same name, and the
derived ones are expressions, so the design follows a change as the SCAD does.
`is4` picks the display: 0 for the 3.5" ILI9488, 1 for the 4.0" ST7796S.

The world frame is the SCAD case frame: X across the front, Y up the front,
Z from the back of the shell (0) out of the front. The shell and bezel sit
where they do when assembled. The stand is drawn beside the case, in its own
frame (X across, Y toward the back, Z up).
"""

import json
import pathlib
import sys

LAYOUTS = ("portrait", "landscape")

# Shell outline at is4 = 0, used only for the face pick that hollows the
# shell. A pick follows its face after that, so it holds for is4 = 1 too.
OUTER_H = {"portrait": 197.4, "landscape": 119.84}
SHELL_TOP = 34.4  # Zi + tongue_h

COLOURS = {"Shell": "#b0c4de", "Bezel": "#708090", "Stand": "#d2b48c"}


def cmd(command, **params):
    return {"command": command, "params": params}


def param(name, expression, unit=None, comment=None):
    p = {"name": name, "expression": expression}
    if unit is not None:
        p["unit"] = unit
    if comment:
        p["comment"] = comment
    return cmd("parameters.add", **p)


def parameters(land):
    """config.scad, in the same order and with the same names."""
    return [
        param(
            "is4",
            "0",
            "",
            "Display: 0 = 3.5in ILI9488 (MSP3520), 1 = 4.0in ST7796S (MSP4021)",
        ),
        # Printed part
        param("wall", "2.4 mm"),
        param(
            "floor_t",
            "2.4 mm",
            comment="Keep equal to wall: the shell feature uses one thickness",
        ),
        param("front_t", "3.6 mm"),
        param("tongue_h", "2.4 mm"),
        param("fit", "0.25 mm"),
        param("corner_r", "5 mm"),
        param("side_gap", "1.5 mm"),
        # Fasteners
        param("m2_pilot", "1.8 mm"),
        param("m3_pilot", "2.6 mm"),
        param("m3_clear", "3.4 mm"),
        param("reader_pilot", "2 mm"),
        # Board (hw/reader, BOFFF.md)
        param("board_w", "95 mm"),
        param("board_t", "1.6 mm"),
        param("standoff_h", "5 mm"),
        param("standoff_d", "6 mm"),
        param("wago_h", "12.75 mm"),
        param("top_clear", "1 mm"),
        param("usb_w", "14 mm"),
        param("usb_h", "7.5 mm"),
        param("usb_center_h", "1.63 mm"),
        param("wire_slot_w", "22 mm"),
        param("wire_slot_h", "9 mm"),
        param("wire_slot_z", "5 mm"),
        # Displays: 3.5in value + is4 * (4.0in - 3.5in), from the lcdwiki drawings
        param("disp_w", "56.34 mm + is4 * 5.4 mm"),
        param("disp_l", "98 mm + is4 * 10.04 mm"),
        param("disp_hole_dx", "49.5 mm + is4 * 5.4 mm"),
        param("disp_hole_dy", "92 mm + is4 * 10.04 mm"),
        param("disp_aa_w", "48.96 mm + is4 * 6.72 mm"),
        param("disp_aa_l", "73.44 mm + is4 * 10.08 mm"),
        param("disp_aa_off", "9.95 mm - is4 * 0.55 mm"),
        param("disp_stack", "4.2 mm - is4 * 0.15 mm"),
        param("disp_pcb_t", "1.6 mm"),
        param("disp_smd", "3 mm"),
        param("disp_gap", "0.3 mm"),
        param("win_margin", "0.5 mm"),
        param("disp_boss_d", "6 mm"),
        # HID ProxPoint Plus 6005
        param("reader_w", "43.7 mm"),
        param("reader_h", "79.6 mm"),
        param("reader_t", "16.8 mm"),
        param("reader_screw_dy", "68.3 mm"),
        param("reader_cable_d", "16 mm"),
        param("reader_boss_h", "14 mm"),
        param("reader_boss_d", "8 mm"),
        param("reader_margin", "4 mm"),
        param("reader_groove", "0.4 mm"),
        # Layout (derived)
        param("disp_reader_gap", "10 mm"),
        param("disp_top_gap", "1 mm"),
        param("dsp_x", "disp_l" if land else "disp_w"),
        param("dsp_y", "disp_w" if land else "disp_l"),
        param("rdr_x", "reader_h" if land else "reader_w"),
        param("rdr_y", "reader_w" if land else "reader_h"),
        param("inner_w", "dsp_x + 2 * side_gap"),
        param("outer_w", "inner_w + 2 * wall"),
        param("reader_cy", "wall + reader_margin + rdr_y / 2"),
        param("reader_top", "reader_cy + rdr_y / 2"),
        param("disp_bot", "reader_top + disp_reader_gap"),
        param("disp_cy", "disp_bot + dsp_y / 2"),
        param("disp_top", "disp_bot + dsp_y"),
        param("inner_top", "disp_top + disp_top_gap"),
        param("outer_h", "inner_top + wall"),
        param("board_bot_y", "disp_top - board_w"),
        param("zb1", "floor_t + standoff_h + board_t", comment="Top of the board"),
        param(
            "Zi",
            "ceil(zb1 + wago_h + top_clear + disp_gap + disp_stack + disp_pcb_t + disp_smd)",
            comment="Inside face of the bezel plate",
        ),
        param("case_d", "Zi + front_t"),
        param("disp_boss_h", "disp_gap + disp_stack"),
        param("pillar_d", "7 mm"),
        param("pillar_x", "inner_w / 2 - pillar_d / 2 - 0.3 mm"),
        param("pillar_gap_y", "reader_top + disp_reader_gap / 2"),
        param("pillar_gap", "0.2 mm"),
        param("kh_big", "9 mm"),
        param("kh_small", "4.6 mm"),
        param("kh_slot", "9 mm"),
        # Stand
        param("tilt", "10 deg"),
        param("stand_wall", "6 mm"),
        param("stand_front", "62 mm"),
        param("stand_rear", "50 mm"),
        param("stand_pocket", "28 mm"),
        param("stand_floor", "4 mm"),
        param("stand_w", "outer_w + 2 * stand_wall"),
        param("stand_len", "stand_front + stand_wall + stand_rear"),
        param("pocket_w", "outer_w + 2 * fit"),
        param("pocket_d", "case_d + 2 * fit"),
        param(
            "stand_x",
            "outer_w / 2 + stand_w / 2 + 25 mm",
            comment="Where the stand is drawn, beside the case",
        ),
    ]


def rounded_rect(p0, p1, radius):
    return cmd("sketch.rectangle.rounded", p0=p0, p1=p1, radius=radius)


def stadium(cx, cy, length, width):
    """A slot along sketch x, centred on (cx, cy): two circles and the rectangle between them."""
    half = f"(({length}) / 2 - ({width}) / 2)"
    return [
        cmd("sketch.circle.center", center=[f"{cx} - {half}", cy], diameter=width),
        cmd("sketch.circle.center", center=[f"{cx} + {half}", cy], diameter=width),
        cmd(
            "sketch.rectangle.two_point",
            p0=[f"{cx} - {half}", f"{cy} - ({width}) / 2"],
            p1=[f"{cx} + {half}", f"{cy} + ({width}) / 2"],
        ),
    ]


def board_holes(land):
    """config.scad board_holes, placed by common.scad board_frame().

    Portrait: the board is turned 90 degrees, x = hole_y - 27.5, y = board_bot_y + hole_x.
    Landscape: turned 180 degrees about the display centre, x = 47.5 - hole_x,
    y = disp_cy + hole_y - 27.5.
    """
    if land:
        return [
            ("45 mm", "disp_cy - 25 mm"),
            ("-45 mm", "disp_cy - 24.75 mm"),
            ("-45 mm", "disp_cy + 24.75 mm"),
            ("45 mm", "disp_cy + 25 mm"),
        ]
    return [
        ("-25 mm", "board_bot_y + 2.5 mm"),
        ("-24.75 mm", "board_bot_y + 92.5 mm"),
        ("24.75 mm", "board_bot_y + 92.5 mm"),
        ("25 mm", "board_bot_y + 2.5 mm"),
    ]


def pillars(land):
    """config.scad pillar_pos. The wide landscape plate has a fifth in the middle."""
    p = [
        ("-pillar_x", "wall + 5 mm"),
        ("pillar_x", "wall + 5 mm"),
        ("-pillar_x", "pillar_gap_y"),
        ("pillar_x", "pillar_gap_y"),
    ]
    if land:
        p.append(("0 mm", "pillar_gap_y"))
    return p


def shell(layout):
    """shell.scad"""
    land = layout == "landscape"
    out = [
        cmd("sketch.create", plane="XY", name="Shell outline"),
        rounded_rect(["-outer_w / 2", "0 mm"], ["outer_w / 2", "outer_h"], "corner_r"),
        cmd("sketch.finish"),
        cmd(
            "solid.extrude",
            distance="Zi + tongue_h",
            operation="new",
            name="Shell block",
            body_name="Shell",
        ),
        cmd(
            "solid.shell",
            faces=[[0, OUTER_H[layout] / 2, SHELL_TOP]],
            thickness="wall",
            name="Shell hollow",
        ),
        # Only the outer half of the wall rises into the bezel's rebate.
        cmd("sketch.create", plane="XY", offset="Zi", name="Tongue"),
        rounded_rect(
            ["-(outer_w / 2 - wall / 2)", "wall / 2"],
            ["outer_w / 2 - wall / 2", "outer_h - wall / 2"],
            "corner_r - wall / 2",
        ),
        cmd("sketch.finish"),
        cmd(
            "solid.extrude",
            distance="tongue_h + 1 mm",
            operation="cut",
            targets=["Shell"],
            name="Tongue cut",
        ),
    ]

    holes = board_holes(land)
    for i, (x, y) in enumerate(holes, 1):
        out.append(
            cmd(
                "solid.cylinder",
                diameter="standoff_d",
                height="standoff_h",
                base=[x, y, "floor_t"],
                operation="join",
                targets=["Shell"],
                name=f"Standoff {i}",
            )
        )
    for i, (x, y) in enumerate(holes, 1):
        out.append(
            cmd(
                "solid.cylinder",
                diameter="m2_pilot",
                height="5.5 mm",
                base=[x, y, "floor_t + standoff_h - 4.5 mm"],
                operation="cut",
                targets=["Shell"],
                name=f"Standoff pilot {i}",
            )
        )

    usb_z = "(zb1 + usb_center_h)"
    wire_z = "(zb1 + wire_slot_z)"
    # Wiegand openings, one per WAGO block (config.scad wago_pos x = 36 and 61).
    if land:
        # USB-C in the left wall. YZ sketch: sketch x = Y, sketch y = Z.
        out.append(
            cmd(
                "sketch.create", plane="YZ", offset="-outer_w / 2", name="USB-C opening"
            )
        )
        out += stadium("disp_cy", usb_z, "usb_w", "usb_h")
        out += [
            cmd("sketch.finish"),
            cmd(
                "solid.extrude",
                distance="wall + 1.5 mm",
                start_offset="-1 mm",
                operation="cut",
                targets=["Shell"],
                name="USB-C cut",
            ),
        ]
        # Wiegand in the top wall. XZ sketch: sketch x = X, sketch y = -Z.
        out.append(
            cmd("sketch.create", plane="XZ", offset="outer_h", name="Wiegand openings")
        )
        for x in ("11.5 mm", "-13.5 mm"):  # board_w / 2 - wago x
            out += stadium(x, f"-{wire_z}", "wire_slot_w", "wire_slot_h")
    else:
        # USB-C in the top wall.
        out.append(
            cmd("sketch.create", plane="XZ", offset="outer_h", name="USB-C opening")
        )
        out += stadium("0 mm", f"-{usb_z}", "usb_w", "usb_h")
        out += [
            cmd("sketch.finish"),
            cmd(
                "solid.extrude",
                distance="wall + 1 mm",
                direction="negative",
                operation="cut",
                targets=["Shell"],
                name="USB-C cut",
            ),
        ]
        # Wiegand in the right wall.
        out.append(
            cmd(
                "sketch.create",
                plane="YZ",
                offset="outer_w / 2",
                name="Wiegand openings",
            )
        )
        for y in ("board_bot_y + 36 mm", "board_bot_y + 61 mm"):
            out += stadium(y, wire_z, "wire_slot_w", "wire_slot_h")
    out += [
        cmd("sketch.finish"),
        cmd(
            "solid.extrude",
            distance="wall + 1 mm",
            direction="negative",
            operation="cut",
            targets=["Shell"],
            name="Wiegand cut",
        ),
    ]

    # Countersunk clearance holes for the M3 screws into the bezel pillars.
    # The SCAD cone goes from 6.4 mm to m3_clear over 1.6 mm: an 86.3 degree countersink.
    for i, (x, y) in enumerate(pillars(land), 1):
        out.append(
            cmd(
                "solid.hole",
                position=[x, y, "0 mm"],
                direction=[0, 0, 1],
                diameter="m3_clear",
                depth="floor_t",
                type="countersink",
                cs_diameter="6.4 mm",
                cs_angle="86.3 deg",
                name=f"Pillar screw {i}",
            )
        )

    # Keyholes: the big circle, then a slot that runs up from its centre.
    if land:
        keyholes = [("-35 mm", "inner_top - 14 mm"), ("35 mm", "inner_top - 14 mm")]
    else:
        keyholes = [("0 mm", "wall + 14 mm"), ("0 mm", "inner_top - 14 mm")]
    out.append(cmd("sketch.create", plane="XY", name="Keyholes"))
    for x, y in keyholes:
        out += [
            cmd("sketch.circle.center", center=[x, y], diameter="kh_big"),
            cmd(
                "sketch.circle.center",
                center=[x, f"{y} + kh_slot"],
                diameter="kh_small",
            ),
            cmd(
                "sketch.rectangle.two_point",
                p0=[f"{x} - kh_small / 2", y],
                p1=[f"{x} + kh_small / 2", f"{y} + kh_slot"],
            ),
        ]
    out += [
        cmd("sketch.finish"),
        cmd(
            "solid.extrude",
            distance="floor_t + 0.5 mm",
            operation="cut",
            targets=["Shell"],
            name="Keyhole cut",
        ),
    ]
    return out


def bezel(layout):
    """bezel.scad. Every cut names its target: the shell overlaps the bezel's space."""
    land = layout == "landscape"
    out = [
        # The plate inside the rebate, then the full outline in front of it.
        cmd("sketch.create", plane="XY", offset="Zi", name="Bezel core"),
        rounded_rect(
            ["-(outer_w / 2 - wall / 2 - fit)", "wall / 2 + fit"],
            ["outer_w / 2 - wall / 2 - fit", "outer_h - wall / 2 - fit"],
            "corner_r - wall / 2 - fit",
        ),
        cmd("sketch.finish"),
        cmd(
            "solid.extrude",
            distance="front_t",
            operation="new",
            body_name="Bezel",
            name="Bezel plate",
        ),
        cmd(
            "sketch.create", plane="XY", offset="Zi + tongue_h + fit", name="Bezel lip"
        ),
        rounded_rect(["-outer_w / 2", "0 mm"], ["outer_w / 2", "outer_h"], "corner_r"),
        cmd("sketch.finish"),
        cmd(
            "solid.extrude",
            distance="front_t - tongue_h - fit",
            operation="join",
            targets=["Bezel"],
            name="Bezel lip",
        ),
    ]
    # Landscape turns the display a quarter turn (common.scad display_frame).
    if land:
        display_bosses = [
            (f"{sx}disp_hole_dy / 2", f"disp_cy {sy} disp_hole_dx / 2")
            for sx in "-+"
            for sy in "-+"
        ]
        reader_screws = [
            ("-reader_screw_dy / 2", "reader_cy"),
            ("reader_screw_dy / 2", "reader_cy"),
        ]
        win_centre = ["disp_l / 2 - disp_aa_off - disp_aa_l / 2", "disp_cy"]
        win_half = [
            "(disp_aa_l + 2 * win_margin) / 2",
            "(disp_aa_w + 2 * win_margin) / 2",
        ]
    else:
        display_bosses = [
            (f"{sx}disp_hole_dx / 2", f"disp_cy {sy} disp_hole_dy / 2")
            for sx in "-+"
            for sy in "-+"
        ]
        reader_screws = [
            ("0 mm", "reader_cy - reader_screw_dy / 2"),
            ("0 mm", "reader_cy + reader_screw_dy / 2"),
        ]
        win_centre = ["0 mm", "disp_cy - disp_l / 2 + disp_aa_off + disp_aa_l / 2"]
        win_half = [
            "(disp_aa_w + 2 * win_margin) / 2",
            "(disp_aa_l + 2 * win_margin) / 2",
        ]

    for i, (x, y) in enumerate(display_bosses, 1):
        out.append(
            cmd(
                "solid.cylinder",
                diameter="disp_boss_d",
                height="disp_boss_h",
                base=[x, y, "Zi - disp_boss_h"],
                operation="join",
                targets=["Bezel"],
                name=f"Display boss {i}",
            )
        )
    for i, (x, y) in enumerate(reader_screws, 1):
        out.append(
            cmd(
                "solid.cylinder",
                diameter="reader_boss_d",
                height="reader_boss_h",
                base=[x, y, "Zi - reader_boss_h"],
                operation="join",
                targets=["Bezel"],
                name=f"Reader boss {i}",
            )
        )
    for i, (x, y) in enumerate(pillars(land), 1):
        out.append(
            cmd(
                "solid.cylinder",
                diameter="pillar_d",
                height="Zi - floor_t - pillar_gap",
                base=[x, y, "floor_t + pillar_gap"],
                operation="join",
                targets=["Bezel"],
                name=f"Pillar {i}",
            )
        )

    out += [
        cmd("sketch.create", plane="XY", offset="Zi - 1 mm", name="Display window"),
        rounded_rect(
            [f"{win_centre[0]} - {win_half[0]}", f"{win_centre[1]} - {win_half[1]}"],
            [f"{win_centre[0]} + {win_half[0]}", f"{win_centre[1]} + {win_half[1]}"],
            "1 mm",
        ),
        cmd("sketch.finish"),
        cmd(
            "solid.extrude",
            distance="front_t + 2 mm",
            operation="cut",
            targets=["Bezel"],
            name="Window cut",
        ),
        cmd(
            "solid.cylinder",
            diameter="reader_cable_d",
            height="front_t + 2 mm",
            base=["0 mm", "reader_cy", "Zi - 1 mm"],
            operation="cut",
            targets=["Bezel"],
            name="Reader cable hole",
        ),
    ]
    # Display pilots stop 2.4 mm short of the front face.
    for i, (x, y) in enumerate(display_bosses, 1):
        out.append(
            cmd(
                "solid.cylinder",
                diameter="m3_pilot",
                height="disp_boss_h + 2.2 mm",
                base=[x, y, "Zi - disp_boss_h - 1 mm"],
                operation="cut",
                targets=["Bezel"],
                name=f"Display pilot {i}",
            )
        )
    for i, (x, y) in enumerate(reader_screws, 1):
        out.append(
            cmd(
                "solid.cylinder",
                diameter="reader_pilot",
                height="reader_boss_h + front_t",
                base=[x, y, "Zi - reader_boss_h + 1 mm"],
                operation="cut",
                targets=["Bezel"],
                name=f"Reader pilot {i}",
            )
        )
    for i, (x, y) in enumerate(pillars(land), 1):
        out.append(
            cmd(
                "solid.cylinder",
                diameter="m3_pilot",
                height="17 mm",
                base=[x, y, "floor_t + pillar_gap - 1 mm"],
                operation="cut",
                targets=["Bezel"],
                name=f"Pillar pilot {i}",
            )
        )

    # Engraved outline on the front face showing where the reader goes.
    # The inner rectangle is a hole in the outer one, so only the ring is cut.
    out += [
        cmd(
            "sketch.create",
            plane="XY",
            offset="case_d - reader_groove",
            name="Reader outline",
        ),
        cmd(
            "sketch.rectangle.center",
            center=["0 mm", "reader_cy"],
            corner=["(rdr_x + 0.8 mm) / 2", "reader_cy + (rdr_y + 0.8 mm) / 2"],
        ),
        cmd(
            "sketch.rectangle.center",
            center=["0 mm", "reader_cy"],
            corner=["(rdr_x + 2.4 mm) / 2", "reader_cy + (rdr_y + 2.4 mm) / 2"],
        ),
        cmd("sketch.finish"),
        cmd(
            "solid.extrude",
            distance="reader_groove + 1 mm",
            operation="cut",
            targets=["Bezel"],
            name="Reader outline cut",
        ),
    ]
    return out


def stand(layout):
    """stand.scad, drawn in its own frame at x = stand_x."""

    # stand.scad in_stand(): a case-frame point (y up the case, z out of its
    # front) in the stand's side profile, leaning back by tilt.
    def stand_y(yc, zc):
        return f"stand_front - ({zc}) * cos(tilt) + ({yc}) * sin(tilt)"

    def stand_z(yc, zc):
        return f"stand_floor + ({zc}) * sin(tilt) + ({yc}) * cos(tilt)"

    def case_box(y0, y1, z0, z1):
        """Side profile of a box spanning y0..y1 up the case and z0..z1 through it."""
        corners = [(y0, z0), (y0, z1), (y1, z1), (y1, z0)]
        return cmd(
            "sketch.line",
            closed=True,
            points=[[stand_y(y, z), stand_z(y, z)] for y, z in corners],
        )

    rise = "(stand_pocket * cos(tilt) + 8 mm)"  # height of the cheeks
    front = "(stand_front - pocket_d * cos(tilt) - 2 mm)"
    back = "(stand_front + stand_wall + 4 mm)"
    above = "(stand_pocket + 100 mm)"  # past the top of the stand
    return [
        # The SCAD hull of the slab and the raised block, as one side profile.
        cmd("sketch.create", plane="YZ", offset="stand_x", name="Stand profile"),
        cmd(
            "sketch.line",
            closed=True,
            points=[
                ["0 mm", "0 mm"],
                ["stand_len", "0 mm"],
                ["stand_len", "stand_floor"],
                [back, rise],
                [front, rise],
                ["0 mm", "stand_floor"],
            ],
        ),
        cmd("sketch.finish"),
        cmd(
            "solid.extrude",
            distance="stand_w",
            direction="symmetric",
            operation="new",
            body_name="Stand",
            name="Stand block",
        ),
        cmd("sketch.create", plane="YZ", offset="stand_x", name="Stand pocket"),
        case_box("0 mm", above, "-fit", "pocket_d - fit"),
        cmd("sketch.finish"),
        cmd(
            "solid.extrude",
            distance="pocket_w",
            direction="symmetric",
            operation="cut",
            targets=["Stand"],
            name="Pocket cut",
        ),
        # Open in front, wide enough for the reader.
        cmd("sketch.create", plane="YZ", offset="stand_x", name="Reader notch"),
        case_box(
            "0 mm", above, "pocket_d - 1 mm", "pocket_d - 1 mm + reader_t + 40 mm"
        ),
        cmd("sketch.finish"),
        cmd(
            "solid.extrude",
            distance="rdr_x + 6 mm",
            direction="symmetric",
            operation="cut",
            targets=["Stand"],
            name="Reader notch cut",
        ),
    ]


def design(layout):
    steps = (
        parameters(layout == "landscape")
        + shell(layout)
        + bezel(layout)
        + stand(layout)
    )
    steps += [
        cmd("appearance.assign", bodies=[body], color=colour)
        for body, colour in COLOURS.items()
    ]
    return {"commands": steps}


def main():
    if len(sys.argv) != 2:
        sys.exit(f"usage: {sys.argv[0]} OUTDIR")
    outdir = pathlib.Path(sys.argv[1])
    outdir.mkdir(parents=True, exist_ok=True)
    for layout in LAYOUTS:
        path = outdir / f"kiosk-{layout}.json"
        path.write_text(json.dumps(design(layout), indent=1) + "\n")
        print(path)


if __name__ == "__main__":
    main()
