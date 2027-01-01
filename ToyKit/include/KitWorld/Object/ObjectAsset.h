#pragma once
#include "KitWorld/Object/ObjectDesc.h"
#include <map>

namespace toy::kit {
// 同一の粒子定義を複数の配置やオフセットで共有する。
struct ObjectAsset
{
    ObjectDesc desc;
    std::map<std::string, ParticleEffectDesc> particles;
};
}
