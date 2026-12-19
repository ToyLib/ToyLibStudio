#include "ToyLib.h"
#include "ToyKit.h"
#include "TestSupport.h"
#include "CharacterDesigner/RuntimePreview.h"
#include "CharacterDesigner/BehaviorDesigner.h"
#include <chrono>

void CheckDesignerRuntime(toy::Application& app)
{
    using namespace character_designer;
    namespace fs = std::filesystem;
    auto dir = fs::temp_directory_path() / ("ToyPreview-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(dir));
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); } } cleanup{dir};
    fs::copy("Game/StarRelay", dir / "StarRelay", fs::copy_options::recursive);
    Project game{dir / "StarRelay"};
    BehaviorIndex index;
    index.Refresh(game);
    CHECK(index.issues.empty());
    auto master = index.characters.at("Master");
    const auto toby = index.characters.at("Toby");
    const auto d = index.definitions.at("Receptionist");
    const auto assets = game.game / "Assets";
    const std::string file = "Scripts/Welcome.lua";
    auto original = ReadScript(assets, file);
    {
        RuntimePreview preview(app, game, master, d, toby, Vector3(8,0,0));
        preview.SetPaused(true);
        preview.MoveTarget(Vector3(2,0,0));
        preview.Update(.1f);
        CHECK(preview.Machine().Current() == "Waiting" && preview.Machine().Elapsed() == 0);
        preview.Request(rt::Operation::Push, "Greeting");
        preview.Step();
        preview.Update(.1f);
        CHECK(preview.Machine().ReturnTo() == "Waiting");
        CHECK(preview.Machine().Elapsed() == toy::SimulationStepSeconds);
        CHECK(preview.Body().GetForward().x > .99f);
        CHECK(!preview.Reload());
        preview.Request(rt::Operation::Pop, "");
        preview.Step();
        preview.Update(.1f);
        CHECK(preview.Machine().Current() == "Waiting");
        preview.SetPaused(false);
        preview.Update(.016f);
        CHECK(preview.lastAction.find("FaceTarget") != std::string::npos);
        const std::string broken = "return require('Missing13')";
        SaveScript(assets, file, broken, &original);
        CHECK(!preview.Reload());
        preview.MoveTarget(Vector3(-2,0,0));
        preview.Update(.016f);
        CHECK(preview.Body().GetForward().x < -.99f);
        const std::string fixed = "function onWelcome(self) self.game:watchCourier(0.1) end";
        SaveScript(assets, file, fixed, &broken);
        CHECK(preview.Reload());
        preview.Update(.2f);
        preview.MoveTarget(Vector3(2,0,0));
        preview.Update(.016f);
        CHECK(preview.Body().GetForward().x < -.99f);
        preview.SetTargetPresent(false);
        preview.Update(.016f);
        CHECK(preview.Machine().Current() == "Waiting");

        auto* old = ImGui::GetCurrentContext();
        auto* ui = ImGui::CreateContext();
        ImGui::SetCurrentContext(ui);
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {900, 1100};
        unsigned char* pixels;
        int w, h;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
        BehaviorDesigner designer;
        designer.Open(d);
        bool visible = true, top = true, requested = false;
        for (int frame = 0; frame < 4; ++frame)
        {
            ImGui::NewFrame();
            ImGui::SetNextWindowSize({800,1000});
            ImGui::Begin("Behavior Designer");
            designer.Draw(game, index, master, visible,
                [&](const auto& c, const auto& draft) { requested = c.id == "Master" && draft.id == d.id; }, [] {});
            if (frame == 0) ImGui::ActivateItemByID(ImGui::GetID("Test draft"));
            if (frame == 2) ImGui::ActivateItemByID(ImGui::GetID("Back to Character"));
            preview.Controls(top);
            ImGui::End();
            ImGui::Render();
            CHECK(ImGui::GetDrawData()->TotalVtxCount > 0);
        }
        CHECK(requested && !visible);
        ImGui::DestroyContext(ui);
        ImGui::SetCurrentContext(old);
    }
    // Restart from disk, then run the exact same definition through gameplay.
    index.Refresh(game);
    auto registry = rt::CharacterRegistry::ForProject(game.game, master);
    toy::kit::Character target(&app, toy::kit::character::MakeNPCDesc(master));
    target.SetPosition(Vector3(2,0,0));
    rt::CharacterRuntime actor(&app, master, {}, &target, registry, &index.definitions.at("Receptionist"));
    actor.Update(.2f);
    CHECK(actor.GetBody().GetForward().x > .99f);
    target.SetPosition(Vector3(-2,0,0));
    actor.Update(.016f);
    CHECK(actor.GetBody().GetForward().x > .99f);
    CHECK(!rt::CharacterRegistry::ForProject(dir / "Other", master).behaviors.contains("StarRelay.Welcome"));
}
