#include "Animation/Skeleton.h"
#include <algorithm>

namespace toy {
namespace
{
// 移動・回転・拡縮のうち 1 成分を評価する。キーが空のときだけ初期値を使う。
// upper_bound で指定時刻より後のキーを探すため、STEP でもキー時刻ちょうどで新しい値に切り替わる。
template<class T, class Interpolate>
T Sample(const std::vector<AnimationClip::Key<T>>& keys, float seconds,
         const T& fallback, bool step, Interpolate interpolate)
{
    if (keys.empty())
    {
        return fallback;
    }
    const auto next = std::upper_bound(keys.begin(), keys.end(), seconds,
        [](float t, const auto& key) { return t < key.seconds; });
    if (next == keys.begin())
    {
        return keys.front().value;
    }
    if (next == keys.end())
    {
        return keys.back().value;
    }

    const auto& prev = *(next - 1);
    if (step)
    {
        return prev.value;
    }
    const float factor = (seconds - prev.seconds) / (next->seconds - prev.seconds);
    return interpolate(prev.value, next->value, factor);
}
}

void AnimationSampler::SampleClip(const Skeleton& rig, const AnimationClip& clip, float time,
                                  const std::string* fixedNode, LocalPose& output)
{
    output.resize(rig.mEvalNodes.size());
    for (size_t i = 0; i < output.size(); ++i)
    {
        const auto& node = rig.mEvalNodes[i];
        auto& local = output[i];
        const int index = i < clip.mChannelByEvalNode.size() ? clip.mChannelByEvalNode[i] : -1;
        if (index < 0 || size_t(index) >= clip.mChannels.size())
        {
            local = {node.defaultPosition, node.defaultRotation, node.defaultScale, false};
            continue;
        }
        const auto& c = clip.mChannels[index];
        const float positionTime = fixedNode && *fixedNode == node.name ? 0.f : time;
        local.position = Sample(c.positions, positionTime, node.defaultPosition, c.stepPosition, Vector3::Lerp);
        local.rotation = Sample(c.rotations, time, node.defaultRotation, c.stepRotation, Quaternion::Slerp);
        local.scale = Sample(c.scales, time, node.defaultScale, c.stepScale, Vector3::Lerp);
        local.animated = true;
    }
}

void SkeletonEvaluator::Evaluate(const Skeleton& rig, const LocalPose& local, SkinningPalette& output,
                                 std::vector<Vector3>* joints)
{
    if (rig.mRootEvalNodeIndex < 0 || (!local.empty() && local.size() != rig.mEvalNodes.size()))
    {
        output.clear();
        if (joints)
        {
            joints->clear();
        }
        return;
    }
    output.resize(rig.mInverseBindMatrices.size() + rig.mAttachmentCount);
    if (joints)
    {
        joints->resize(rig.mEvalNodes.size());
    }
    const auto visit = [&](auto&& self, int index, const Matrix4& parent) -> void {
        const auto& node = rig.mEvalNodes[index];
        Matrix4 transform = node.defaultTransform;
        if (!local.empty() && local[index].animated)
        {
            const auto& t = local[index];
            transform = Matrix4::CreateScale(t.scale) * Matrix4::CreateFromQuaternion(t.rotation)
                      * Matrix4::CreateTranslation(t.position);
        }
        // 逆バインドとルートの初期配置は出力にだけ適用し、子には累積変換を渡す。
        const Matrix4 global = transform * parent;
        for (auto bone : node.boneIndices)
        {
            output[bone] = rig.mInverseBindMatrices[bone] * global * rig.mGlobalInverseTransform;
        }
        if (node.attachmentIndex >= 0)
        {
            output[node.attachmentIndex] = global * rig.mGlobalInverseTransform;
        }
        if (joints)
        {
            (*joints)[index] = (global * rig.mGlobalInverseTransform).GetTranslation();
        }
        for (int child : node.children)
        {
            self(self, child, global);
        }
    };
    visit(visit, rig.mRootEvalNodeIndex, Matrix4::Identity);
}

} // namespace toy
