#pragma once

#include "KitScenario/CutsceneView.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace toy::kit::cutscene
{
// シーン単位の演出台本。開始前に順番に登録し、再生中の変更は行わない。
class Cutscene
{
public:
    using Action = std::function<void()>;
    using Condition = std::function<bool()>;
    using Sample = std::function<void(float)>;

    Cutscene& Do(Action action)
    {
        return Append({0.f, std::move(action), {}, {}});
    }

    Cutscene& Wait(float seconds)
    {
        return Append({seconds, {}, {}, {}});
    }

    Cutscene& WaitUntil(Condition ready)
    {
        return Append({0.f, {}, std::move(ready), {}});
    }

    Cutscene& Tween(float seconds, Sample sample)
    {
        return Append({seconds, {}, {}, std::move(sample)});
    }

    // カメラ補間は後続のステップと並行して進める。
    Cutscene& Shot(const Vector3& eye, const Vector3& target, float seconds)
    {
        CheckDuration(seconds);
        if ((eye - target).IsZero())
        {
            throw std::invalid_argument("Cutscene eye and target must differ");
        }
        return Append({0.f, {}, {}, {}, [eye, target, seconds](CameraManager& camera, CameraManager::ViewID& view)
        {
            if (view)
            {
                camera.RetargetTemporaryView(view, eye, target, seconds);
            }
            else
            {
                view = camera.BeginTemporaryView(eye, target, seconds);
            }
        }});
    }

    float Elapsed() const { return mElapsed; }
    bool Started() const { return mStarted; }
    bool Playing() const { return mStarted && mIndex < mSteps.size(); }

    // 完了したフレームだけ true。視点の復帰・次の会話への引き継ぎは呼び出し側で選ぶ。
    bool Update(float dt, CameraManager& camera, CameraManager::ViewID& view)
    {
        CheckDuration(dt);
        if (mStarted && !Playing())
        {
            return false;
        }
        CheckIdle();
        struct UpdateScope
        {
            bool& updating;
            ~UpdateScope()
            {
                updating = false;
            }
        } scope{mUpdating};
        mUpdating = true;
        mStarted = true;
        while (Playing())
        {
            const auto& step = mSteps[mIndex];
            if (step.ready && !step.ready())
            {
                AdvanceView(camera, view, dt);
                return false;
            }
            if (step.action)
            {
                step.action();
            }
            if (step.shot)
            {
                step.shot(camera, view);
            }
            const float slice = std::min(dt, step.seconds - mLocal);
            AdvanceView(camera, view, slice);
            dt -= slice;
            mLocal += slice;
            mElapsed += slice;
            if (step.sample)
            {
                step.sample(step.seconds > 0.f ? mLocal / step.seconds : 1.f);
            }
            if (mLocal < step.seconds)
            {
                return false;
            }
            mLocal = 0.f;
            ++mIndex;
        }
        mSteps.clear();
        return true;
    }

    void Reset()
    {
        CheckIdle();
        *this = Cutscene{};
    }

private:
    void CheckIdle() const
    {
        if (mUpdating)
        {
            throw std::logic_error("Cutscene callback cannot reenter playback");
        }
    }

    struct Step
    {
        float seconds{};
        Action action{};
        Condition ready{};
        Sample sample{};
        std::function<void(CameraManager&, CameraManager::ViewID&)> shot{};
    };

    static void CheckDuration(float seconds)
    {
        if (!std::isfinite(seconds) || seconds < 0.f)
        {
            throw std::invalid_argument("Invalid cutscene duration");
        }
    }

    static void AdvanceView(CameraManager& camera, CameraManager::ViewID& view, float dt)
    {
        if (view && dt > 0.f)
        {
            UpdateView(camera, view, dt);
        }
    }

    Cutscene& Append(Step step)
    {
        CheckDuration(step.seconds);
        if (mStarted)
        {
            throw std::logic_error("Reset cutscene before editing");
        }
        mSteps.push_back(std::move(step));
        return *this;
    }

    std::vector<Step> mSteps;
    std::size_t mIndex{};
    float mElapsed{};
    float mLocal{};
    bool mStarted{};
    bool mUpdating{};
};
}
