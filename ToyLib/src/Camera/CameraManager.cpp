#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include "Camera/CameraFloorComponent.h"
#include "Camera/CameraManager.h"
#include "Camera/CameraComponent.h"
#include "Render/IRenderer.h"

namespace toy {

void CameraManager::ApplyCameraFloor(Vector3& eye, const Vector3& target) const
{
    if (mCameraFloors.empty())
    {
        return;
    }
    Vector3 floor(eye.x, -std::numeric_limits<float>::infinity(), eye.z);
    for (const auto* plane : mCameraFloors)
    {
        plane->Apply(floor);
    }
    if (!std::isfinite(floor.y))
    {
        return;
    }
    eye.y = std::max(eye.y, floor.y);
    if (!mOutput)
    {
        return;
    }

    // CreatePerspectiveFOV の近クリップ面。視点だけを上げても画面下端が水面を突き抜ける。
    const auto projection = mOutput->GetProjectionMatrix();
    const auto& p = projection.mat;
    if (p[2][3] != 1.f || p[2][2] <= 0.f || p[0][0] <= 0.f || p[1][1] <= 0.f)
    {
        return;
    }
    const float nearZ = -p[3][2] / p[2][2];
    const float halfWidth = nearZ / p[0][0];
    const float halfHeight = nearZ / p[1][1];
    const float safeY = floor.y + std::hypot(nearZ, halfWidth, halfHeight);
    if (eye.y >= safeY)
    {
        return;
    }

    // ビュー行列の第2行はカメラの右・上・前方向のワールド Y 成分。
    auto bottom = [&](float y) {
        const auto view = CameraPose{Vector3(eye.x, y, eye.z), target}.ToViewMatrix();
        return y + nearZ * view.mat[1][2] - halfWidth * std::abs(view.mat[1][0])
                 - halfHeight * std::abs(view.mat[1][1]);
    };
    if (bottom(eye.y) >= floor.y)
    {
        return;
    }

    // 注視点を固定して視点を上げると俯角も変わるため、安全な高さを二分探索する。
    float low = eye.y;
    float high = safeY;
    for (int i = 0; i < 12; ++i)
    {
        const float mid = (low + high) * 0.5f;
        if (bottom(mid) < floor.y)
        {
            low = mid;
        }
        else
        {
            high = mid;
        }
    }
    eye.y = high;
}

CameraHandle CameraRegistry::Add(CameraComponent& camera)
{
    static std::atomic<std::uint64_t> next{1};
    const auto id = next.fetch_add(1, std::memory_order_relaxed);
    mEntries.emplace(id, &camera);
    return {id};
}

void CameraManager::UnregisterCamera(CameraHandle handle)
{
    if (mActive.id == handle.id)
    {
        mActive = {};
    }
    mRegistry.Remove(handle);
}

bool CameraManager::Activate(CameraHandle handle)
{
    auto* next = Resolve(handle);
    if (handle.id && !next)
    {
        return false;
    }
    if (mActive.id == handle.id)
    {
        return true;
    }

    Vector3 eye = Vector3::Zero;
    Vector3 target = Vector3::Zero;
    if (auto* previous = GetActiveCamera())
    {
        eye = previous->GetCameraPosition();
        target = previous->GetCameraTarget();
        previous->SetIsEnabled(false);
    }
    mActive = handle;
    if (next)
    {
        next->SetIsEnabled(true);
        next->OnActivated(eye, target);
    }
    return true;
}

bool CameraManager::SetManualView(const Matrix4& view)
{
    if (!mOutput || mView)
    {
        return false;
    }
    mOutput->SetViewMatrix(view);
    return true;
}

void CameraManager::Submit(CameraHandle source, const CameraPose& pose)
{
    if (source.id != mActive.id)
    {
        return;
    }
    auto* camera = GetActiveCamera();
    if (camera && camera->GetIsEnabled())
    {
        SetManualView(pose.ToViewMatrix());
    }
}

CameraManager::ViewID CameraManager::BeginTemporaryView(const Vector3& eye,
                                                        const Vector3& target, float seconds, Ease ease)
{
    if (!mOutput || mView)
    {
        return 0;
    }
    if (++mViewID == 0)
    {
        ++mViewID;
    }
    // 復帰用にカメラのポインタを保持せず、開始時のビューを軌道に保存する。
    const auto original = mOutput->GetViewMatrix();
    mView.emplace(TemporaryView{original, CameraTransition(original, eye, target), Tween(seconds, ease)});
    if (mView->tween.IsFinished())
    {
        mOutput->SetViewMatrix(mView->path.ViewAt(1.f));
    }
    return mViewID;
}

bool CameraManager::RetargetTemporaryView(ViewID id, const Vector3& eye,
                                          const Vector3& target, float seconds)
{
    if (!mOutput || !mView || id != mViewID || mView->returning || !std::isfinite(seconds) ||
        seconds < 0.f || (eye - target).IsZero())
    {
        return false;
    }
    mView->retargeted = true;
    mView->path = CameraTransition(mOutput->GetViewMatrix(), eye, target);
    mView->tween = Tween(seconds, Ease::SmoothStep);
    if (seconds == 0.f)
    {
        mOutput->SetViewMatrix(mView->path.ViewAt(1.f));
    }
    return true;
}

bool CameraManager::FollowTemporaryView(ViewID id, const Vector3& eye, const Vector3& target)
{
    if (!mOutput || !mView || id != mViewID || mView->returning || (eye - target).IsZero())
    {
        return false;
    }
    mView->path = CameraTransition(mView->path.ViewAt(0.f), eye, target);
    // タイムラインがこのフレームの時刻まで進んだ後でも、新しい注視点を即時反映する。
    mOutput->SetViewMatrix(mView->path.ViewAt(mView->tween.GetValue()));
    return true;
}

float CameraManager::TemporaryViewWeight(ViewID id) const
{
    return mView && id == mViewID ? mView->tween.GetValue() : 0.f;
}

bool CameraManager::ReturnTemporaryView(ViewID id, float seconds)
{
    if (!mOutput || !mView || id != mViewID || mView->returning)
    {
        return false;
    }
    if (mView->retargeted)
    {
        // 早送りで補間中に終了した場合も、最後に表示した構図から開始時のビューへ戻す。
        auto world = mView->path.ViewAt(mView->tween.GetValue());
        world.Invert();
        const auto eye = world.GetTranslation();
        mView->path = CameraTransition(mView->original, eye, eye + world.GetZAxis());
        mView->tween = Tween(0.f, Ease::SmoothStep);
    }
    mView->returning = true;
    mView->tween.Retarget(0.f, seconds);
    return true;
}

CameraManager::ViewState CameraManager::UpdateTemporaryView(ViewID id, float dt)
{
    if (!mOutput || !mView || id != mViewID)
    {
        return ViewState::Inactive;
    }
    auto& tween = mView->tween;
    if (!mView->returning && tween.IsFinished())
    {
        return ViewState::Holding;
    }
    tween.Update(dt);
    if (mView->returning && tween.IsFinished())
    {
        CancelTemporaryView(id);
        return ViewState::Restored;
    }
    mOutput->SetViewMatrix(mView->path.ViewAt(tween.GetValue()));
    if (mView->returning)
    {
        return ViewState::Returning;
    }
    return tween.IsFinished() ? ViewState::Holding : ViewState::Moving;
}

bool CameraManager::ReleaseTemporaryView(ViewID id)
{
    if (!mView || id != mViewID)
    {
        return false;
    }
    mView.reset();
    return true;
}

bool CameraManager::CancelTemporaryView(ViewID id)
{
    if (!mOutput || !mView || id != mViewID)
    {
        return false;
    }
    mOutput->SetViewMatrix(mView->original);
    return ReleaseTemporaryView(id);
}

} // namespace toy
