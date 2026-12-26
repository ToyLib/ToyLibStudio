"""Run after building GameplaySmoke. Work only on temporary copies of runtime data."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def check_runtime_assets(base):
    tool = Path(__file__).resolve().parents[2] / "tools/Scripts/behavior_inventory.py"
    api = base / ("CharacterAPI.exe" if os.name == "nt" else "CharacterAPI")
    report = subprocess.check_output([sys.executable, tool, "--character-api", api, "--runtime-dir", base])
    for item in json.loads(report)["games"]:
        print(f"{item['game']}: verified {len(item['graphs'])} graphs and behavior assets", flush=True)


def profile_field(root, executable, backend, project, layout, data):
    # Keep every instance in Watch so population is independent of player distance.
    guide = project / "StateGraphs/TrialGuide.json"
    npc = json.loads(guide.read_text(encoding="utf-8"))
    watch = next(s for s in npc["states"] if s["id"] == "Watch")
    npc.update(initial="Watch", states=[watch], transitions=[])
    guide.write_text(json.dumps(npc), encoding="utf-8")
    other = [n for n in data["npcs"] if n["type"] != "TrialGuide"]
    original_id = next(n["targetId"] for n in data["npcs"] if n["type"] == "TrialGuide")
    phase_file = layout.with_name("Phases.json")
    phases = phase_file.read_text(encoding="utf-8")
    for count in (0, 1, 16, 64):
        trial = json.loads(phases)
        for phase in trial["phases"].values():
            npcs = phase.get("npcs", {})
            if original_id in npcs:
                state = npcs.pop(original_id)
                npcs.update({f"Guide{i}": state for i in range(count)})
        phase_file.write_text(json.dumps(trial), encoding="utf-8")
        data["npcs"] = other + [
            {"type": "TrialGuide", "targetId": f"Guide{i}", "position": [-30 + 3 * (i % 8), 3, 10 + 3 * (i // 8)]}
            for i in range(count)
        ]
        layout.write_text(json.dumps(data), encoding="utf-8")
        (root / ".workflow-profile").write_text(str(count), encoding="ascii")
        subprocess.run([executable, backend, "--workflow-read"], cwd=root, check=True)


def run(executable, backend, profile=False):
    base = executable.parent
    check_runtime_assets(base)
    with tempfile.TemporaryDirectory(prefix="ToyWorkflow-") as tmp:
        root = Path(tmp)
        (root / ".workflow-scratch").touch()
        for folder in ("ToyLib", "ToyKit", "Game/Settings", "Game/OniTaiji", "Game/StarRelay"):
            shutil.copytree(base / folder, root / folder, ignore=shutil.ignore_patterns("*.bak*"))
        project = root / "Game/OniTaiji/KitGear"
        originals = {file: file.read_bytes()
                     for game in ("OniTaiji", "StarRelay")
                     for folder in ("KitGear/Characters", "KitGear/StateGraphs", "KitGear/BehaviorOverrides",
                                    "KitGear/Scripts/Behaviors", "KitGear/Scripts/GameBehaviors")
                     for file in (root / "Game" / game / folder).rglob("*")
                     if file.is_file()}
        subprocess.run([executable, backend, "--workflow-write"], cwd=root, check=True)
        layout = project / "Scenes/Field/Layout.json"
        subprocess.run([executable, backend, "--workflow-read"], cwd=root, check=True)
        if profile:
            data = json.loads(layout.read_text(encoding="utf-8"))
            profile_field(root, executable, backend, project, layout, data)
        if (root / "Game/StarRelay/KitGear").exists():
            raise ValueError("Character workflow created KitGear in StarRelay")
        for file, content in originals.items():
            if file.read_bytes() != content:
                raise ValueError(f"Original behavior asset changed: {file.relative_to(root)}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("executable", type=Path)
    parser.add_argument("backend", choices=["GL", "VK", "check-runtime"])
    parser.add_argument("--profile", action="store_true")
    args = parser.parse_args()
    executable = args.executable.resolve(strict=True)
    if args.backend == "check-runtime":
        check_runtime_assets(executable.parent)
    else:
        run(executable, args.backend, args.profile)
