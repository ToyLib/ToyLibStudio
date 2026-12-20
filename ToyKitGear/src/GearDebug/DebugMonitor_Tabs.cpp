#include "GearDebug/DebugMonitor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "KitParticle/ParticleDefinition.h"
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

namespace toy::kit::gear {

static void DrawCount(const char* label, unsigned long long value)
{
    ImGui::TextUnformatted(label);
    ImGui::SameLine(170);
    ImGui::Text("%9llu", value);
}

void DebugMonitor::DrawMainTab()
{
    DrawCount("Actors", mSnapshot.ActorCount);
    DrawCount("Colliders", mSnapshot.ColliderCount);
    ImGui::SeparatorText("Render settings");
    DrawRendererSettings();
}

void DebugMonitor::DrawProfiler()
{
    ImGui::TextWrapped("%s  %s", mBackendName.c_str(), mDeviceName.c_str());
    const auto timing = [](const char* label, float ms) {
        ImGui::TextUnformatted(label);
        ImGui::SameLine(170);
        ImGui::Text("%9.3f ms", ms);
    };
    DrawFPSHistory(mTextColor);
    timing("Frame", mSnapshot.DeltaTimeMs);
    timing("Update total", mSnapshot.UpdateTotalTimeMs);
    timing("Render CPU", mSnapshot.RenderTimeMs);
    timing("Render wait", mSnapshot.RenderWaitTimeMs);
    timing("FPS limiter", mSnapshot.FrameLimitTimeMs);
    timing("Developer UI", mSnapshot.DeveloperUITimeMs);
    timing("  of which windows", mSnapshot.AuxiliaryUITimeMs);
    DrawCount("Actors", mSnapshot.ActorCount);
    DrawCount("Draw calls", mSnapshot.DrawCallCount);
    if (ImGui::CollapsingHeader("Update breakdown", ImGuiTreeNodeFlags_DefaultOpen))
    {
        timing("Game", mSnapshot.UpdateGameTimeMs);
        timing("Physics", mSnapshot.PhysicsTimeMs);
        timing("Actors", mSnapshot.ActorUpdateTimeMs);
        timing("Actor finalize", mSnapshot.ActorFinalizeTimeMs);
        timing("Sound", mSnapshot.SoundTimeMs);
        timing("Time of day", mSnapshot.TimeOfDayTimeMs);
        timing("Debug stats", mSnapshot.DebugStatsTimeMs);
    }
    if (ImGui::CollapsingHeader("GPU", ImGuiTreeNodeFlags_DefaultOpen))
    {
        DrawGpuProfile();
    }
    if (!ImGui::CollapsingHeader("Draw breakdown"))
    {
        return;
    }
    DrawCount("  Shadow calls", mSnapshot.ShadowDrawCallCount);
    DrawCount("Queue items", mSnapshot.DrawObjectCount);
    DrawCount("Captures", mSnapshot.CaptureCount);
    DrawCount("RTT queue items", mSnapshot.OffDrawObjectCount);
    DrawCount("RTT calls", mSnapshot.OffDrawCallCount);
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
        text += label;
    }
    return text.empty() ? (flags ? "Custom" : "None") : text;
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
    ImGui::Text("Emitters  %zu    Capacity  %zu    Buffers  %.1f KiB", effects.size(), capacity, bytes / 1024.);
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
    if (ImGui::BeginCombo("Emitter", label(mParticleIndex).c_str()))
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
    ImGui::Text("%s    %s    %.2f s", effect->BackendName(), states[int(emitter.State())], emitter.Elapsed());
    ImGui::Text("Capacity  %u    Buffers  %.1f KiB", d.emission.capacity, effect->BufferBytes() / 1024.);
    ImGui::TextDisabled("Capacity is the configured limit, not a live count.");
    if (d.emission.duration > 0)
    {
        ImGui::Text("Duration  %.2f s", d.emission.duration);
    }
    else
    {
        ImGui::TextUnformatted("Duration  unlimited");
    }
    ImGui::Text("Lifetime  %.2f s    Size  %.3f", d.particle.lifetime, d.particle.size);
    if (d.mode != ParticleMode::SnowField)
    {
        ImGui::Text("Rate  %.2f    Ramp  %.2f s", d.emission.rate, d.emission.ramp);
    }
    ImGui::Text("Warm start  %s    Follow camera  %s", d.emission.warmStart ? "yes" : "no",
                d.field.followCamera ? "yes" : "no");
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
    ImGui::Text("Stack %d   Closing %d", int(count), int(screens.size() - count));
    ImGui::TextWrapped("Top  %s", top ? top->GetActorID().c_str() : "-");
    ImGui::Text("Modal %s   Paused %s", stack.HasActiveModal() ? "Yes" : "No",
                stack.IsGamePaused() ? "Yes" : "No");
    ImGui::Text("Input captured  %s", stack.IsInputCaptured() ? "Yes" : "No");
    ImGui::SeparatorText("Logical viewport");
    ImGui::Text("Origin %.1f, %.1f   %.1f x %.1f", root.pos.x, root.pos.y, root.size.x, root.size.y);
    ImGui::SeparatorText("Front to back");
    if (!count)
    {
        ImGui::TextDisabled("No active screens");
    }
    bool closing = false;
    for (const auto& screen : screens)
    {
        if (!closing && screen.state == UIScreenState::Closing)
        {
            ImGui::SeparatorText("Closing (draw only)");
            closing = true;
        }
        ImGui::PushID(static_cast<int>(&screen - screens.data()));
        if (ImGui::TreeNodeEx(screen.name.c_str(), ImGuiTreeNodeFlags_DefaultOpen,
                              "%d  %s%s", screen.depth, screen.name.c_str(),
                              screen.focused ? "  [Focus]" : ""))
        {
            const char* state = "Hidden";
            switch (screen.state)
            {
                case UIScreenState::Opening: state = "Opening"; break;
                case UIScreenState::Visible: state = "Visible"; break;
                case UIScreenState::Closing: state = "Closing"; break;
                case UIScreenState::Hidden: break;
            }
            ImGui::ProgressBar(screen.progress, ImVec2(-1, 0), state);
            ImGui::Text("Modal %s   Pause %s", screen.modal ? "Yes" : "No",
                        screen.pausesGame ? "Yes" : "No");
            const auto& rect = screen.rect;
            ImGui::Text("Pos %.1f, %.1f", rect.pos.x, rect.pos.y);
            ImGui::Text("Size %.1f x %.1f", rect.size.x, rect.size.y);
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
    ImGui::Text("Colliders %zu   Triggers %zu", colliders.size(), triggers);
    ImGui::Text("Enabled %zu   Disabled %zu", enabled, colliders.size() - enabled);
    ImGui::SeparatorText("Collision / frame");
    DrawCount("Candidate pairs", stats.candidates);
    DrawCount("OBB tests", stats.narrowTests);
    DrawCount("Contacts", stats.contacts);
    DrawCount("Pushbacks", stats.pushbacks);
    ImGui::SeparatorText("Queries / frame");
    DrawCount("Ray / wall", stats.rays);
    DrawCount("Sphere", stats.spheres);
    DrawCount("Ground", stats.ground);
    DrawCount("View", stats.views);
    ImGui::SeparatorText("Terrain");
    ImGui::Text("Polygons %zu   Grid %d x %d", terrain.PolygonCount(), terrain.Columns(), terrain.Rows());
    ImGui::SeparatorText("Colliders");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##physicsSearch", "ID, actor or flags", mPhysicsSearch, sizeof(mPhysicsSearch));
    constexpr const char* filters[] = {"All", "Enabled", "Disabled", "Triggers", "Touching"};
    ImGui::Combo("Show", &mPhysicsFilter, filters, IM_ARRAYSIZE(filters));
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
                            c.enabled ? "" : " [off]", c.trigger ? " [T]" : "", c.contacts.size()))
        {
            ImGui::TextWrapped("Owner  %s", DisplayType(c.ownerType).c_str());
            ImGui::TextWrapped("%s  (0x%08X)", flags.c_str(), static_cast<unsigned>(c.flags));
            for (auto id : c.contacts)
            {
                if (auto it = labels.find(id); it != labels.end())
                {
                    ImGui::TextWrapped("Contact  %s", it->second.c_str());
                }
            }
            ImGui::TreePop();
        }
    }
    if (!shown)
    {
        ImGui::TextDisabled("No matching colliders");
    }
}

