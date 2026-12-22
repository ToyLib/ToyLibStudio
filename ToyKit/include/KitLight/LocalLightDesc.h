#pragma once
#include "Utils/MathUtil.h"
#include <string>
#include <vector>

namespace toy {
class Actor;
class PointLightComponent;
}

namespace toy::kit {

enum class LocalLightType { Point, Spot };

// Environment ではワールド座標、取り付け時は親を基準にした座標。角度は半角（度）。
struct LocalLightDesc
{
    bool operator==(const LocalLightDesc&) const = default;
    std::string name;
    LocalLightType type { LocalLightType::Point };
    bool enabled { true };
    Vector3 position { Vector3::Zero };
    Vector3 target { 0, -1, 0 };
    Vector3 color { Vector3::One };
    float intensity { 3.f };
    float radius { 28.f };
    float constant { 1.f };
    float linear { .09f };
    float quadratic { .032f };
    float innerAngle { 20.f };
    float outerAngle { 30.f };

    bool castShadow { false };

    bool IsValid() const;
};

void ConfigureLocalLight(PointLightComponent& light, const LocalLightDesc& desc);

// Actor が所有する。再編集時には同じ枠の戻り値を渡し、種別変更時だけ交換する。
PointLightComponent* ApplyLocalLight(Actor& actor, const LocalLightDesc& desc,
                                    PointLightComponent* previous = nullptr);
void SyncLocalLights(Actor& actor, const std::vector<LocalLightDesc>& lights,
                     std::vector<PointLightComponent*>& slots);
}
