#pragma once

#include "Graphics/VisualComponent.h"

#include <cstddef>
#include <vector>

namespace toy {

//=============================================================================
// PulseComponent
//  指定したワールド座標から広がって消えるリングを描画する。
//  同時表示数に達したときは、優先度と発生順で入れ替える対象を決める。
//=============================================================================
class PulseComponent final : public VisualComponent
{
public:
    struct Desc
    {
        Vector3 color{1.0f, 1.0f, 1.0f};
        Quaternion rotation{Quaternion::Identity}; // XZ 平面のリングを回転する単位クォータニオン。
        float duration{0.6f}; // 秒。
        float startRadius{0.25f};
        float endRadius{1.5f};
        float ringOpacity{0.92f};
        float haloSize{}; // 正の値でカメラを向く加算合成の光を表示する。
        float haloOpacity{0.65f};
        float trailDelay{}; // 正の秒数で遅れて広がるリングを追加する。
        float trailOpacity{0.18f};
        int priority{};
        bool useFog{};
    };

    explicit PulseComponent(Actor* owner, int drawOrder = 104,
                            VisualLayer layer = VisualLayer::Object3D, std::size_t capacity = 16);
    ~PulseComponent() override;

    // 上限時は最も優先度が低い波紋のうち最も古いものと入れ替える。
    // 上限時に表示中のどの波紋よりも優先度が低ければ、新しい波紋を追加せず false を返す。
    // 上限が0、または寿命・半径の設定が範囲外の場合も false を返す。
    bool Emit(const Vector3& position);
    bool Emit(const Vector3& position, const Desc& desc);
    void Clear();

    void OnUpdate(float deltaTime) override;
    void GatherRenderItems(RenderQueue& queue) override;

private:
    struct Pulse
    {
        Vector3 position;
        Desc desc;
        Matrix4 transform;
        float age{};
    };

    std::size_t mCapacity;
    std::vector<Pulse> mPulses;
    std::shared_ptr<Texture> mHaloTexture;
};

} // namespace toy
