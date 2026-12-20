"""Assemble editable Designer documents with the current module catalog and Lua code."""
from pathlib import Path
import shutil


def create_designer_fixture(root):
    repo = Path(__file__).resolve().parents[2]
    kit = Path("ToyKit/Assets/Behaviors")
    shutil.copytree(repo / kit, root / kit)
    studio = Path("Game/StarRelay/KitGear")
    shutil.copytree(repo / "tests/fixtures/Designer", root / studio)
    catalog = studio / "Generated/CharacterAPI.json"
    (root / catalog).parent.mkdir()
    shutil.copyfile(repo / "tools/Generated/StarRelay/CharacterAPI.json", root / catalog)
    scripts = studio.parent / "Scripts/Behaviors"
    (root / scripts).mkdir(parents=True)
    for name in ("Welcome.lua", "Patrol.lua", "Courier.lua"):
        script = scripts / name
        shutil.copyfile(repo / script, root / script)
