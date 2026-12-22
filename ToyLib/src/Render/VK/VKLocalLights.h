#pragma once

#include "Render/LightingManager.h"
#include "Render/VK/VKShaderTypes.h"

namespace toy {

inline void StoreLocalLights(VKSceneUBO& ubo, const SceneLightData& ld)
{
    // Point lights
    ubo.numPointLights = ld.numPointLights;
    for (int i = 0; i < ld.numPointLights; ++i)
    {
        const PointLightData& pl = ld.pointLights[i];
        ubo.pointLights[i].position_radius[0] = pl.position.x;
        ubo.pointLights[i].position_radius[1] = pl.position.y;
        ubo.pointLights[i].position_radius[2] = pl.position.z;
        ubo.pointLights[i].position_radius[3] = pl.radius;

        ubo.pointLights[i].color_intensity[0] = pl.color.x;
        ubo.pointLights[i].color_intensity[1] = pl.color.y;
        ubo.pointLights[i].color_intensity[2] = pl.color.z;
        ubo.pointLights[i].color_intensity[3] = pl.intensity;

        ubo.pointLights[i].atten[0] = pl.constant;
        ubo.pointLights[i].atten[1] = pl.linear;
        ubo.pointLights[i].atten[2] = pl.quadratic;
        ubo.pointLights[i].atten[3] = pl.outerCos;
        ubo.spotDirectionInner[i][0] = pl.direction.x;
        ubo.spotDirectionInner[i][1] = pl.direction.y;
        ubo.spotDirectionInner[i][2] = pl.direction.z;
        ubo.spotDirectionInner[i][3] = pl.innerCos;
    }
}

} // namespace toy
