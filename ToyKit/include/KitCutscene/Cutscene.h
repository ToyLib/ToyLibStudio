#pragma once

#include "KitScenario/CutsceneView.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <stdexcept>
#include <utility>
#include <string>
#include <string_view>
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
    using FollowSample = std::function<std::pair<Vector3, Vector3>(float)>;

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

    // 追従先の姿勢と画角を同じ時刻で評価する。視点を取得できなくても姿勢は進める。
    Cutscene& Follow(float seconds, FollowSample sample)
    {
        Step step;
        step.seconds = seconds;
        step.follow = std::move(sample);
        return Append(std::move(step));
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

    // 同じ視点を共有する固定長の台本を並行して進める。
    Cutscene& Parallel(std::vector<Cutscene> tracks)
    {
        Step group;
        for (const auto& track : tracks)
        {
            if (track.Started())
            {
                throw std::logic_error("Parallel requires fresh tracks");
            }
            for (const auto& step : track.mSteps)
            {
                if (step.ready || !step.tracks.empty())
                {
                    throw std::invalid_argument("Parallel requires linear timed tracks");
                }
            }
        }
        group.tracks = std::move(tracks);
        return Append(std::move(group));
    }

    Cutscene& HoldView()
    {
        return Append({0.f, {}, {}, {}, [](CameraManager& camera, CameraManager::ViewID& view)
        {
            camera.ReleaseTemporaryView(view);
            view = 0;
        }});
    }

    Cutscene& ReturnView(float seconds)
    {
        CheckDuration(seconds);
        Append({0.f, {}, {}, {}, [seconds](CameraManager& camera, CameraManager::ViewID& view)
        {
            if (view && camera.ReturnTemporaryView(view, seconds))
            {
                UpdateView(camera, view, 0.f);
            }
        }});
        return Wait(seconds);
    }

    // 未実行の音声や台詞を飛ばし、呼び出し側が指定した最終状態だけを適用する。
    bool Skip(Action finalize)
    {
        CheckIdle();
        if (mStarted && !Playing())
        {
            return false;
        }
        mStarted = true;
        mSteps.clear();
        UpdateScope scope{mUpdating};
        mUpdating = true;
        finalize();
        return true;
    }

    void Cancel(CameraManager& camera, CameraManager::ViewID& view, Action releaseInput = {})
    {
        CheckIdle();
        if (view)
        {
            camera.CancelTemporaryView(view);
            view = 0;
        }
        Reset();
        if (releaseInput)
        {
            releaseInput();
        }
    }

    // 同一フェーズの更新では再登録しない。視点は次の演出へ引き継ぐ。
    bool BeginPhase(std::string_view phase)
    {
        if (phase == mPhase)
        {
            return false;
        }
        Reset();
        mPhase = phase;
        return true;
    }

    const std::string& Phase() const { return mPhase; }
    float Elapsed() const { return mElapsed; }
    bool Started() const { return mStarted; }
    bool Playing() const { return mStarted && mIndex < mSteps.size(); }

    // 完了したフレームだけ true。視点の復帰・次の会話への引き継ぎは呼び出し側で選ぶ。
    bool Update(float dt, CameraManager& camera, CameraManager::ViewID& view)
    {
        return Advance(dt, camera, view, true);
    }

    void Reset()
    {
        CheckIdle();
        *this = Cutscene{};
    }

private:
    struct UpdateScope
    {
        bool& updating;
        ~UpdateScope()
        {
            updating = false;
        }
    };

    bool Advance(float dt, CameraManager& camera, CameraManager::ViewID& view, bool driveView)
    {
        CheckDuration(dt);
        if (mSteps.empty())
        {
            return false;
        }
        CheckIdle();
        UpdateScope scope{mUpdating};
        mUpdating = true;
        mStarted = true;
        while (Playing())
        {
            auto& step = mSteps[mIndex];
            if (!step.tracks.empty())
            {
                // 先に全トラックの時刻 0 の処理を済ませ、次の境界まで一度だけ視点を進める。
                if (!step.tracks.front().Started())
                {
                    for (auto& track : step.tracks)
                    {
                        track.Advance(0.f, camera, view, false);
                    }
                }
                for (;;)
                {
                    float slice = dt;
                    bool pending{};
                    for (const auto& track : step.tracks)
                    {
                        if (track.Playing())
                        {
                            pending = true;
                            slice = std::min(slice, track.mSteps[track.mIndex].seconds - track.mLocal);
                        }
                    }
                    if (!pending)
                    {
                        break;
                    }
                    if (dt == 0.f)
                    {
                        return false;
                    }
                    AdvanceView(camera, view, slice);
                    dt -= slice;
                    mElapsed += slice;
                    mLocal += slice;
                    for (auto& track : step.tracks)
                    {
                        track.Advance(slice, camera, view, false);
                    }
                }
                mLocal = 0.f;
                ++mIndex;
                continue;
            }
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
            if (driveView)
            {
                AdvanceView(camera, view, slice);
            }
            dt -= slice;
            mLocal += slice;
            mElapsed += slice;
            const float progress = step.seconds > 0.f ? mLocal / step.seconds : 1.f;
            if (step.sample)
            {
                step.sample(progress);
            }
            if (step.follow)
            {
                const auto [eye, target] = step.follow(progress);
                if (view)
                {
                    camera.FollowTemporaryView(view, eye, target);
                }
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
        std::vector<Cutscene> tracks{};
        FollowSample follow{};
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
    std::string mPhase;
    float mElapsed{};
    float mLocal{};
    bool mStarted{};
    bool mUpdating{};
};
}
