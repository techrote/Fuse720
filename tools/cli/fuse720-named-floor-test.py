# SPDX-License-Identifier: MIT
"""Persistent named topology recovery through a real native save and result store."""
import argparse
import json
import math
import os
from pathlib import Path
import subprocess
import tempfile

p = argparse.ArgumentParser()
p.add_argument("--cli", required=True, type=Path)
p.add_argument("--work", required=True, type=Path)
args = p.parse_args()
cli = args.cli.resolve()
work = args.work.resolve()
work.mkdir(parents=True, exist_ok=True)
fixtures = Path(__file__).resolve().parent / "tests"
env = dict(os.environ, MITCAD_CLOUD_AVAILABLE="0", MITCAD_RESULT_STORE="off")
r, f = 4.0, 0.5
radius = r - f
# Integral of the material restored at the concave rounded floor:
# pi * integral (r^2 - (r-f + sqrt(f^2-u^2))^2) du, u=0..f.
added = math.pi * ((r*r-radius*radius-f*f)*f + f**3/3 - 2*radius*math.pi*f*f/4)
healthy = 24000 - 2*math.pi*r*r*4 + added
broken = 24000 - math.pi*r*r*14


def call(folder, *cmd):
    out = subprocess.run([str(cli), *map(str, cmd)], cwd=folder, env=env,
                         capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=30)
    if out.returncode:
        raise AssertionError(f"{cmd}: exit {out.returncode}\n{out.stdout}\n{out.stderr}")
    return out.stdout


with tempfile.TemporaryDirectory(prefix="named-floor-", dir=work) as directory:
    folder = Path(directory)
    for phase, input_name, output_name in (
        ("create", None, "healthy"),
        ("break", "healthy", "broken"),
        ("repair", "broken", "repaired"),
    ):
        script = fixtures / f"fuse720_named_floor_{phase}.json"
        command = ["run", script]
        if input_name:
            command += ["--open", folder / f"{input_name}.mitcad"]
        command += ["--save", folder / f"{output_name}.mitcad"]
        print(call(folder, *command), end="")
        count = sum("expect" in row for row in json.loads(script.read_text(encoding="utf-8")))
        print(f"{phase}: {count} native command expectations passed")

    for name in ("healthy", "repaired"):
        print(call(folder, "export-script", folder / f"{name}.mitcad",
                   folder / f"{name}.json", "--check").strip())
    assert (folder / "healthy.json").read_bytes() == (folder / "repaired.json").read_bytes(),         "explicit repair did not restore the original editable replay exactly"

    store = folder / "result-store"
    # Deliberately keep one store across different saved source states and
    # evaluate the broken state twice. The healthy fillet must not restore
    # into the broken state, even when its earlier valid result exists.
    for name, expected, required_sources in (
        ("healthy", healthy, {"F5": "evaluated"}),
        ("broken", broken, {"F2": "store", "F5": "evaluated"}),
        ("broken", broken, {"F2": "store", "F3": "store", "F4": "store", "F5": "evaluated"}),
        ("repaired", healthy, {"F2": "store", "F3": "store", "F4": "store", "F5": "store"}),
        ("healthy", healthy, {"F5": "store"}),
    ):
        out = call(folder, "info", folder / f"{name}.mitcad", "--json", "--diagnostics",
                   "--result-store", store, "--persist-min-ms", 0)
        data = json.loads(out[out.index("{"):])
        report = data["report"]
        assert len(report["bodies"]) == 1
        body = report["bodies"][0]
        assert body["uid"] == "F2.b0"
        assert math.isclose(body["volume"], expected, rel_tol=1e-10, abs_tol=1e-7)
        assert body["faces"] == (9 if name == "broken" else 11)
        status = {f["uid"]: f for f in report["timeline"]["features"]}
        assert status["F3"]["status"] == status["F4"]["status"] == "ok"
        assert status["F5"]["status"] == ("error" if name == "broken" else "ok")
        if name == "broken":
            assert "the body has no edge E{F3:hole0.tip|F3:hole0.wall}" in status["F5"]["error"]
            assert "suggestions only, not applied" in status["F5"]["error"]
        receipt = data["cache"]["last_recompute"]
        sources = {f["uid"]: f["source"] for f in receipt["features"]}
        for feature, source in required_sources.items():
            assert sources[feature] == source, (name, feature, sources)
        print(f"cache {name}: restored {receipt['restored']}, evaluated {receipt['evaluated']}, "
              f"F5 {status['F5']['status']}/{sources['F5']}, volume {body['volume']:.12f}")
print("named floor history, editable replay and result-store provenance passed")
