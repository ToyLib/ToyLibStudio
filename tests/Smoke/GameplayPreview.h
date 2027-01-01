#pragma once

#include "TestSupport.h"
#include <imgui.h>

namespace gameplay
{
void DrawPreview(auto draw)
{
    auto* previous = ImGui::GetCurrentContext();
    auto* ui = ImGui::CreateContext();
    ImGui::SetCurrentContext(ui);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {800, 900};
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    ImGui::NewFrame();
    ImGui::SetNextWindowSize({640, 800});
    ImGui::Begin("Character preview");
    draw();
    ImGui::End();
    ImGui::Render();
    CHECK(ImGui::GetDrawData()->TotalVtxCount > 0);
    ImGui::DestroyContext(ui);
    ImGui::SetCurrentContext(previous);
}
}
