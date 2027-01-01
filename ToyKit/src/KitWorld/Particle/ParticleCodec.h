#pragma once
#include "KitWorld/Particle/ParticleEffectDesc.h"
#include "Utils/JsonHelper.h"

namespace toy::kit {
void to_json(nlohmann::json& j, const ParticleEffectDesc& desc);
void from_json(const nlohmann::json& j, ParticleEffectDesc& desc);

// シーンや配置物の JSON に埋め込む参照を変換する。粒子本体の設定は ParticleEffectDesc が持つ。
void to_json(nlohmann::json& j, const ParticleRef& ref);
void from_json(const nlohmann::json& j, ParticleRef& ref);
}
