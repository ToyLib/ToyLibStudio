#pragma once

#include "Asset/Geometry/PrimitiveCache.h"
#include "Graphics/Mesh/MeshComponent.h"
#include <optional>

namespace toy
{

enum class PrimitiveDrawMode
{
    Lit,
    Unlit,
    Wire
};

// ローカル原点に基本図形を配置する。生成・切り替えは描画項目の収集前に行う。
// 不正な寸法や分割数は false を返し、表示中の形状を維持する。
class PrimitiveComponent final : public MeshComponent
{
  public:
    explicit PrimitiveComponent(Actor* owner, int drawOrder = 100, VisualLayer layer = VisualLayer::Object3D);

    bool SetBox(const Vector3& size);
    bool SetCube(float size) { return SetBox(Vector3{size, size, size}); }
    bool SetPlane(float width, float depth);
    bool SetSphere(float radius, unsigned segments = 32, unsigned hemisphere = 8);
    bool SetCylinder(float radius, float height, unsigned segments = 32);
    bool SetCone(float radius, float height, unsigned segments = 32);
    bool SetCapsule(float radius, float totalHeight, unsigned segments = 32, unsigned hemisphere = 8);
    bool SetRing(float innerRadius, float outerRadius, unsigned segments = 32);
    bool SetDisk(float radius, unsigned segments = 32) { return SetRing(0, radius, segments); }
    // 格子は線専用。他の形状に戻すと以前の描画モードを使う。
    bool SetGrid(float width, float depth, unsigned xDivisions, unsigned zDivisions);

    void SetColor(const Vector3& color);
    const Vector3& GetColor() const;
    void SetTexture(std::shared_ptr<Texture> texture) override;
    void SetDrawMode(PrimitiveDrawMode mode);
    PrimitiveDrawMode GetDrawMode() const;

    void GatherRenderItems(RenderQueue& queue) override;
    void GatherShadowItems(RenderQueue& queue) override;

  private:
    using MeshComponent::SetGeometry;
    using MeshComponent::SetMesh;
    bool SetShape(const geometry::PrimitiveSpec& shape);

    std::optional<geometry::PrimitiveSpec> mShape;
    PrimitiveDrawMode mMode = PrimitiveDrawMode::Lit;
    std::shared_ptr<Material> mMaterial;
    std::shared_ptr<VertexArray> mLines;
};

} // namespace toy
