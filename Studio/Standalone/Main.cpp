#include "Common/ToolRequest.h"
#include TOOL_HEADER
#include "GearUI/ImGuiSystem.h"
#include "Render/RenderBackendState.h"
#include "Utils/JsonHelper.h"
#include <SDL3/SDL.h>
#include <iostream>

int main(int argc, char** argv) try
{
    auto request = studio::ToolRequest::Parse({argv + 1, size_t(argc - 1)}, std::filesystem::path(u8"" TOOL_ROOT));
    nlohmann::json settings;
    std::string backend;
    if (JsonHelper::LoadWithUserOverride("ToyLib/Settings/Application_Settings.json",
            "Game/Settings/System/Application_Settings.json", settings, false))
        JsonHelper::GetString(settings, "renderer_backend", backend);
    toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(backend));
    game_entry::TOOL_ENTRY::Application app(std::move(request));
    toy::kit::gear::ImGuiSystem::Attach(app);
    if (!app.Initialize()) return 2;
    app.RunLoop();
    app.Shutdown();
    return 0;
}
catch (const std::exception& e)
{
    std::cerr << e.what() << '\n';
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ToyKit Gear", e.what(), nullptr);
    return 1;
}
