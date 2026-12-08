#!/usr/bin/env python3
"""Build both sealed cases with solidcraft-cli and export one STL per part.

usage: build.py OUT_DIR

Writes OUT_DIR/sealed-board-case.sc, OUT_DIR/sealed-reader-case.sc and OUT_DIR/stl-raw/<case>__<part>.stl,
with every part in its assembled position (plates.py turns them for printing).
"""

import json
import os
import subprocess
import sys
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.abspath(sys.argv[1])
RAW = os.path.join(OUT, "stl-raw")
os.makedirs(RAW, exist_ok=True)

for tag, args in (("board", []), ("reader", ["--reader"])):
    steps_file = os.path.join(OUT, f"sealed-{tag}-case.json")
    subprocess.run(
        [sys.executable, os.path.join(HERE, "sealed_case.py"), *args, steps_file],
        check=True,
    )
    steps = json.loads(Path(steps_file).read_text())
    bodies = []
    for step in steps:
        name = step["params"].get("body_name")
        if name and name not in bodies:
            bodies.append(name)
    for name in bodies:
        stem = name.replace(" (", "_").replace(")", "").replace(" ", "_")
        steps.append(
            {
                "command": "file.export_stl",
                "params": {
                    "path": os.path.join(RAW, f"{tag}__{stem}.stl"),
                    "bodies": [name],
                },
            }
        )
    Path(steps_file).write_text(json.dumps(steps, indent=1))
    sc = os.path.join(OUT, f"sealed-{tag}-case.sc")
    subprocess.run(
        ["solidcraft-cli", "run", steps_file, "--save", sc],
        check=True,
        stdout=subprocess.DEVNULL,
    )
    print(f"{tag}: {len(bodies)} parts -> {sc}")
