#pragma once
#include "KitWorld/Light/LocalLightDesc.h"
namespace studio { struct PreviewGuides; }

namespace toy::kit::gear {
bool EditLocalLight(LocalLightDesc& light);
void DrawLightGuide(const studio::PreviewGuides& view, const LocalLightDesc& light, const Matrix4& world);
}
