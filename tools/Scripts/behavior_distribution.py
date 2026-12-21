"""Resolve a single game's behavior assets without executing or copying Lua."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

from behavior_inventory import inventory


# Match LuaEngine::Require. Keep expressions unresolved
# rather than guessing an asset from a partial string or executing the project.
UTILITIES = Path("ToyKit/Assets/Scripts/Utilities")
UTILITY_PREFIX = "ToyKit.Utilities."
TOKEN = re.compile(r"""
    (?P<long>(?:--)?\[(?P<eq>=*)\[.*?(?:\](?P=eq)\]|\Z))
    |(?P<comment>--[^\n]*)
    |(?P<quoted>"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')
    |(?P<word>[A-Za-z_][A-Za-z_0-9]*)|(?P<space>\s+)|\.\.|.
""", re.VERBOSE | re.DOTALL)


def imports(text):
    tokens = []
    line = 1
    for match in TOKEN.finditer(text):
        token = match.group()
        if match.lastgroup != "space" and not token.startswith("--"):
            tokens.append((token, line))
        line += token.count("\n")
    tokens.extend([("", 0)] * 3)
    for i, (token, line) in enumerate(tokens):
        if token != "require" or tokens[i - 1][0] in (".", ":"):
            continue
        parens = tokens[i + 1][0] == "("
        j = i + 1 + int(parens)
        arg = tokens[j][0]
        name = None
        if not parens or tokens[j + 1][0] == ")":
            if arg.startswith(("'", '"')) and "\\" not in arg:
                name = arg[1:-1]
            elif arg.startswith("["):
                long = re.fullmatch(r"\[(=*)\[\n?(.*?)\]\1\]", arg, re.DOTALL)
                if long:
                    name = long[2]
        yield line, name


def resolve(root, report):
    """キャラクターから参照される定義と Lua の依存先を集め、配布に必要なファイルを求める。"""
    files = {c["file"] for c in report["characters"] if c["file"] is not None}
    scripts = set()

    def include(entry):
        if entry["declaration"] is not None:
            files.add(entry["declaration"])
        scripts.add(entry["script"])

    for graph in report["graphs"]:
        if "override" in graph:
            files.add(graph["override"])
        if graph["graph"] is not None:
            files.add(graph["graph"])
        for state in graph["states"]:
            if state["implementation"] == "Lua":
                include(state)
    for entry in report["registeredOutsideAssignedGraphs"]:
        include(entry)

    edges, errors = [], []
    visiting, done = set(), set()

    def visit(script):
        if script in done:
            return
        visiting.add(script)
        files.add(script)
        for line, name in imports((root / script).read_text(encoding="utf-8")):
            edge = dict(script=script, line=line, module=name)
            if name is None:
                errors.append(dict(edge, code="dynamic-require"))
                continue
            utility = name.startswith(UTILITY_PREFIX)
            leaf = name.removeprefix(UTILITY_PREFIX)
            if not re.fullmatch("[a-zA-Z0-9_]{1,128}", leaf) or (Path(script).parent == UTILITIES and not utility):
                errors.append(dict(edge, code="invalid-module"))
                continue
            folder = UTILITIES if utility else Path(script).parent
            target = folder / (leaf + ".lua")
            edge["target"] = target.as_posix()
            path = root / target
            if any((root / part).is_symlink() for part in target.parents):
                errors.append(dict(edge, code="unexpected-link"))
            elif path.is_symlink() or not path.is_file() or path.name not in {p.name for p in path.parent.iterdir()}:
                errors.append(dict(edge, code="missing-module"))
            elif edge["target"] in visiting:
                errors.append(dict(edge, code="circular-require"))
            else:
                edges.append(edge)
                visit(edge["target"])
        visiting.remove(script)
        done.add(script)

    for script in sorted(scripts):
        visit(script)
    return files, edges, errors


def manifest(root, game, scanner):
    report = inventory(root, game, scanner)
    files, edges, errors = resolve(root, report)
    diagnostics = report["diagnostics"] + [dict(e, severity="error") for e in errors]
    return {"version": 1, "game": game, "scope": "behavior-assets",
            "files": {p: hashlib.sha256((root / p).read_bytes()).hexdigest() for p in sorted(files)},
            "modules": edges, "diagnostics": diagnostics,
            "excludedScripts": sorted(set(report["scriptsWithoutDeclaration"]) - files)}


def verify(package, expected):
    """Compare only behavior directories, including those belonging to other games."""
    actual = {}
    issues = []
    # Ignore unrelated resources, but never follow a link into a managed directory.
    def collect(folder, patterns):
        if folder.is_symlink():
            issues.append(dict(code="unexpected-link", file=folder.relative_to(package).as_posix()))
            return
        if not folder.is_dir():
            return
        for path in sorted(folder.iterdir()):
            if patterns:
                matches = [p[1:] for p in patterns if p[0] in (path.name, "*")]
                if matches:
                    collect(path, [] if () in matches else matches)
            elif path.is_symlink() or path.is_dir():
                collect(path, [])
            elif path.is_file():
                key = path.relative_to(package).as_posix()
                actual[key] = hashlib.sha256(path.read_bytes()).hexdigest()

    collect(package, [("ToyKit", "Assets", "Behaviors"), UTILITIES.parts, ("Game", "*", "KitGear", "Scripts", "Behaviors"),
                      ("Game", "*", "Scripts", "Behaviors"),
                      *(("Game", "*", "KitGear", name)
                        for name in ("Characters", "StateGraphs", "BehaviorOverrides", "Generated"))])
    for key in sorted(expected.keys() | actual.keys()):
        if key not in actual:
            issues.append(dict(code="missing-file", file=key))
        elif key not in expected:
            issues.append(dict(code="unexpected-file", file=key))
        elif expected[key] != actual[key]:
            issues.append(dict(code="stale-file", file=key))
    return [dict(issue, severity="error") for issue in issues]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", required=True, choices=["OniTaiji", "StarRelay"])
    parser.add_argument("--scanner", required=True, type=Path)
    parser.add_argument("--package", type=Path, help="Verify a single-game distribution directory")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    try:
        data = manifest(root, args.game, args.scanner)
    except (ValueError, OSError, KeyError) as exc:
        data = {"version": 1, "game": args.game, "scope": "behavior-assets", "files": {},
                "diagnostics": [dict(code="invalid-source", severity="error", message=str(exc))]}
    if args.package and data["files"]:
        data["diagnostics"].extend(verify(args.package, data["files"]))
    data["complete"] = not any(d["severity"] == "error" for d in data["diagnostics"])
    text = json.dumps(data, ensure_ascii=False, indent=2)
    if args.output:
        args.output.write_text(text + "\n", encoding="utf-8")
    else:
        print(text)
    for issue in data["diagnostics"]:
        print(json.dumps(issue, ensure_ascii=False), file=sys.stderr)
    return 0 if data["complete"] else 1


if __name__ == "__main__":
    sys.exit(main())
