"""First Light VK reference capture. Run in a Release CMake Makefiles build directory."""
import hashlib
from pathlib import Path
import subprocess
from VulkanCapture import commands, compilefile, compile_source, capture, link_capture

frames = [96, 176, 180, 184, 186, 188, 192]
capture(frames)
code='''    static int n=0;
    ++n;
    if(n>1 && !GetRenderer()->GetDrawCallCount())
        SDL_Log("First Light update %d had no draws", n-1);
    if(n==96 || n==176 || n>=180) SDL_Log("First Light update %d, seed %u", n, seed);
    autoOrbit=false;
    unsigned steps=n<=176?5:0;
    if(n==179) setMode(false,false);
    if(n==181) setMode(true,true);
    if(n==183) {arms=false;dirty=true;}
    if(n==185) screen->SetLayer(toy::VisualLayer::Background2D);
    if(n==187) GetRenderer()->SetPostEffect({{toy::PostEffectType::Grayscale,1.f}});
    if(n==189) GetRenderer()->SetPostEffect({{toy::PostEffectType::Grayscale,1.f},{toy::PostEffectType::Sepia,1.f}});
    if(n==194) { SDL_Event e{};e.type=SDL_EVENT_QUIT;SDL_PushEvent(&e); }
'''
compilefile('FirstLight/FirstLight.cpp','PushGame',[
    ('void Game::ProcessInput(const toy::InputState& input)\n{',
     'void Game::ProcessInput(const toy::InputState& input)\n{\n    return; // Fixed camera and seed.'),
    ('    const unsigned steps=paused ? 0 : stepper.Advance(deltaTime*Rates[speed]);',code)])

main = next(x for x in commands if x["file"].endswith("/RegisterGame.cpp"))
compile_source(main, "PushMain", r"""#include "KitStudio/StudioPaths.h"
#include "FirstLight/Entry.h"
#include "Render/RenderBackendState.h"
int main(int argc,char** argv){
 toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
 game_entry::FirstLight::Application app; toy::kit::StudioPaths::Mount(*app.GetAssetManager(), "Game/FirstLight");
 if(!app.Initialize())return 1;
 auto timer=SDL_AddTimer(30000,[](void*,SDL_TimerID,Uint32)->Uint32{
 SDL_Event e{};e.type=SDL_EVENT_QUIT;SDL_PushEvent(&e);return 0;},nullptr);
 if(timer) app.RunLoop();
 app.Shutdown();
 return timer?0:2;
}
""")
link_capture()
for frame in frames:
    Path(f"Push{frame}.raw").unlink(missing_ok=True)
subprocess.run(["./PushCapture", "VK"], check=True, timeout=60)
refs = Path(__file__).resolve().parents[2] / "doc/development/roadmap/push-baseline"
failed = []
for frame in frames:
    raw = Path(f"Push{frame}.raw").read_bytes()
    ref = refs / f"{184 if frame == 186 else frame}.png"
    expected = subprocess.check_output(["ffmpeg", "-loglevel", "error", "-i", str(ref),
                                        "-pix_fmt", "bgra", "-f", "rawvideo", "-"])
    print(frame, hashlib.sha256(raw).hexdigest())
    if raw != expected:
        failed.append(frame)
if failed:
    raise SystemExit(f"Frames different from M4 Pro baseline: {failed}")
