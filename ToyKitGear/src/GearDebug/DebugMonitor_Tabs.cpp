#include "GearDebug/DebugMonitor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "KitWorld/Particle/ParticleEffectDesc.h"
#include "Engine/Core/ActorManager.h"
#include "Physics/PhysWorld.h"
#include "UI/UIStack.h"
#include "Audio/AudioSystem.h"
#include "Input/InputSystem.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>
#if __has_include(<cxxabi.h>)
#include <cxxabi.h>
#endif
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace toy::kit::gear {

static void DrawCount(const char* label, unsigned long long value)
{
    ImGui::TextUnformatted(label);
    ImGui::SameLine(ImGui::GetFontSize() * 10.5f);
    ImGui::Text("%9llu", value);
}

void DebugMonitor::DrawMainTab()
{
    DrawCount(Tr("Actors"), mSnapshot.ActorCount);
    DrawCount(Tr("Colliders"), mSnapshot.ColliderCount);
    ImGui::SeparatorText(Tr("Render settings"));
    DrawRendererSettings();
}

void DebugMonitor::DrawProfiler()
{
    ImGui::TextWrapped("%s  %s", mBackendName.c_str(), mDeviceName.c_str());
    const auto timing = [](const char* label, float ms) {
        ImGui::TextUnformatted(label);
        ImGui::SameLine(ImGui::GetFontSize() * 10.5f);
        ImGui::Text("%9.3f ms", ms);
    };
    DrawFPSHistory();
    timing(Tr("Frame"), mSnapshot.DeltaTimeMs);
    timing(Tr("Update total"), mSnapshot.UpdateTotalTimeMs);
    timing(Tr("Render CPU"), mSnapshot.RenderTimeMs);
    timing(Tr("Render wait"), mSnapshot.RenderWaitTimeMs);
    timing(Tr("FPS limiter"), mSnapshot.FrameLimitTimeMs);
    timing(Tr("Developer UI"), mSnapshot.DeveloperUITimeMs);
    timing(Tr("  of which windows"), mSnapshot.AuxiliaryUITimeMs);
    DrawCount(Tr("Actors"), mSnapshot.ActorCount);
    DrawCount(Tr("Draw calls"), mSnapshot.DrawCallCount);
    if (ImGui::CollapsingHeader(Label("Update breakdown"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        timing(Tr("Game"), mSnapshot.UpdateGameTimeMs);
        timing(Tr("Physics"), mSnapshot.PhysicsTimeMs);
        timing(Tr("Actors"), mSnapshot.ActorUpdateTimeMs);
        timing(Tr("Actor finalize"), mSnapshot.ActorFinalizeTimeMs);
        timing(Tr("Sound"), mSnapshot.SoundTimeMs);
        timing(Tr("Time of day"), mSnapshot.TimeOfDayTimeMs);
        timing(Tr("Debug stats"), mSnapshot.DebugStatsTimeMs);
    }
    if (ImGui::CollapsingHeader("GPU", ImGuiTreeNodeFlags_DefaultOpen))
    {
        DrawGpuProfile();
    }
    if (!ImGui::CollapsingHeader(Label("Draw breakdown")))
    {
        return;
    }
    DrawCount(Tr("  Shadow calls"), mSnapshot.ShadowDrawCallCount);
    DrawCount(Tr("Queue items"), mSnapshot.DrawObjectCount);
    DrawCount(Tr("Captures"), mSnapshot.CaptureCount);
    DrawCount(Tr("RTT queue items"), mSnapshot.OffDrawObjectCount);
    DrawCount(Tr("RTT calls"), mSnapshot.OffDrawCallCount);
    const auto& vk = mSnapshot.vk;
    if (vk.pipelineBindCount)
    {
        DrawCount(Tr("VK pipeline binds"), vk.pipelineBindCount);
        DrawCount(Tr("VK binds skipped"), vk.pipelineBindSkips);
        DrawCount(Tr("VK descriptor binds"), vk.descriptorBindCount);
        DrawCount(Tr("VK descriptor skips"), vk.descriptorBindSkips);
        DrawCount(Tr("VK vertex binds"), vk.vertexBindCount);
        DrawCount(Tr("VK vertex skips"), vk.vertexBindSkips);
        DrawCount(Tr("VK index binds"), vk.indexBindCount);
        DrawCount(Tr("VK index skips"), vk.indexBindSkips);
        DrawCount(Tr("VK palette uploads"), vk.paletteUploads);
        DrawCount(Tr("VK palette bytes"), vk.paletteUploadBytes);
        DrawCount(Tr("VK palette hits"), vk.paletteCacheHits);
    }
}

namespace {

// 中心が原点。ゲームの上方向を画面上側に合わせる。
void DrawStick(const char* label, const Vector2& value)
{
    const float unit = ImGui::GetFontSize();
    const float w = ImGui::GetContentRegionAvail().x;
    const float radius = std::max(1.f, std::min(2.1f * unit, w * .45f));
    const auto start = ImGui::GetCursorScreenPos();
    const ImVec2 center(start.x + .5f * w, start.y + radius + 2);
    auto* draw = ImGui::GetWindowDrawList();
    const auto line = ImGui::GetColorU32(ImGuiCol_Border);
    const auto accent = ImGui::GetColorU32(ImGuiCol_CheckMark);
    draw->AddCircleFilled(center, radius, ImGui::GetColorU32(ImGuiCol_FrameBg));
    draw->AddCircle(center, radius, line);
    draw->AddLine({center.x - radius, center.y}, {center.x + radius, center.y}, line);
    draw->AddLine({center.x, center.y - radius}, {center.x, center.y + radius}, line);
    const ImVec2 point(center.x + value.x * radius, center.y - value.y * radius);
    draw->AddLine(center, point, accent, 2.f);
    draw->AddCircleFilled(point, unit * .23f, accent);
    ImGui::Dummy({w, 2 * radius + 4});
    ImGui::Text("%s %+.2f %+.2f", label, value.x, value.y);
}

void DrawTrigger(const char* label, float value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%s %.2f", label, value);
    ImGui::ProgressBar(value, {-1, 0}, text);
}

template<class Code>
void DrawDown(const char* label, const ButtonStates<Code>& buttons)
{
    std::string names;
    for (int i = 0; i < static_cast<int>(Code::Count); ++i)
    {
        const auto code = static_cast<Code>(i);
        if (!buttons.Down(code))
        {
            continue;
        }
        if (!names.empty())
        {
            names += "  ";
        }
        names += InputName(code);
    }
    ImGui::TextWrapped("%s   %s", label, names.empty() ? "-" : names.c_str());
}

} // namespace

static const std::string& DisplayType(std::type_index type)
{
    static std::unordered_map<std::type_index, std::string> names;
    auto [it, inserted] = names.try_emplace(type);
    if (inserted)
    {
        auto& name = it->second;
        name = type.name();
#if __has_include(<cxxabi.h>)
        int status = 0;
        if (char* decoded = abi::__cxa_demangle(type.name(), nullptr, nullptr, &status))
        {
            name = decoded;
            std::free(decoded);
        }
#endif
        if (name.starts_with("class "))
        {
            name.erase(0, 6);
        }
        if (name.starts_with("struct "))
        {
            name.erase(0, 7);
        }
    }
    return it->second;
}

static std::string FlagNames(uint32_t flags)
{
    static constexpr struct { uint32_t bit; const char* label; } names[] = {
        {C_PLAYER_TEAM, "Player"}, {C_ENEMY_TEAM, "Enemy"}, {C_HURTBOX, "HurtBox"},
        {C_HITBOX, "HitBox"}, {C_WALL, "Wall"}, {C_GROUND, "Ground"}, {C_FOOT, "Foot"},
        {C_CEILING, "Ceiling"}, {C_SENSOR, "Sensor"}, {C_BODY, "Body"}
    };
    std::string text;
    for (const auto& [bit, label] : names)
    {
        if (!(flags & bit))
        {
            continue;
        }
        if (!text.empty())
        {
            text += " | ";
        }
        text += Tr(label);
    }
    return text.empty() ? (flags ? Tr("Custom") : Tr("None")) : text;
}

void DebugMonitor::DrawParticleTab()
{
    // SceneEnvironment の単独 Actor も対象にする。参照はフレーム内だけで使用する。
    std::vector<ParticleComponent*> effects;
    size_t capacity = 0, bytes = 0;
    for (auto* visual : mApp.GetRenderer()->VisualComponents())
    {
        if (auto* effect = dynamic_cast<ParticleComponent*>(visual))
        {
            effects.push_back(effect);
            capacity += effect->Emitter().Settings().emission.capacity;
            bytes += effect->BufferBytes();
        }
    }
    ImGui::Text(Tr("Emitters  %zu    Capacity  %zu    Buffers  %.1f KiB"), effects.size(), capacity, bytes / 1024.);
    if (effects.empty())
    {
        return;
    }

    mParticleIndex = std::clamp(mParticleIndex, 0, int(effects.size()) - 1);
    auto label = [&](int i) {
        auto* effect = effects[i];
        return std::to_string(i + 1) + "  " + kit::ParticleModes[int(effect->Emitter().Settings().mode)]
            + "  " + effect->GetOwner()->GetActorID();
    };
    if (ImGui::BeginCombo(Label("Emitter"), label(mParticleIndex).c_str()))
    {
        for (int i = 0; i < int(effects.size()); ++i)
        {
            if (ImGui::Selectable(label(i).c_str(), i == mParticleIndex))
            {
                mParticleIndex = i;
            }
        }
        ImGui::EndCombo();
    }
    auto* effect = effects[mParticleIndex];
    const auto& emitter = effect->Emitter();
    const auto& d = emitter.Settings();
    constexpr const char* states[] = {"Stopped", "Playing", "Paused", "Draining"};
    ImGui::Text("%s    %s    %.2f s", effect->BackendName(), Tr(states[int(emitter.State())]), emitter.Elapsed());
    ImGui::Text(Tr("Capacity  %u    Buffers  %.1f KiB"), d.emission.capacity, effect->BufferBytes() / 1024.);
    ImGui::TextDisabled("%s", Tr("Capacity is the configured limit, not a live count."));
    if (d.emission.duration > 0)
    {
        ImGui::Text(Tr("Duration  %.2f s"), d.emission.duration);
    }
    else
    {
        ImGui::TextUnformatted(Tr("Duration  unlimited"));
    }
    ImGui::Text(Tr("Lifetime  %.2f s    Size  %.3f"), d.particle.lifetime, d.particle.size);
    if (d.mode != ParticleMode::SnowField)
    {
        ImGui::Text(Tr("Rate  %.2f    Ramp  %.2f s"), d.emission.rate, d.emission.ramp);
    }
    ImGui::Text(Tr("Warm start  %s    Follow camera  %s"), d.emission.warmStart ? Tr("yes") : Tr("no"),
                d.field.followCamera ? Tr("yes") : Tr("no"));
}

void DebugMonitor::DrawUITab()
{
    const auto& stack = *mApp.GetUIStack();
    const auto screens = stack.Inspect();
    const auto root = GetUIRootRect(mApp.GetRenderer());
    const auto* top = stack.GetTop();
    const auto count = std::count_if(screens.begin(), screens.end(), [](const auto& s) {
        return s.state != UIScreenState::Closing;
    });
    ImGui::Text(Tr("Stack %d   Closing %d"), int(count), int(screens.size() - count));
    ImGui::TextWrapped(Tr("Top  %s"), top ? top->GetActorID().c_str() : "-");
    ImGui::Text(Tr("Modal %s   Paused %s"), stack.HasActiveModal() ? Tr("Yes") : Tr("No"),
                stack.IsGamePaused() ? Tr("Yes") : Tr("No"));
    ImGui::Text(Tr("Input captured  %s"), stack.IsInputCaptured() ? Tr("Yes") : Tr("No"));
    ImGui::SeparatorText(Tr("Logical viewport"));
    ImGui::Text(Tr("Origin %.1f, %.1f   %.1f x %.1f"), root.pos.x, root.pos.y, root.size.x, root.size.y);
    ImGui::SeparatorText(Tr("Front to back"));
    if (!count)
    {
        ImGui::TextDisabled("%s", Tr("No active screens"));
    }
    bool closing = false;
    for (const auto& screen : screens)
    {
        if (!closing && screen.state == UIScreenState::Closing)
        {
            ImGui::SeparatorText(Tr("Closing (draw only)"));
            closing = true;
        }
        ImGui::PushID(static_cast<int>(&screen - screens.data()));
        if (ImGui::TreeNodeEx(screen.name.c_str(), ImGuiTreeNodeFlags_DefaultOpen,
                              "%d  %s%s", screen.depth, screen.name.c_str(),
                              screen.focused ? Tr("  [Focus]") : ""))
        {
            const char* state = Tr("Hidden");
            switch (screen.state)
            {
                case UIScreenState::Opening: state = Tr("Opening"); break;
                case UIScreenState::Visible: state = Tr("Visible"); break;
                case UIScreenState::Closing: state = Tr("Closing"); break;
                case UIScreenState::Hidden: break;
            }
            ImGui::ProgressBar(screen.progress, ImVec2(-1, 0), state);
            ImGui::Text(Tr("Modal %s   Pause %s"), screen.modal ? Tr("Yes") : Tr("No"),
                        screen.pausesGame ? Tr("Yes") : Tr("No"));
            const auto& rect = screen.rect;
            ImGui::Text(Tr("Pos %.1f, %.1f"), rect.pos.x, rect.pos.y);
            ImGui::Text(Tr("Size %.1f x %.1f"), rect.size.x, rect.size.y);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
}

void DebugMonitor::DrawPhysicsTab()
{
    const auto& world = *mApp.GetPhysWorld();
    const auto& stats = world.Stats();
    const auto& terrain = world.Terrain();
    const auto colliders = world.InspectColliders();
    size_t enabled = 0, triggers = 0;
    for (const auto& c : colliders)
    {
        enabled += c.enabled;
        triggers += c.trigger;
    }
    ImGui::Text(Tr("Colliders %zu   Triggers %zu"), colliders.size(), triggers);
    ImGui::Text(Tr("Enabled %zu   Disabled %zu"), enabled, colliders.size() - enabled);
    ImGui::SeparatorText(Tr("Collision / frame"));
    DrawCount(Tr("Candidate pairs"), stats.candidates);
    DrawCount(Tr("OBB tests"), stats.narrowTests);
    DrawCount(Tr("Contacts"), stats.contacts);
    DrawCount(Tr("Pushbacks"), stats.pushbacks);
    ImGui::SeparatorText(Tr("Queries / frame"));
    DrawCount(Tr("Ray / wall"), stats.rays);
    DrawCount(Tr("Sphere"), stats.spheres);
    DrawCount(Tr("Ground"), stats.ground);
    DrawCount(Tr("View##Query"), stats.views);
    ImGui::SeparatorText(Tr("Terrain"));
    ImGui::Text(Tr("Polygons %zu   Grid %d x %d"), terrain.PolygonCount(), terrain.Columns(), terrain.Rows());
    ImGui::SeparatorText(Tr("Colliders"));
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##physicsSearch", Tr("ID, actor or flags"), mPhysicsSearch, sizeof(mPhysicsSearch));
    const char* filters[] = {Tr("All"), Tr("Enabled"), Tr("Disabled"), Tr("Triggers"), Tr("Touching")};
    ImGui::Combo(Label("Show"), &mPhysicsFilter, filters, IM_ARRAYSIZE(filters));
    ImGuiTextFilter search(mPhysicsSearch);
    std::unordered_map<uint64_t, std::string> labels;
    for (const auto& c : colliders)
    {
        labels.emplace(c.id, "#" + std::to_string(c.id) + " " +
                                 (c.owner == "Unnamed Actor" ? DisplayType(c.ownerType) : c.owner));
    }

    size_t shown = 0;
    for (const auto& c : colliders)
    {
        if ((mPhysicsFilter == 1 && !c.enabled) || (mPhysicsFilter == 2 && c.enabled) ||
            (mPhysicsFilter == 3 && !c.trigger) || (mPhysicsFilter == 4 && c.contacts.empty()))
        {
            continue;
        }
        const auto& label = labels.at(c.id);
        const auto flags = FlagNames(c.flags);
        if (search.IsActive() && !search.PassFilter((label + " " + DisplayType(c.ownerType) + " " + flags).c_str()))
        {
            continue;
        }
        ++shown;
        if (ImGui::TreeNode(label.c_str(), "%s%s%s (%zu)", label.c_str(),
                            c.enabled ? "" : Tr(" [off]"), c.trigger ? " [T]" : "", c.contacts.size()))
        {
            ImGui::TextWrapped(Tr("Owner  %s"), DisplayType(c.ownerType).c_str());
            ImGui::TextWrapped("%s  (0x%08X)", flags.c_str(), static_cast<unsigned>(c.flags));
            for (auto id : c.contacts)
            {
                if (auto it = labels.find(id); it != labels.end())
                {
                    ImGui::TextWrapped(Tr("Contact  %s"), it->second.c_str());
                }
            }
            ImGui::TreePop();
        }
    }
    if (!shown)
    {
        ImGui::TextDisabled("%s", Tr("No matching colliders"));
    }
}

void DebugMonitor::DrawActorsTab()
{
    const auto actors = mApp.GetActorManager()->Inspect();
    const char* filters[] = {Tr("All"), Tr("Active"), Tr("Paused"), Tr("Dead"), Tr("Pending")};
    int counts[5]{};
    size_t total = 0;
    for (const auto& actor : actors)
    {
        ++counts[1 + static_cast<int>(actor.state)];
        if (actor.pending)
        {
            ++counts[4];
        }
        total += actor.components.size();
    }
    ImGui::Text(Tr("Actors %zu   Components %zu"), actors.size(), total);
    ImGui::TextWrapped(Tr("Active %d   Paused %d   Dead %d   Pending %d"),
                       counts[1], counts[2], counts[3], counts[4]);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##search", Tr("ID, actor or component"), mActorSearch, sizeof(mActorSearch));
    ImGui::Combo(Label("State"), &mActorFilter, filters, IM_ARRAYSIZE(filters));
    ImGuiTextFilter search(mActorSearch);
    int shown = 0;
    for (const auto& actor : actors)
    {
        const int state = 1 + static_cast<int>(actor.state);
        if (mActorFilter == 4 ? !actor.pending : mActorFilter && mActorFilter != state)
        {
            continue;
        }
        const auto& type = DisplayType(actor.type);
        if (search.IsActive())
        {
            std::string text = actor.id + " " + type;
            for (const auto& component : actor.components)
            {
                text += " " + DisplayType(component.type);
            }
            if (!search.PassFilter(text.c_str()))
            {
                continue;
            }
        }
        ++shown;
        ImGui::PushID(static_cast<int>(&actor - actors.data()));
        const auto& label = actor.id == "Unnamed Actor" ? type : actor.id;
        if (ImGui::TreeNode(label.c_str(), "%s (%zu)  %s%s", label.c_str(), actor.components.size(),
                            filters[state], actor.pending ? Tr(" / Pending") : ""))
        {
            ImGui::TextWrapped("%s", type.c_str());
            const auto& p = actor.position;
            const auto& q = actor.rotation;
            ImGui::Text(Tr("Pos %.2f %.2f %.2f"), p.x, p.y, p.z);
            ImGui::TextWrapped(Tr("Rot %.2f %.2f %.2f %.2f"), q.x, q.y, q.z, q.w);
            ImGui::Text(Tr("Scale %.2f"), actor.scale);
            for (const auto& component : actor.components)
            {
                ImGui::TextWrapped("%d  %s%s", component.order, DisplayType(component.type).c_str(),
                                   component.tickEnabled ? "" : Tr(" (tick off)"));
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    if (!shown)
    {
        ImGui::TextDisabled("%s", Tr("No matching actors"));
    }
}

void DebugMonitor::DrawInputTab()
{
    const auto& system = *mApp.GetInputSystem();
    const auto& input = system.State();
    const auto& capture = system.Capture();
    const auto& mouse = input.Mouse;
    const auto& pad = input.Gamepad;
    const char* target = capture.auxiliary ? Tr("Tool window") : capture.modal ? Tr("Modal UI")
                       : capture.text ? Tr("Text input") : capture.keyboard || capture.mouse ? "ImGui" : Tr("Gameplay");
    ImGui::Text(Tr("Focus   %s"), target);
    ImGui::TextDisabled(Tr("Modal %s   Text %s"), capture.modal ? Tr("on") : Tr("off"), capture.text ? Tr("on") : Tr("off"));
    if (capture.keyboard)
    {
        ImGui::TextDisabled("%s", Tr("Keyboard   Captured"));
    }
    else
    {
        DrawDown(Tr("Keyboard"), input.Keyboard);
    }

    ImGui::SeparatorText(Tr("Mouse"));
    if (capture.mouse)
    {
        ImGui::TextDisabled("%s", Tr("Captured"));
    }
    else
    {
        ImGui::Text(Tr("Position %5.0f %5.0f"), mouse.Position().x, mouse.Position().y);
        ImGui::Text(Tr("Delta    %5.1f %5.1f"), mouse.Delta().x, mouse.Delta().y);
        ImGui::Text(Tr("Wheel    %5.1f %5.1f"), mouse.Wheel().x, mouse.Wheel().y);
        DrawDown(Tr("Buttons"), mouse);
    }

    ImGui::SeparatorText(Tr("Gamepad"));
    if (!pad.IsConnected())
    {
        ImGui::TextDisabled("%s", Tr("Disconnected"));
    }
    else
    {
        ImGui::TextWrapped("%s", pad.Name().empty() ? Tr("Connected") : pad.Name().c_str());
        if (ImGui::BeginTable("##sticks", 2, ImGuiTableFlags_SizingStretchSame))
        {
            ImGui::TableNextColumn();
            DrawStick("L", pad.LeftStick());
            DrawTrigger("LT", pad.LeftTrigger());
            ImGui::TableNextColumn();
            DrawStick("R", pad.RightStick());
            DrawTrigger("RT", pad.RightTrigger());
            ImGui::EndTable();
        }
        DrawDown(Tr("Buttons"), pad);
    }

    ImGui::SeparatorText(Tr("Logical buttons"));
    if (ImGui::BeginTable("##bindings", 3, ImGuiTableFlags_RowBg))
    {
        ImGui::TableSetupColumn(Tr("Button"));
        ImGui::TableSetupColumn(Tr("State"));
        ImGui::TableSetupColumn(Tr("Binding"));
        ImGui::TableHeadersRow();
        for (int i = 0; i < static_cast<int>(Button::Count); ++i)
        {
            const auto button = static_cast<Button>(i);
            const auto state = input.State(button);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(InputName(button));
            ImGui::TableNextColumn();
            if (state == ButtonState::Idle)
            {
                ImGui::TextDisabled("-");
            }
            else
            {
                ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_CheckMark), "%s",
                                   state == ButtonState::Pressed ? Tr("Pressed") : state == ButtonState::Held ? Tr("Held")
                                                                                                          : Tr("Released"));
            }
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", system.ButtonLabel(button).c_str());
        }
        ImGui::EndTable();
    }
}

void DebugMonitor::DrawAudioTab()
{
    const auto stats = mApp.GetAudioSystem()->GetStats();
    ImGui::Text(Tr("OpenAL   %s"), stats.ready ? Tr("Ready") : Tr("Unavailable"));
    ImGui::Text(Tr("Master   %.0f%%"), stats.masterVolume * 100.f);
    ImGui::Text(Tr("BGM      %.0f%%   %s"), stats.musicVolume * 100.f, stats.musicEnabled ? Tr("On") : Tr("Off"));
    ImGui::Separator();
    const auto track = [](const char* label, const AudioStats::Track& slot) {
        const char* state = slot.playing ? Tr("Playing") : slot.paused ? Tr("Paused") : Tr("Idle");
        ImGui::Text("%s   %s", label, state);
        if (!slot.file.empty())
        {
            ImGui::TextWrapped("%s", slot.file.c_str());
        }
    };
    track(Tr("Scene"), stats.scene);
    track(Tr("Override"), stats.overrideTrack);
    track(Tr("Preview##track"), stats.preview);
    ImGui::Separator();
    ImGui::Text(Tr("New effects   %s"), stats.effectsEnabled ? Tr("On") : Tr("Off"));
    DrawCount(Tr("One-shot"), stats.oneShots);
    DrawCount(Tr("Component"), stats.components);
    DrawCount(Tr("Playing sources"), stats.oneShots + stats.components +
              stats.scene.playing + stats.overrideTrack.playing + stats.preview.playing);
}

void DebugMonitor::DrawAssetsTab()
{
    // 選択中だけ他の統計と同じ間隔で集計し、毎フレームの全件走査を避ける。
    if (!mAssetSnapshot)
    {
        mAssetSnapshot = mApp.GetAssetManager()->GetStats();
    }
    const auto& assets = *mAssetSnapshot;
    DrawCount(Tr("Textures"), assets.textures);
    DrawCount(Tr("Meshes"), assets.meshes);
    DrawCount(Tr("Sound effects"), assets.soundEffects);
    DrawCount(Tr("Music"), assets.music);
    DrawCount(Tr("Fonts"), assets.fonts);
    DrawCount(Tr("Cache only"), assets.unused);
    ImGui::Separator();
    DrawCount(Tr("Cache hits"), assets.hits);
    DrawCount(Tr("Cache misses"), assets.misses);
    DrawCount(Tr("Load failures"), assets.failures);
}

} // namespace toy::kit::gear
