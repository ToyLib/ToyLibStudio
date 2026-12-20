"""Run isolated fixed-step character benchmarks and retain per-frame samples."""
import argparse
import csv
import json
import math
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import tempfile

MODES = {"idle": "ToyKit.Preset.Idle", "native": "ToyKit.Patrol",
         "lua": "ToyKit.Preset.Patrol", "battle": None}


def summary(row):
    out = {}
    for key, values in row.items():
        if isinstance(values, list) and key != "cycle_memory":
            ordered = sorted(values)
            out[key] = {"median": statistics.median(values),
                        "p95": ordered[math.ceil(.95 * len(values)) - 1]}
    return out


def write_csv(results, path):
    rows = []
    for item in results["cases"]:
        row = {"mode": item["mode"], "count": item["count"]}
        for key, stats in item["stats"].items():
            for measure, value in stats.items():
                row[f"{key}_{measure}"] = round(value, 3)
        for key, value in item.items():
            if key == "stats":
                continue
            if isinstance(value, dict):
                row.update({f"{key}_{metric}": v for metric, v in value.items()})
            elif isinstance(value, (int, float)):
                row[key] = round(value, 3)
        rows.append(row)
    with path.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--backend", choices=["GL", "VK"], default="GL")
    parser.add_argument("--counts", type=int, nargs="+", default=[0, 1, 16, 64, 128])
    parser.add_argument("--modes", choices=list(MODES), nargs="+", default=list(MODES))
    args = parser.parse_args()
    exe = args.executable.resolve(strict=True)
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    results = {"platform": platform.platform(), "backend": args.backend, "cases": []}
    with tempfile.TemporaryDirectory(prefix="CharacterBench-") as tmp:
        root = Path(tmp)
        (root / ".bench-scratch").touch()
        for folder in ["Game/Settings", "Game/OniTaiji", "ToyLib", "ToyKit"]:
            shutil.copytree(exe.parent / folder, root / folder)
        settings = root / "Game/Settings/System/Application_Settings.json"
        config = json.loads(settings.read_text())
        config.update(target_fps=0, developerMode={"enabled": False, "editorWindow": False})
        settings.write_text(json.dumps(config))
        results["screen"] = config["screen"]
        project = root / "Game/OniTaiji"
        for file in ["Studio/Scripts/Behaviors/Cactoro_Battle.lua", "../../ToyKit/Assets/Behaviors/Wander.lua"]:
            script = project / file
            script.write_text("math.randomseed(160)\n" + script.read_text(encoding="utf-8"), encoding="utf-8")
        graph = project / "Studio/StateGraphs/Benchmark.json"
        for n in args.counts:
            for mode in args.modes:
                if not n and mode != args.modes[0]:
                    continue
                if mode != "battle":
                    state = dict(id="Run", behavior=MODES[mode], implementation="C++" if mode == "native" else "Lua")
                    graph.write_text(json.dumps(dict(version=1, id="Benchmark", initial="Run",
                                                     states=[state], transitions=[])))
                name = f"{mode}-{n}"
                log = out / (name + ".log")
                with log.open("wb") as stream:
                    subprocess.run([exe, args.backend, mode, str(n)], cwd=root, timeout=180,
                                   stdout=stream, stderr=subprocess.STDOUT, check=True)
                raw = root / "bench.json"
                data = json.loads(raw.read_text())
                shutil.move(raw, out / (name + ".json"))
                stats = summary(data)
                # A requested reset may be deferred until an ongoing attack finishes.
                stats["transitions"] = {"count": sum(data["transition_calls"]),
                                        "total_us": sum(data["transition_us"])}
                stats["cycle_heap"] = {"first": data["cycle_memory"][0]["lua_bytes"],
                                        "last": data["cycle_memory"][-1]["lua_bytes"]}
                results["cases"].append(dict(mode=mode, count=n, stats=stats,
                                             **{k: v for k, v in data.items() if not isinstance(v, list)}))
                (out / "summary.json").write_text(json.dumps(results, indent=2) + "\n")
                write_csv(results, out / "summary.csv")
                print(name, "frame us", stats["frame_us"], "simulation us", stats["simulation_us"],
                      "draw calls", stats["draw_calls"]["median"], flush=True)


if __name__ == "__main__":
    main()
