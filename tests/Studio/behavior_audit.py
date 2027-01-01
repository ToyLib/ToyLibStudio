"""Exercise the public inventory command on a disposable StarRelay project."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from designer_fixture import create_designer_fixture


def check(root, scanner, expected):
    def snapshot():
        return {p: (p.stat().st_mtime_ns, p.read_bytes()) for p in root.rglob("*") if p.is_file()}

    before = snapshot()
    run = subprocess.run([sys.executable, root / "tools/Scripts/behavior_inventory.py",
                          "--game", "StarRelay", "--scanner", scanner],
                         capture_output=True, text=True)
    if snapshot() != before:
        raise AssertionError("Audit changed the project")
    if run.returncode != expected or not run.stdout.strip():
        raise AssertionError(run.stderr)
    return json.loads(run.stdout)["games"][0]["diagnostics"]


def exercise(root, scanner):
    repo = Path(__file__).resolve().parents[2]
    tool = Path("tools/Scripts/behavior_inventory.py")
    (root / tool.parent).mkdir(parents=True)
    shutil.copyfile(repo / tool, root / tool)
    create_designer_fixture(root)
    studio = root / "Game/StarRelay/KitGear"
    (studio / "AI").mkdir()
    (studio / "StateGraphs").rename(studio / "AI/Graphs")
    (studio / "Settings.json").write_text(json.dumps({"directories": {"stategraphs": "AI/Graphs"}}))
    characters = studio / "Characters"
    draft = json.loads((characters / "Guide.json").read_text())
    draft.update(id="Draft", role="None")
    draft.pop("stateGraph", None)
    draft.pop("turnSpeedDegPerSec", None)
    (characters / "Draft.json").write_text(json.dumps(draft))

    welcome = root / "Game/StarRelay/KitGear/Scripts/GameBehaviors/Welcome.lua"
    original = welcome.read_text()
    # Welcome inherits its dependencies from the C++ catalog. Never run the script.
    welcome.write_text('error("must not execute")\n-- ctx:request("Ignored")\n' + original.replace(
        'ctx:request("ToyKit.FaceTarget")', 'ctx:request("Missing")\n        ctx:request("ToyKit.Move", input)'))
    issues = check(root, scanner, 1)
    greeting = [d for d in issues if d["graph"] == "TestGreeting" and d["state"] == "Greeting"]
    assert {(d["code"], d["action"]) for d in greeting} == {
        ("unused-declaration", "ToyKit.FaceTarget"), ("undeclared-action", "Missing"),
        ("unknown-action", "Missing"), ("undeclared-action", "ToyKit.Move"),
        ("player-only", "ToyKit.Move")}
    assert all(d["script"] == welcome.relative_to(root).as_posix() for d in greeting)
    assert any(d.get("character") == "Guide" and d["role"] == "NPC" for d in greeting)
    assert any(d["graph"] == "TestPatrol" for d in issues)
    assert not any(d["graph"] == "TestPatrol" and d["code"] == "player-only" for d in issues)

    welcome.write_text(original)
    # A native preset shares the Lua declaration, without requiring a project catalog entry.
    path = studio / "AI/Graphs/TestPatrol.json"
    graph = json.loads(path.read_text())
    for language in ("C++", "Lua"):
        graph["states"][0].update(behavior="ToyKit.Preset.Follow", implementation=language, parameters={})
        path.write_text(json.dumps(graph))
        assert not check(root, scanner, 0)

    # Also audit presets and declarations outside all selected graphs.
    idle = root / "ToyKit/Assets/Behaviors/Idle.lua"
    idle.write_text('ctx:request(choice)\n')
    issues = check(root, scanner, 0)
    assert all(d["severity"] == "review" for d in issues)
    assert any(d["code"] == "dynamic-request" and d["lines"] == [1]
               and not d["annotated"] and d["state"] is None for d in issues)
    idle.write_text('-- @action ToyKit.Idle\nctx:request(choice)\n')
    issues = check(root, scanner, 1)
    assert any(d["code"] == "dynamic-request" and d["annotated"] and d["lines"] == [2] for d in issues)
    # 宣言されたスロットの既定 ID は直接参照の宣言にはならない。
    assert any(d["code"] == "undeclared-action" and d["action"] == "ToyKit.Idle" for d in issues)
    idle.write_text('ctx:requestSlot("missing")\nctx:requestSlot(choice)\n')
    issues = check(root, scanner, 1)
    assert {d["code"] for d in issues} == {"undeclared-slot", "dynamic-slot"}
    idle.write_text('ctx:request("NotRegistered")\n')
    issues = check(root, scanner, 1)
    assert any(d["code"] == "unknown-action" and d["behavior"] == "ToyKit.Preset.Idle" for d in issues)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as scratch:
        exercise(Path(scratch), sys.argv[1])
