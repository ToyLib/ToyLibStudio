#pragma once

#include "Graphics/VisualComponent.h"
#include "Asset/Geometry/Polygon.h"
#include <vector>

namespace toy {

struct GroundPlanePlacement
{
    bool followCamera { true };
    float height { 0.0f };
    float size { 2000.0f };

    Matrix4 WorldMatrix(const Vector3& camera, const Vector3& owner) const
    {
        const Vector3 center = followCamera
            ? Vector3(camera.x, height, camera.z)
            : Vector3(owner.x, owner.y + height, owner.z);
        return Matrix4::CreateScale(size) * Matrix4::CreateTranslation(center);
    }
};

// XZ 平面の描画専用。衝突判定は持たない。
class GroundPlaneComponent : public VisualComponent
{
public:
    explicit GroundPlaneComponent(Actor* owner, int drawOrder = 100);
    Matrix4 RenderWorldMatrix() const;
    void GatherRenderItems(RenderQueue& queue) override;

    // 固定配置の地形登録用。追従中は空の配列を返す。
    std::vector<Polygon> GetGroundPolygons() const;

    void SetFollowCamera(bool follow) { mPlacement.followCamera = follow; }
    bool GetFollowCamera() const { return mPlacement.followCamera; }

    // 追従時はワールド高度、固定時は Owner の位置からの高さ。
    void SetHeight(float height) { mPlacement.height = height; }
    float GetHeight() const { return mPlacement.height; }
    void SetSize(float size)
    {
        if (size > 0.0f)
        {
            mPlacement.size = size;
        }
    }
    float GetSize() const { return mPlacement.size; }
    void SetTileSize(float size)
    {
        if (size > 0.0f)
        {
            mTileSize = size;
        }
    }
    float GetTileSize() const { return mTileSize; }
    void SetColor(const Vector3& color);
    void SetFogEnabled(bool enabled) { mFogEnabled = enabled; }

protected:
    virtual void PrepareSurface(RenderItem& item, RenderQueue& queue);
    bool FogEnabled() const { return mFogEnabled; }
    const Vector3& SurfaceColor() const;

private:
    std::shared_ptr<class Material> mMaterial;
    GroundPlanePlacement mPlacement;
    bool mFogEnabled { true };
    float mTileSize { 10.0f };
};

} // namespace toy
