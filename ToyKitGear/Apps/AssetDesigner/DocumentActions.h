#pragma once

#include "GearUI/Text.h"
#include <imgui.h>
#include <exception>
#include <functional>
#include <string>
#include <utility>

namespace studio::assets
{
class DocumentActions
{
public:
    const std::string& Status() const { return mStatus; }
    bool Failed() const { return mFailed; }

    void Message(std::string message = {}, bool error = false)
    {
        mStatus = std::move(message);
        mFailed = error;
    }

    template<class F>
    void Try(F fn)
    {
        try
        {
            fn();
        }
        catch (const std::exception& e)
        {
            Message(e.what(), true);
        }
    }

    void Change(bool dirty, std::function<void()> action)
    {
        if (dirty)
        {
            mPending = std::move(action);
        }
        else
        {
            Try(std::move(action));
        }
    }

    void DrawConfirmation()
    {
        using toy::kit::gear::Label;
        using toy::kit::gear::Tr;
        if (mPending && !ImGui::IsPopupOpen(Label("Unsaved changes")))
        {
            ImGui::OpenPopup(Label("Unsaved changes"));
        }
        if (ImGui::BeginPopupModal(Label("Unsaved changes"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted(Tr("Discard unsaved edits?"));
            if (ImGui::Button(Label("Discard")))
            {
                ImGui::CloseCurrentPopup();
                Try(std::exchange(mPending, {}));
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Cancel")))
            {
                mPending = {};
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

private:
    std::string mStatus;
    bool mFailed{};
    std::function<void()> mPending;
};
}
