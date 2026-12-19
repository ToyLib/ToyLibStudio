"""Exercise the public inventory command on a disposable StarRelay project."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def check(root, scanner, expected):
    def snapshot():
        return {p: (p.stat().st_mtime_ns, p.read_bytes()) for p in root.rglob("*") if p.is_file()}

    before = snapshot()
    run = subprocess.run([sys.executable, root / "tools/Scripts/behavior_inventory.py",
                          "--game", "StarRelay", "--scanner", scanner],
                         capture_output=True, text=True)
    if snapshot() != before:
        raise AssertionError("Audit changed the project")
    if run.returncode != expected:
        raise AssertionError(run.stderr)
    return json.loads(run.stdout)["games"][0]["diagnostics"]


def exercise(root, scanner):
    repo = Path(__file__).resolve().parents[2]
    tool = Path("tools/Scripts/behavior_inventory.py")
    (root / tool.parent).mkdir(parents=True)
    shutil.copyfile(repo / tool, root / tool)
    for folder in ("ToyKit/Assets/Behaviors", "Game/StarRelay/Assets/Scripts",
                   "Game/StarRelay/Studio/Characters", "Game/StarRelay/Studio/StateGraphs",
                   "Game/StarRelay/Studio/LuaBehaviors", "Game/StarRelay/Studio/Generated"):
        shutil.copytree(repo / folder, root / folder)

    welcome = root / "Game/StarRelay/Assets/Scripts/Welcome.lua"
    original = welcome.read_text()
    # Welcome inherits its dependencies from the C++ catalog. Never run the script.
    welcome.write_text('error("must not execute")\n-- ctx:request("Ignored")\n' + original.replace(
        'ctx:request("ToyKit.FaceTarget")', 'ctx:request("Missing")\n        ctx:request("ToyKit.Move", input)'))
    issues = check(root, scanner, 1)
    greeting = [d for d in issues if d["graph"] == "Receptionist" and d["state"] == "Greeting"]
    assert {(d["code"], d["action"]) for d in greeting} == {
        ("unused-declaration", "ToyKit.FaceTarget"), ("undeclared-action", "Missing"),
        ("unknown-action", "Missing"), ("undeclared-action", "ToyKit.Move"),
        ("player-only", "ToyKit.Move")}
    assert all(d["script"] == welcome.relative_to(root).as_posix() for d in greeting)
    assert any(d.get("character") == "Master" and d["role"] == "NPC" for d in greeting)
    assert any(d["graph"] == "ReceptionistPatrol" for d in issues)
    assert not any(d["graph"] == "ReceptionistPatrol" and d["code"] == "player-only" for d in issues)

    welcome.write_text(original)
    # Also audit presets and declarations outside all selected graphs.
    idle = root / "ToyKit/Assets/Behaviors/Idle.lua"
    idle.write_text('ctx:request(choice)\n')
    issues = check(root, scanner, 0)
    assert all(d["severity"] == "review" for d in issues)
    assert any(d["code"] == "dynamic-request" and d["lines"] == [1]
               and not d["annotated"] and d["state"] is None for d in issues)
    idle.write_text('-- @action ToyKit.Idle\nctx:request(choice)\n')
    issues = check(root, scanner, 0)
    assert len(issues) == 1 and issues[0]["annotated"] and issues[0]["lines"] == [2]
    idle.write_text('ctx:request("NotRegistered")\n')
    issues = check(root, scanner, 1)
    assert any(d["code"] == "unknown-action" and d["behavior"] == "ToyKit.Preset.Idle" for d in issues)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as scratch:
        exercise(Path(scratch), sys.argv[1])
