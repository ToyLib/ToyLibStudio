"""Refresh header inventories from the checkout, without a build directory."""
from pathlib import Path
import argparse
import re

ROOT = Path(__file__).resolve().parents[2]


def inventory(library):
    base = ROOT / library / "include"
    umbrella = base / ("ToyGen/ToyGen.h" if library == "ToyGen" else library + ".h")
    includes = set(re.findall(r'^\s*#include\s+"([^"]+)"', umbrella.read_text(encoding="utf8"), re.M))
    rows = ["# " + library + " 宣言索引", "", "[機能別の説明](README.md)", "",
            "`tools/Scripts/manual_index.py` で更新します。型名はファイル内の宣言を探す手掛かりです。自由関数やメンバー、条件付き宣言の詳細はヘッダーを開いてください。",
            "統合は入口、直接はその include 先、個別はその他のヘッダーです。内部用の型も含みます。", ""]
    group = None
    headers = {p.relative_to(base): p for p in base.rglob("*.h")}
    if library == "ToyKit":
        gear = ROOT / "ToyKitGear/include"
        headers.update({p.relative_to(gear): p for p in gear.rglob("*.h")})
        headers[Path("Launcher/Launcher.h")] = ROOT / "Studio/Launcher/Launcher.h"
    for relative, path in sorted(headers.items()):
        key = relative.as_posix()
        folder = key.split("/")[0] if "/" in key else library
        if group != folder:
            group = folder
            rows += ["## " + folder, "", "| 宣言元 | 型名の手掛かり | 読み込み |", "|---|---|---|"]
        source = re.sub(r'/\*.*?\*/|//[^\n]*', '', path.read_text(encoding="utf8"), flags=re.S)
        names = re.findall(r'^(?:class|struct|enum(?: class)?|using)\s+(\w+)\b(?![ \t]*;)', source, re.M)
        names = ", ".join("`" + name + "`" for name in dict.fromkeys(names) if name != "namespace")
        access = "統合" if path == umbrella else "直接" if key in includes else "個別"
        rows.append(f"| [`{key}`](../../../{path.relative_to(ROOT).as_posix()}) | {names or '—'} | {access} |")
    return "\n".join(rows).replace("\n## ", "\n\n## ") + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("libraries", nargs="*", default=["ToyLib", "ToyKit", "ToyGen"])
    args = parser.parse_args()
    for library in args.libraries:
        if library not in ("ToyLib", "ToyKit", "ToyGen"):
            parser.error("unknown library")
        page = ROOT / "doc/reference" / library.lower() / "headers.md"
        data = inventory(library)
        if args.check:
            if not page.exists() or page.read_text(encoding="utf8") != data:
                raise SystemExit(f"Run tools/Scripts/manual_index.py to refresh {page}")
        else:
            page.write_text(data, encoding="utf8")
