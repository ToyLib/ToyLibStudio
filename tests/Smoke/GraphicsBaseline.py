"""Run in a Release CMake Makefiles build directory after building GameplaySmoke."""
import hashlib
from pathlib import Path
import statistics
import subprocess
from VulkanCapture import commands, compilefile, compile_source, capture, link_capture

# Apple M4 Pro, KosmicKrisp 26.3.2, 1280x720 BGRA8
expected = {
    48: "0a7ec8c290c2eb8a5f3d97643d6430e609adeeeefb33ca9c6e15f9dcdf6ce259",
    98: "dcc1c6dea0e300d5875964f4a10dd36372bdd08a77d34d975fae57d754522743",
    104: "22631c2687d455e4e220170d672cc22ae15f59d06daa271617a7273d44e5310c",
}
frames = list(expected)
capture(frames)
compilefile("Application.cpp", "FixedStep", [
    ("float deltaTime = frameSeconds;", "float deltaTime = 1.f / 60.f;")])
# The water surface normally samples SDL wall time independently of deltaTime.
compilefile("RenderSurfaceComponent.cpp", "FixedSurface", [
    ("sp.time = app->GetTimeSeconds();", "sp.time = 1.f;")])
compilefile("VKRenderer_Draw.cpp", "TimedDraw", [
    ('#include <cstring>', '#include <cstring>\n#include <chrono>'),
    ('    DrawBucket_UI(mFrameQueue.buckets.ui);', r'''
    static int number = 0;
    auto begin = std::chrono::steady_clock::now();
    DrawBucket_UI(mFrameQueue.buckets.ui);
    auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now() - begin).count();
    fprintf(stderr, "ui %d %lld %u %u\n", ++number, (long long)ns, GetDrawCallCount(), GetRTTDrawCallCount());'''),
    ('    const auto pipeline = VKPipelineResolver::Resolve(mPipelines, it, pass);',
     '''    const auto pipeline = VKPipelineResolver::Resolve(mPipelines, it, pass);
    static int probes = 0;
    if (++probes <= 1200 && pipeline.pipe) fprintf(stderr, "pipe %s\\n", pipeline.name);''')])
main = next(x for x in commands if x["file"].endswith("/GameplaySmoke.cpp"))
compile_source(main, "PushMain", Path(__file__).with_suffix(".cpp").read_text())
link_capture("GameplaySmoke", "OniTaijiProject")
for f in frames:
    Path(f"Push{f}.raw").unlink(missing_ok=True)
with open("graphics.log", "w") as log:
    subprocess.run(["./PushCapture"], stderr=log, check=True, timeout=90)
lines = Path("graphics.log").read_text().splitlines()
pipelines = {l.split()[1] for l in lines if l.startswith("pipe ")}
required = {"Mesh", "Ocean", "Particle", "RenderSurface", "ShadowMesh", "ShadowSkinned",
            "SkinnedMesh", "SkinnedMesh_Alpha", "Sprite", "UnlitQuad", "UnlitQuad_Add", "UnlitQuad_Mask"}
if required - pipelines:
    raise SystemExit(f"Missing pipelines: {required - pipelines}")
if any("Validation Error" in l or "SYNC-HAZARD" in l for l in lines):
    raise SystemExit("Check validation errors in graphics.log")
samples = [list(map(int,l.split()[1:])) for l in lines if l.startswith("ui ")]
for start in [11, 61]:
    values = sorted(ns for n,ns,*_ in samples if start <= n < start+40)
    if len(values) != 40:
        raise SystemExit("Missing UI samples")
    print(start, statistics.median(values), values[37])
counts = {n: (draws, rtt) for n, _, draws, rtt in samples}
for n, draws in [(48, 394), (98, 391), (104, 284)]:
    if counts.get(n) != (draws, 7):
        raise SystemExit(f"Unexpected draw counts at {n}: {counts.get(n)}")
for f in frames:
    data = Path(f"Push{f}.raw").read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    print(f, digest)
    if digest != expected[f]:
        raise SystemExit(f"Frame {f} differs from the M4 Pro reference")
