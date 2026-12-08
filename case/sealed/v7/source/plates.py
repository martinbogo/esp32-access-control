#!/usr/bin/env python3
"""Lay the sealed case parts out on Kobra S1 build plates (250 x 250) by material and write OrcaSlicer
3MF projects from the user's blank template, plus one STL per part in print orientation.

usage: plates.py STL_DIR TEMPLATE OUT_DIR

STL_DIR is build.py's stl-raw folder. TEMPLATE is a blank OrcaSlicer project (.3mf) for the printer, or
its unpacked folder.
"""

import json
import os
import shutil
import sys
import uuid
import zipfile
from pathlib import Path

import numpy as np
import trimesh

STL, TPL, OUT = sys.argv[1:4]
if TPL.endswith(".3mf"):  # a blank project saved from OrcaSlicer: unpack it
    import tempfile

    unpacked = tempfile.mkdtemp()
    zipfile.ZipFile(TPL).extractall(unpacked)
    TPL = unpacked
BED, GAP, MARGIN = 250.0, 8.0, 10.0

# (file stem, print name, axis that must point down: None = as modelled, "flip" = turn over)
CASE = [("Base", "Base", None), ("Lid", "Lid", "flip")]
TPU = [
    ("USB_plug_TPU", "USB plug", (1, 0, 0)),  # cap face down
    ("Reader_1_grommet_TPU", "Cable grommet 1", (0, 1, 0)),  # inner flange down
    ("Reader_2_grommet_TPU", "Cable grommet 2", (0, 1, 0)),
    ("J1_grommet_TPU", "Jumper grommet 1", (1, 0, 0)),
    ("J2_grommet_TPU", "Jumper grommet 2", (1, 0, 0)),
]
TPU_READER = [
    ("Reader_gasket_TPU", "Reader pad", None),
    ("Reader_pigtail_grommet_TPU", "Pigtail grommet", None),
]

PLATES = [
    (
        "reader-case_PETG",
        "reader",
        CASE,
        3,
        {
            "wall_loops": "4",
            "top_shell_layers": "5",
            "bottom_shell_layers": "4",
            "sparse_infill_density": "25%",
        },
    ),
    (
        "reader-case_TPU-90A",
        "reader",
        TPU + TPU_READER,
        1,
        {"wall_loops": "3", "sparse_infill_density": "100%"},
    ),
    (
        "board-case_PETG",
        "board",
        CASE,
        3,
        {
            "wall_loops": "4",
            "top_shell_layers": "5",
            "bottom_shell_layers": "4",
            "sparse_infill_density": "25%",
        },
    ),
    (
        "board-case_TPU-90A",
        "board",
        TPU,
        1,
        {"wall_loops": "3", "sparse_infill_density": "100%"},
    ),
]


def orient(mesh, down):
    if down == "flip":
        mesh.apply_transform(trimesh.transformations.rotation_matrix(np.pi, [1, 0, 0]))
    elif down is not None:
        a = np.array(down, float)
        mesh.apply_transform(trimesh.geometry.align_vectors(a, [0, 0, -1]))
    lo, hi = mesh.bounds
    mesh.apply_translation([-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, -lo[2]])
    return mesh


def layout(meshes):
    """Shelf packing, largest first, then centre the whole group on the bed."""
    items = sorted(range(len(meshes)), key=lambda i: -meshes[i].extents[1])
    pos, x, y, row_h = {}, 0.0, 0.0, 0.0
    for i in items:
        w, d = meshes[i].extents[:2]
        if x > 0 and x + w > BED - 2 * MARGIN:
            x, y, row_h = 0.0, y + row_h + GAP, 0.0
        pos[i] = (x + w / 2, y + d / 2)
        x += w + GAP
        row_h = max(row_h, d)
    xs = [pos[i][0] + s * meshes[i].extents[0] / 2 for i in pos for s in (-1, 1)]
    ys = [pos[i][1] + s * meshes[i].extents[1] / 2 for i in pos for s in (-1, 1)]
    ox, oy = (BED - (max(xs) + min(xs))) / 2, (BED - (max(ys) + min(ys))) / 2
    assert (
        max(xs) - min(xs) <= BED - 2 * MARGIN + 1e-6
        and max(ys) - min(ys) <= BED - 2 * MARGIN + 1e-6
    ), "too big"
    return {i: (p[0] + ox, p[1] + oy) for i, p in pos.items()}


def mesh_xml(oid, m):
    v = "\n".join(
        f'     <vertex x="{a:.5f}" y="{b:.5f}" z="{c:.5f}"/>' for a, b, c in m.vertices
    )
    t = "\n".join(f'     <triangle v1="{a}" v2="{b}" v3="{c}"/>' for a, b, c in m.faces)
    return (
        f'  <object id="{oid}" p:UUID="{uuid.uuid4()}" type="model">\n   <mesh>\n    <vertices>\n{v}\n    </vertices>\n'
        f"    <triangles>\n{t}\n    </triangles>\n   </mesh>\n  </object>\n"
    )


NS = (
    'xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02" '
    'xmlns:BambuStudio="http://schemas.bambulab.com/package/2021" '
    'xmlns:p="http://schemas.microsoft.com/3dmanufacturing/production/2015/06" requiredextensions="p"'
)

