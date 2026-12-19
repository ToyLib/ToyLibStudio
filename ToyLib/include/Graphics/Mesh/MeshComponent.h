#pragma once

#include "Graphics/VisualComponent.h"
#include "Utils/MathUtil.h"
#include <memory>

namespace toy {

class Material;
class Mesh;
class VertexArray;
class Texture;
class LightingManager;
class Shader;
class RenderQueue;

//------------------------------------------------------------
// MeshComponent
//  - 静的メッシュの描画項目を生成するコンポーネント
//  - 通常描画と影生成の項目を GatherRenderItems() と GatherShadowItems() で別々に登録する。
//  - 描画元には読み込んだ Mesh または頂点配列とマテリアルの組を指定できる。
//------------------------------------------------------------
class MeshComponent : public VisualComponent
{
public:
    MeshComponent(class Actor* a,
                  int drawOrder = 100,
                  VisualLayer layer = VisualLayer::Object3D,
                  bool isSkeletal = false);

    virtual ~MeshComponent();

    // 新描画パス
    virtual void GatherRenderItems(RenderQueue& out) override;
    virtual void GatherShadowItems(RenderQueue& out) override;

    // Mesh / Texture
    virtual void SetMesh(std::shared_ptr<Mesh> mesh);
    // 位置、法線、UV を持つインデックス付き三角形を設定する。
    // シーン構築時か、既存の描画要求と GPU による参照が完了した後に呼ぶ。
    // 不正な入力では現在の形状を維持する。SetMesh() を呼ぶとこの設定は解除される。
    bool SetGeometry(std::shared_ptr<VertexArray> geometry, std::shared_ptr<Material> material);
    const std::shared_ptr<class Mesh>& GetMesh() const { return mMesh; }

    void SetTextureIndex(unsigned int index) { mTextureIndex = index; }

    // Skeletal/Static状態
    bool GetIsSkeletal() const { return mIsSkeletal; }

    // 複数VAOを持つメッシュへのアクセス
    std::shared_ptr<class VertexArray> GetVertexArray(int id) const;

    // Toon（フラグのみ）
    void SetToonRender(bool t) { mIsToon = t; }
    bool GetToon() const { return mIsToon; }

    // 倍率が 1 を超えると、拡大したメッシュを輪郭用に追加描画する。
    void SetContourFactor(float f) { mContourFactor = f; }
    float GetContourFactor() const { return mContourFactor; }

    void SetContourColor(const Vector3& color) { mContourColor = color; }
    const Vector3& GetContourColor() const { return mContourColor; }

    // ローカル補正
    void SetLocalScale(float scale) { mLocalScale = scale; }
    void SetAxisScale(const Vector3& scale) { mAxisScale = scale; }
    Matrix4 LocalScaleMatrix() const { return Matrix4::CreateScale(mAxisScale * mLocalScale); }
    float GetLocalScale() const { return mLocalScale; }

    void SetLocalPositon(const Vector3& pos) { mLocalPos = pos; }
    const Vector3& GetLocalPosition() const { return mLocalPos; }

    void SetYawOffset(float radians) { mLocalRot = Quaternion(Vector3::UnitY, radians); }

protected:
    // resources
    std::shared_ptr<class Mesh>  mMesh;
    unsigned int                 mTextureIndex { 0 };

    bool mIsSkeletal { false };

    std::shared_ptr<class LightingManager> mLightingManger;
    std::shared_ptr<class Shader>          mShader;
    std::shared_ptr<class Shader>          mShadowShader;

    // toon params (flag only for now)
    bool    mIsToon { false };
    float   mContourFactor { 1.0f };
    Vector3 mContourColor  { 0.0f, 0.0f, 0.0f };

    // local transform tweak
    Vector3    mLocalPos   { Vector3::Zero };
    Quaternion mLocalRot   { Quaternion(Vector3::UnitY, 0.0f) };
    Vector3    mAxisScale  { 1, 1, 1 };
    float      mLocalScale { 1.0f };

private:
    std::shared_ptr<VertexArray> mGeometry;
    std::shared_ptr<Material> mGeometryMaterial;
};

} // namespace toy
