#pragma once

#include "Camera/CameraTransition.h"
#include "KitCutscene/ShotSequence.h"
#include "Render/IRenderer.h"
#include "Utils/Easing.h"
#include <optional>

namespace toy::kit::gear
{
// 停止したゲームの一時カメラには触れず、描画用の行列だけを差し替える。
class DirectionPreview
{
public:
    static Matrix4 ViewAt(const CutDesc& cut, Vector3 origin, Matrix4 view, float time)
    {
        const auto world = [origin](const auto& v)
        {
            return origin + toy::kit::cutscene::ShotOffset(v);
        };
        float start = cut.LeadIn();
        for (const auto& shot : cut.shots)
        {
            if (time < start)
            {
                break;
            }
            const float weight = shot.blend > 0.f ? ApplyEase(Ease::SmoothStep, (time - start) / shot.blend) : 1.f;
            view = CameraTransition(view, world(shot.eye), world(shot.target)).ViewAt(weight);
            start += shot.duration;
        }
        return view;
    }

    void Show(IRenderer& renderer, const CutDesc& cut, Vector3 origin, float time)
    {
        if (!mSaved)
        {
            mSaved = renderer.GetViewMatrix();
        }
        renderer.SetViewMatrix(ViewAt(cut, origin, *mSaved, time));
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