os.makedirs(OUT, exist_ok=True)
tmain = Path(f"{TPL}/3D/3dmodel.model").read_text()
head = tmain[: tmain.index("<resources>")]
settings = json.loads(Path(f"{TPL}/Metadata/project_settings.config").read_text())
report = []
for plate, case, parts, slot, overrides in PLATES:
    meshes, names = [], []
    for stem, pname, down in parts:
        m = trimesh.load(f"{STL}/{case}__{stem}.stl")
        assert m.is_watertight, stem
        meshes.append(orient(m, down))
        names.append(pname)
    pos = layout(meshes)
    stl_dir = f"{OUT}/{plate}_stl"
    os.makedirs(stl_dir, exist_ok=True)
    objs, comps, items, cfg_objs, inst = [], [], [], [], []
    for i, (m, n) in enumerate(zip(meshes, names), 1):
        m.export(f"{stl_dir}/{n.replace(' ', '_')}.stl")
        sub = mesh_xml(i, m)
        objs.append((i, sub))
        mid = 100 + i
        comps.append(
            f'  <object id="{mid}" p:UUID="{uuid.uuid4()}" type="model">\n   <components>\n'
            f'    <component p:path="/3D/Objects/object_{i}.model" objectid="{i}" p:UUID="{uuid.uuid4()}" '
            f'transform="1 0 0 0 1 0 0 0 1 0 0 0"/>\n   </components>\n  </object>\n'
        )
        x, y = pos[i - 1]
        items.append(
            f'  <item objectid="{mid}" p:UUID="{uuid.uuid4()}" transform="1 0 0 0 1 0 0 0 1 {x:.3f} {y:.3f} 0" printable="1"/>\n'
        )
        cfg_objs.append(
            f'  <object id="{mid}">\n    <metadata key="name" value="{n}"/>\n'
            f'    <metadata key="extruder" value="{slot}"/>\n'
            f'    <part id="{i}" subtype="normal_part">\n      <metadata key="name" value="{n}"/>\n'
            f'      <metadata key="matrix" value="1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"/>\n'
            f'      <metadata key="source_file" value="{n}.stl"/>\n'
            f"    </part>\n  </object>\n"
        )
        inst.append(
            f'    <model_instance>\n      <metadata key="object_id" value="{mid}"/>\n'
            f'      <metadata key="instance_id" value="0"/>\n      <metadata key="identify_id" value="{1000 + i}"/>\n'
            f"    </model_instance>\n"
        )
        report.append(
            f"{plate}: {n} at ({x:.0f}, {y:.0f}), {m.extents[0]:.1f} x {m.extents[1]:.1f} x {m.extents[2]:.1f}"
        )
    work = f"{OUT}/.{plate}"
    shutil.rmtree(work, ignore_errors=True)
    shutil.copytree(TPL, work)
    main = (
        head.replace("<model ", "<model ", 1)
        + " <resources>\n"
        + "".join(comps)
        + " </resources>\n <build>\n"
        + "".join(items)
        + " </build>\n</model>\n"
    )
    Path(f"{work}/3D/3dmodel.model").write_text(main)
    os.makedirs(f"{work}/3D/Objects", exist_ok=True)
    os.makedirs(f"{work}/3D/_rels", exist_ok=True)
    rels = []
    for i, sub in objs:
        Path(f"{work}/3D/Objects/object_{i}.model").write_text(
            f'<?xml version="1.0" encoding="UTF-8"?>\n<model unit="millimeter" xml:lang="en-US" {NS}>\n'
            f' <metadata name="BambuStudio:3mfVersion">1</metadata>\n <resources>\n{sub} </resources>\n <build/>\n</model>\n'
        )
        rels.append(
            f' <Relationship Target="/3D/Objects/object_{i}.model" Id="rel-{i}" '
            f'Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>'
        )
    Path(f"{work}/3D/_rels/3dmodel.model.rels").write_text(
        '<?xml version="1.0" encoding="UTF-8"?>\n<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">\n'
        + "\n".join(rels)
        + "\n</Relationships>\n"
    )
    cfg = Path(f"{TPL}/Metadata/model_settings.config").read_text()
    cfg = cfg.replace(
        '<metadata key="plater_name" value=""/>',
        f'<metadata key="plater_name" value="{plate}"/>',
    )
    cfg = cfg.replace("  <plate>", "".join(cfg_objs) + "  <plate>", 1)
    cfg = cfg.replace("  </plate>", "".join(inst) + "  </plate>", 1)
    Path(f"{work}/Metadata/model_settings.config").write_text(cfg)
    s = dict(settings)
    cols = list(s["filament_colour"])
    cols[2], cols[0] = "#2E3033", "#F26A1B"  # slot 3 charcoal PETG, slot 1 orange TPU
    s["filament_colour"] = cols
    for k, v in overrides.items():
        assert k in s, k
        s[k] = v
    diff = list(s["different_settings_to_system"])
    keys = set(filter(None, diff[0].split(";"))) | set(overrides)
    diff[0] = ";".join(sorted(keys))
    s["different_settings_to_system"] = diff
    Path(f"{work}/Metadata/project_settings.config").write_text(
        json.dumps(s, indent="\t")
    )
    out = f"{OUT}/{plate}.3mf"
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        z.write(
            f"{work}/[Content_Types].xml", "[Content_Types].xml"
        )  # first, as the OPC spec wants
        for root, _, files in os.walk(work):
            for f in files:
                full = os.path.join(root, f)
                arc = os.path.relpath(full, work)
                if arc != "[Content_Types].xml":
                    z.write(full, arc)
    shutil.rmtree(work)
print("\n".join(report))
