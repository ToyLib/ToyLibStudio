#pragma once

#include "Camera/CameraTransition.h"
#include "KitScenario/Cutscene/ShotSequence.h"
#include "Render/IRenderer.h"
#include "Utils/Easing.h"
#include <optional>

namespace toy::kit::gear
{
// 停止したゲームの一時カメラには触れず、描画用の行列だけを差し替える。
class DirectionPreview
{
public:
    static Matrix4 ViewAt(const CutDesc& cut, Vector3 origin, Matrix4 view, float time, const SceneLayoutDesc* layout = nullptr)
    {
        float start = cut.LeadIn();
        for (std::size_t i = 0; i < cut.shots.size(); ++i)
        {
            const auto& shot = cut.shots[i];
            if (time < start)
            {
                break;
            }
            const float weight = shot.blend > 0.f ? ApplyEase(Ease::SmoothStep, (time - start) / shot.blend) : 1.f;
            const float local = std::min(time - start, shot.duration);
            const auto sample = cutscene::SampleShot(cut, i, origin, layout, local / shot.duration, start + local);
            view = CameraTransition(view, sample.eye, sample.target).ViewAt(weight);
            start += shot.duration;
        }
        return view;
    }

    void Show(IRenderer& renderer, const CutDesc& cut, Vector3 origin, float time, const SceneLayoutDesc* layout = nullptr)
    {
        if (!mSaved)
        {
            mSaved = renderer.GetViewMatrix();
        }
        renderer.SetViewMatrix(ViewAt(cut, origin, *mSaved, time, layout));
    }

    void Restore(IRenderer& renderer)
    {
        if (mSaved)
        {
            renderer.SetViewMatrix(*mSaved);
            mSaved.reset();
        }
    }

private:
    std::optional<Matrix4> mSaved;
};
}
