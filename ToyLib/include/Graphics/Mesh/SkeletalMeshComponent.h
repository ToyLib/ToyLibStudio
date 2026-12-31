#pragma once
#include "Animation/AnimationPlayer.h"

#include "Graphics/Mesh/MeshComponent.h"
#include <algorithm>
#include <deque>
#include <memory>
#include <optional>
#include <vector>

namespace toy {


class Mesh;
class RenderQueue;

constexpr size_t MAX_SKELETON_BONES = 96;

//------------------------------------------------------------
// TrailStyle
//  - 残像の見た目。AnimFlags::Trail の再生中または PlayTrail の指定期間に記録する
//  - color は残像の加算色。記録してから時間が経つほど暗くなる。
//------------------------------------------------------------
struct TrailStyle
{
    int     count{4};      // 残像の枚数
    float   interval{0.04f};  // ポーズを記録する間隔（秒）
    Vector3 color{0.20f, 0.35f, 0.70f};
};

//------------------------------------------------------------
// SkeletalMeshComponent
//  - ボーンアニメーション付きメッシュの描画コンポーネント
//  - 新描画パス：GatherRenderItems / GatherShadowItems でRenderItemを積む
//------------------------------------------------------------
class SkeletalMeshComponent : public MeshComponent
{
public:
    // キャラクター単位の不透明度。共有マテリアルは変更しない。
    void SetOpacity(float opacity) { mOpacity = std::clamp(opacity, 0.0f, 1.0f); }
    float GetOpacity() const { return mOpacity; }

    // 本体の色だけを個体ごとに差し替える。解除時は共有マテリアルの色に戻す。
    void SetOverrideColor(std::optional<Vector3> color) { mOverrideColor = color; }

    void SetGlowColor(const Vector3& color) { mGlowColor = color; }
    const Vector3& GetGlowColor() const { return mGlowColor; }

    SkeletalMeshComponent(class Actor* a,
                          int drawOrder = 100,
                          VisualLayer layer = VisualLayer::Object3D);

    // 新描画パス
    void GatherRenderItems(RenderQueue& out) override;
    void GatherShadowItems(RenderQueue& out) override;

    void OnUpdate(float deltaTime) override;

    void SetMesh(std::shared_ptr<class Mesh> m) override;

    bool BoneWorld(const std::string& name, Matrix4& out) const;
    AnimationPlayer* Animation() { return mAnimPlayer.get(); }
    const AnimationPlayer* Animation() const { return mAnimPlayer.get(); }

    // 再生クリップを変えずに残像を記録する。再指定時は残り時間を更新する。
    void PlayTrail(float seconds) { mTrail.remaining = std::max(0.f, seconds); }
    bool IsTrailRecording() const
    {
        return mAnimPlayer && (mTrail.remaining > 0.f || HasFlag(mAnimPlayer->GetFlags(), AnimFlags::Trail));
    }
    void SetTrailStyle(const TrailStyle& style) { mTrailStyle = style; }

private:
    std::optional<Vector3> mOverrideColor{};
    float mOpacity{1.0f};
    Vector3 mGlowColor{};
    struct TrailSample
    {
        std::vector<Matrix4> palette;
        Matrix4 world;
        float age{};
    };

    Matrix4 ComputeMeshWorld() const;
    struct TrailHistory
    {
        std::deque<TrailSample> samples;
        float timer{};
        float remaining{};
        void Update(float dt, const TrailStyle& style, const AnimationPlayer& player,
                    const SkeletalMeshComponent& mesh);
    };

    std::unique_ptr<AnimationPlayer> mAnimPlayer;

    TrailStyle              mTrailStyle{};
    TrailHistory mTrail;
};

} // namespace toy
