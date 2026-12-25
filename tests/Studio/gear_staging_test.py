"""Exercise the same staging script used by CMake and the native Xcode build."""
import subprocess
import sys
import tempfile
from pathlib import Path

script = Path(__file__).resolve().parents[2] / "cmake/StageGear.cmake"
with tempfile.TemporaryDirectory(prefix="Gear 配置 ") as temp:
    root = Path(temp) / "source"
    dest = Path(temp) / "Products/Debug"
    (root / "Game").mkdir(parents=True)
    name = "AssetBrowser"
    image = name
    if sys.platform == "darwin":
        image += ".app/Contents/MacOS/" + name
    elif sys.platform == "win32":
        image += ".exe"
    binary = root / "Tools" / image
    binary.parent.mkdir(parents=True)
    binary.write_bytes(b"first")
    binary.chmod(0o755)
    copy = dest / image
    blocked = dest / f".gear-{name}.unavailable"

    def stage():
        subprocess.run([sys.argv[1], f"-DROOT={root}", f"-DDEST={dest}", "-P", script], check=True)

    stage()
    assert (dest / "ToyProjectRoot.txt").read_text() == str(root)
    assert not (dest / "Game").exists()
    assert (dest / ".gear-AssetDesigner.unavailable").exists()
    assert copy.read_bytes() == b"first" and not blocked.exists()
    stamp = copy.stat().st_mtime_ns
    stage()
    assert copy.stat().st_mtime_ns == stamp
    binary.write_bytes(b"other")
    stage()
    assert copy.read_bytes() == b"other"
    binary.unlink()
    stage()
    assert blocked.exists() and copy.read_bytes() == b"other"
    binary.parent.mkdir(parents=True, exist_ok=True)
    binary.write_bytes(b"again")
    stage()
    assert not blocked.exists() and copy.read_bytes() == b"again"
