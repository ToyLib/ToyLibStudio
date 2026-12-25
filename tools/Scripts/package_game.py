"""Assemble a single-game directory from the source assets and a CMake build."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from behavior_distribution import UTILITIES, manifest, verify


def bundle_mac(executable):
    """Relocate Homebrew-linked Mach-O dependencies, then ad-hoc sign each copy."""
    libs = executable.parent / "lib"
    libs.mkdir()
    originals = {}
    pending = [executable]
    while pending:
        binary = pending.pop()
        listing = subprocess.check_output(["otool", "-L", binary], text=True).splitlines()
        args = []
        if binary != executable:
            args = ["-id", "@loader_path/" + binary.name]
            listing = listing[1:]  # otool prints LC_ID_DYLIB before dependencies.
        for row in listing[1:]:
            name = row.strip().split(" (compatibility version")[0]
            if name.startswith(("/System/", "/usr/lib/")):
                continue
            source = Path(name)
            if name.startswith(("@loader_path/", "@rpath/")) and binary in originals:
                source = originals[binary].parent / name.split("/", 1)[1]
            if not source.is_absolute() or not source.is_file():
                raise ValueError(f"Unresolved library {name} in {binary}")
            local = libs / source.name
            if local not in originals:
                originals[local] = source.resolve()
                shutil.copy2(source, local)
                pending.append(local)
            elif originals[local] != source.resolve():
                raise ValueError(f"Conflicting libraries for {local}")
            args.extend(["-change", name, "@loader_path/" + local.relative_to(binary.parent).as_posix()])
        binary.chmod(0o755)
        if args:
            subprocess.run(["install_name_tool", *args, binary], check=True)
        subprocess.run(["codesign", "-f", "-s", "-", binary], check=True)


def copy_resources(root, stage, game, dependencies, backend, *, check=True):
    def copy(rel):
        src = root / rel
        if src.is_symlink() or not src.is_file() or not src.resolve().is_relative_to(root):
            raise ValueError(f"Invalid resource: {src}")
        dest = stage / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dest)

    def tree(rel, skip=()):
        folder = root / rel
        if not folder.is_dir():
            raise ValueError(f"Missing resources: {folder}")
        for path in folder.rglob("*"):
            parts = path.relative_to(folder).parts
            # Templates belong to Designer. The manifest supplies referenced utilities.
            if path.is_relative_to(root / UTILITIES) or path.is_relative_to(root / "ToyKit/Assets/Scripts/Templates"):
                continue
            if parts[0] in skip or any(p.startswith(".") for p in parts) or ".bak" in path.name:
                continue
            if path.is_file():
                copy(path.relative_to(root))

    tree("ToyLib/Settings")
    tree("ToyLib/Shaders/VK/spv")
    if backend == "GL":
        tree("ToyLib/Shaders/GL")
    tree("ToyKit/Assets", {"Templates", "Behaviors"})
    # IScene::RegisterSceneCapture falls back to these at runtime.
    tree("ToyKit/Assets/Templates/Captures")
    if game is not None:
        tree(f"Game/{game}/Assets", {"Scripts"})
    if game is not None and (root / "Game" / game / "KitGear").is_dir():
        tree(f"Game/{game}/KitGear", {"Generated", "Characters", "Scripts", "StateGraphs", "BehaviorOverrides"})
    # Behavior scripts come from the manifest. Other runtime Lua (e.g. projectile motion)
    # is loaded independently of the character registry.
    if game is not None:
        for folder in ("Scripts", "KitGear/Scripts", "Assets/Scripts"):
            scripts = f"Game/{game}/{folder}"
            if (root / scripts).is_dir():
                tree(scripts, {"Behaviors", "Generated", "Templates", "BehaviorAPI.lua"})
    tree("Game/Settings", {"System"})
    for name in ("InputConfig", "Renderer_Settings", "Application_Settings"):
        # Never read local input, display or developer preferences from the source tree.
        dest = stage / "Game/Settings/System" / f"{name}.json"
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(stage / "ToyLib/Settings" / dest.name, dest)
    for folder in ("ToyLib/Settings", "Game/Settings/System"):
        path = stage / folder / "Application_Settings.json"
        config = json.loads(path.read_text(encoding="utf-8"))
        config.update(renderer_backend=backend, developerMode={"enabled": False, "editorWindow": False})
        path.write_text(json.dumps(config, indent=2) + "\n", encoding="utf-8")
    for rel in dependencies["files"]:
        copy(rel)
    issues = verify(stage, dependencies["files"]) if check else []
    if issues:
        raise ValueError(issues)


def publish(stage, output, game):
    marker = ".toy-distribution"
    (stage / marker).write_text(game, encoding="utf-8")
    old = stage.parent / "previous"
    if output.is_symlink():
        raise ValueError(f"Refusing symlink output: {output}")
    if output.exists():
        tag = output / marker
        if any(output.iterdir()) and (not tag.is_file() or tag.read_text(encoding="utf-8") != game):
            raise ValueError(f"Not an empty directory or a previous {game} package: {output}")
        output.rename(old)
    try:
        stage.rename(output)
    except OSError:
        if old.exists():
            old.rename(output)
        raise


def bundle_runtime(executable, binary):
    if sys.platform == "darwin":
        bundle_mac(executable)
    elif sys.platform == "win32":
        for dll in binary.parent.glob("*.dll"):
            shutil.copy2(dll, executable.parent / dll.name)
    elif sys.platform.startswith("linux"):
        libs = executable.parent / "lib"
        libs.mkdir()
        for row in subprocess.check_output(["ldd", binary], text=True).splitlines():
            if "=> not found" in row:
                raise ValueError(row)
            name, sep, location = row.strip().partition(" => ")
            if not sep or name in ("libc.so.6", "libm.so.6", "libdl.so.2", "librt.so.1", "libpthread.so.0"):
                continue
            path = Path(location.rsplit(" (", 1)[0])
            if path.is_absolute():
                shutil.copy2(path, libs / name)


def package(root, projects, binary, scanner, output, backend):
    if (binary.parent / "ToyProjectRoot.txt").exists():
        raise ValueError("Use a separate TOY_DEVELOPMENT_MODE=OFF build directory")
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as scratch:
        stage = Path(scratch) / "new"
        stage.mkdir()
        names = []
        common = False
        expected = {}
        for project in projects:
            group, game = project.split("/")
            if group not in ("Game", "Sandbox") or not game.isidentifier():
                raise ValueError(project)
            names.append(game)
            if project in ("Game/StarRelay", "Game/OniTaiji"):
                data = manifest(root, game, scanner)
                if any(d["severity"] == "error" for d in data["diagnostics"]):
                    raise ValueError(data["diagnostics"])
                copy_resources(root, stage, game, data, backend, check=False)
                expected.update(data["files"])
                common = True
                name = "behavior-manifest.json" if len(projects) == 1 else f"{game}-manifest.json"
                (stage / name).write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
            else:
                for folder in ("Assets", "KitGear", "Scripts"):
                    src = root / project / folder
                    if src.is_dir():
                        shutil.copytree(src, stage / project / folder,
                                        ignore=shutil.ignore_patterns(".*", "*.bak*", "*.tmp", "Generated",
                                                                    "BehaviorAPI.lua", "CharacterAPI.json"))
            shaders = binary.parent / "ProjectShaders" / game
            if shaders.is_dir():
                shutil.copytree(shaders, stage / "ProjectShaders" / game)
        if not common:
            copy_resources(root, stage, None, {"files": {}}, backend, check=False)
        if expected:
            issues = verify(stage, expected)
            if issues:
                raise ValueError(issues)
        executable = stage / ((names[0] + binary.suffix) if len(names) == 1 else binary.name)
        shutil.copy2(binary, executable)
        bundle_runtime(executable, binary)
        publish(stage, output, ",".join(names))
    print(f"Packaged {projects} in {output}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    selection = parser.add_mutually_exclusive_group(required=True)
    selection.add_argument("--game", choices=["StarRelay", "OniTaiji"])
    selection.add_argument("--projects", nargs="+")
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--scanner", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--backend", choices=["GL", "VK"], required=True)
    args = parser.parse_args()
    package(Path(__file__).resolve().parents[2], args.projects or [f"Game/{args.game}"], args.binary, args.scanner,
            args.output.absolute(), args.backend)