void DebugMonitor::DrawActorsTab()
{
    const auto actors = mApp.GetActorManager()->Inspect();
    constexpr const char* filters[] = {"All", "Active", "Paused", "Dead", "Pending"};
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
    ImGui::Text("Actors %zu   Components %zu", actors.size(), total);
    ImGui::TextWrapped("Active %d   Paused %d   Dead %d   Pending %d",
                       counts[1], counts[2], counts[3], counts[4]);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##search", "ID, actor or component", mActorSearch, sizeof(mActorSearch));
    ImGui::Combo("State", &mActorFilter, filters, IM_ARRAYSIZE(filters));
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
                            filters[state], actor.pending ? " / Pending" : ""))
        {
            ImGui::TextWrapped("%s", type.c_str());
            const auto& p = actor.position;
            const auto& q = actor.rotation;
            ImGui::Text("Pos %.2f %.2f %.2f", p.x, p.y, p.z);
            ImGui::TextWrapped("Rot %.2f %.2f %.2f %.2f", q.x, q.y, q.z, q.w);
            ImGui::Text("Scale %.2f", actor.scale);
            for (const auto& component : actor.components)
            {
                ImGui::TextWrapped("%d  %s%s", component.order, DisplayType(component.type).c_str(),
                                   component.tickEnabled ? "" : " (tick off)");
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    if (!shown)
    {
        ImGui::TextDisabled("No matching actors");
    }
}

void DebugMonitor::DrawInputTab()
{
    const auto& system = *mApp.GetInputSystem();
    const auto& input = system.State();
    const auto& capture = system.Capture();
    const auto& mouse = input.Mouse;
    const auto& pad = input.Gamepad;
    const char* target = capture.auxiliary ? "Tool window" : capture.modal ? "Modal UI"
                       : capture.text ? "Text input" : capture.keyboard || capture.mouse ? "ImGui" : "Gameplay";
    ImGui::Text("Focus   %s", target);
    ImGui::TextDisabled("Modal %s   Text %s", capture.modal ? "on" : "off", capture.text ? "on" : "off");
    if (capture.keyboard)
    {
        ImGui::TextDisabled("Keyboard   Captured");
    }
    else
    {
        DrawDown("Keyboard", input.Keyboard);
    }

    ImGui::SeparatorText("Mouse");
    if (capture.mouse)
    {
        ImGui::TextDisabled("Captured");
    }
    else
    {
        ImGui::Text("Position %5.0f %5.0f", mouse.Position().x, mouse.Position().y);
        ImGui::Text("Delta    %5.1f %5.1f", mouse.Delta().x, mouse.Delta().y);
        ImGui::Text("Wheel    %5.1f %5.1f", mouse.Wheel().x, mouse.Wheel().y);
        DrawDown("Buttons", mouse);
    }

    ImGui::SeparatorText("Gamepad");
    if (!pad.IsConnected())
    {
        ImGui::TextDisabled("Disconnected");
    }
    else
    {
        ImGui::TextWrapped("%s", pad.Name().empty() ? "Connected" : pad.Name().c_str());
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
        DrawDown("Buttons", pad);
    }

    ImGui::SeparatorText("Logical buttons");
    if (ImGui::BeginTable("##bindings", 3, ImGuiTableFlags_RowBg))
    {
        ImGui::TableSetupColumn("Button");
        ImGui::TableSetupColumn("State");
        ImGui::TableSetupColumn("Binding");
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
                                   state == ButtonState::Pressed ? "Pressed" : state == ButtonState::Held ? "Held"
                                                                                                          : "Released");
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
    ImGui::Text("OpenAL   %s", stats.ready ? "Ready" : "Unavailable");
    ImGui::Text("Master   %.0f%%", stats.masterVolume * 100.f);
    ImGui::Text("BGM      %.0f%%   %s", stats.musicVolume * 100.f, stats.musicEnabled ? "On" : "Off");
    ImGui::Separator();
    const auto track = [](const char* label, const AudioStats::Track& slot) {
        const char* state = slot.playing ? "Playing" : slot.paused ? "Paused" : "Idle";
        ImGui::Text("%s   %s", label, state);
        if (!slot.file.empty())
        {
            ImGui::TextWrapped("%s", slot.file.c_str());
        }
    };
    track("Scene", stats.scene);
    track("Override", stats.overrideTrack);
    track("Preview", stats.preview);
    ImGui::Separator();
    ImGui::Text("New effects   %s", stats.effectsEnabled ? "On" : "Off");
    DrawCount("One-shot", stats.oneShots);
    DrawCount("Component", stats.components);
    DrawCount("Playing sources", stats.oneShots + stats.components +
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
    DrawCount("Textures", assets.textures);
    DrawCount("Meshes", assets.meshes);
    DrawCount("Sound effects", assets.soundEffects);
    DrawCount("Music", assets.music);
    DrawCount("Fonts", assets.fonts);
    DrawCount("Cache only", assets.unused);
    ImGui::Separator();
    DrawCount("Cache hits", assets.hits);
    DrawCount("Cache misses", assets.misses);
    DrawCount("Load failures", assets.failures);
}

} // namespace toy::kit::gear
