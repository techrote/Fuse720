#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Run policy tests against the repository's actual shipped toolbar data."""
import json
import pathlib
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parents[2]
layout = json.loads((root / "app/resources/layout/default.json").read_text(encoding="utf-8"))
rows = []
for tab in layout["tabs"]:
    for group in tab["groups"]:
        for entry in group["entries"]:
            if isinstance(entry, str) and entry != "-":
                cmd, button = entry, False
            elif isinstance(entry, dict) and "command" in entry:
                cmd, button = entry["command"], bool(entry.get("button"))
            else:
                continue
            rows.append(f'{tab["tab"].replace(" ", "_")} {group["group"].replace(" ", "_")} {cmd} {int(button)}')
with tempfile.TemporaryDirectory() as scratch:
    executable = pathlib.Path(scratch) / "profile-policy"
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    str(root / "app/tests/fuse720_workspace_profile.cpp"), "-o", str(executable)], check=True)
    subprocess.run([str(executable)], input="\n".join(rows), text=True, check=True)
