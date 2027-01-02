#pragma once

#include "KitEvent/EventDesc.h"
#include <array>
#include <optional>
#include <map>
#include <string>
#include <vector>

namespace toy::kit {

struct ScenarioRoute
{
    bool operator==(const ScenarioRoute&) const = default;
    std::string next;
    std::optional<EventEmissionDesc> emission;
};

// 通知の配送時には別の行・台本を再生している場合があるため、決定時の設定を保持する。
struct ScenarioSelection
{
    std::string lineID;
    int index{};
    std::optional<std::string> choice;
    ScenarioRoute route;
};

struct ScenarioTrace
{
    std::string eventID;
    std::string lineID;
    std::optional<ScenarioSelection> selection{};
};

struct ScenarioCamera
{
    bool operator==(const ScenarioCamera&) const = default;
    std::string position; // MarkerDesc ID
    std::string actor;    // シーンが割り当てる演者 ID
    std::string marker;   // CharacterMarker ID（省略時は演者の原点）
    std::array<float, 3> offset{};
    float duration{};
};

struct ScenarioLine
{
    bool operator==(const ScenarioLine&) const = default;
    std::string speaker;
    std::string text;
    std::vector<std::string> choices;
    // 通常行は 1 件、選択肢付きなら表示順に 1 件ずつ。
    std::vector<ScenarioRoute> routes;

    std::optional<ScenarioCamera> camera;
    std::optional<std::string> environment; // 未指定なら前の環境を維持
    int defaultChoice{};
    float environmentDuration{}; // プリセット切替時の天候と局所光の補間秒数
    std::string Message() const;
};

// 二人の中点を基準にした会話用の構図。距離と高さはワールド単位。
struct DialogueShotDesc
{
    bool operator==(const DialogueShotDesc&) const = default;
    float sideDistance{4.5f};
    float towardFirst{2.2f};
    float eyeHeight{2.1f};
    float targetHeight{1.25f};
    float duration{.6f}; // 寄りと復帰の秒数。振り向きは寄りの前半で完了する。
};

struct StageLight
{
    bool operator==(const StageLight&) const = default;
    std::array<float, 3> color{};
    float intensity{};
};

struct StageSound
{
    bool operator==(const StageSound&) const = default;
    std::string path;
    float volume{};
};

struct StageParticles
{
    bool operator==(const StageParticles&) const = default;
    std::string intro;
    std::string start;
    std::string end;
    float height{};
};

struct StageMessage
{
    bool operator==(const StageMessage&) const = default;
    std::string text;
    float seconds{};
};

struct StageView
{
    bool operator==(const StageView&) const = default;
    std::string eye;
    std::string target;
};

struct StageMotion
{
    bool operator==(const StageMotion&) const = default;
    float delay{};
    float duration{};
};

struct StageGlow
{
    bool operator==(const StageGlow&) const = default;
    std::array<std::array<float, 3>, 3> colors{};
    float pulseSpeed{};
    float spacing{};
    float height{};
    float rise{};
    float stagger{};
    float seconds{};
    float beamDelay{};
    float intensity{};
    float pulseIntensity{};
};

// 台本の基本構図と、シーンで使用する演出のみを保持する。
struct ScenarioStaging
{
    bool operator==(const ScenarioStaging&) const = default;
    DialogueShotDesc shot;
    std::optional<std::array<float, 2>> firstXZ;
    std::optional<std::array<float, 2>> secondXZ;
    std::optional<StageLight> light;
    std::optional<StageSound> sound;
    std::optional<StageParticles> particles;
    std::optional<StageMessage> message;
    std::optional<StageView> returnView;
    std::optional<StageMotion> motion;
    std::optional<StageGlow> glow;
    std::optional<float> secondScale;
};

struct ScenarioDesc
{
    std::string eventID;
    std::string start;
    std::map<std::string, ScenarioLine> lines;
    std::optional<ScenarioStaging> staging;
    void Validate() const;
};

} // namespace toy::kit
