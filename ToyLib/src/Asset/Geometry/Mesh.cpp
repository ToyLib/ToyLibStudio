#include "Utils/Log.h"
#include "Asset/Geometry/Mesh.h"
#include "Asset/Geometry/VertexArray.h"
#include "Utils/StringUtil.h"

#include <vector>
#include <memory>
#include <string>
#include <algorithm>
#include <utility>

namespace toy {

Mesh::Mesh()
{
}

Mesh::~Mesh()
{
    Unload();
}

bool Mesh::HasNode(const std::string& name) const
{
    return std::any_of(mSkeleton.mEvalNodes.begin(), mSkeleton.mEvalNodes.end(),
                       [&](const Skeleton::EvalNode& node) { return node.name == name; });
}

bool Mesh::Load(const std::string& fileName,
                AssetManager* assetManager,
                bool isRightHanded)
{
    Unload();

    const auto ext = StringUtil::ToLower(StringUtil::GetExtension(fileName));
    if (ext != "gltf" && ext != "glb")
    {
        toy::LogError("Mesh: unsupported format (expected .gltf or .glb): %s", fileName.c_str());
        return false;
    }

    if (LoadGltf(fileName, *assetManager, isRightHanded))
    {
        return true;
    }
    Unload();
    return false;
}

void Mesh::Unload()
{
    // Load もここを通る。同じ数のボーンを持つ別モデルへの差し替えも検出する。
    ++mPoseRevision;
    // 他の描画部品が共有している頂点バッファは、最後の参照が外れた時点で破棄する。
    mVertexArray.clear();
    mSkinParts.clear();
    mSkeleton.mAttachmentCount = 0;
    mMaterials.clear();
    mAnimationClips.clear();
    mSkeleton.mEvalNodes.clear();
    mSkeleton.mInverseBindMatrices.clear();
    mSkeleton.mBoneMapping.clear();

    mSkeleton.mRootEvalNodeIndex = -1;
    mSkeleton.mGlobalInverseTransform = Matrix4::Identity;
}

std::shared_ptr<Material> Mesh::GetMaterial(size_t index)
{
    if (index < mMaterials.size())
    {
        return mMaterials[index];
    }
    return nullptr;
}

void Mesh::ComputePoseAtTime(
    float animationTime,
    const AnimationClip& clip,
    std::vector<Matrix4>& outTransforms)
{
    if (mSkeleton.mRootEvalNodeIndex < 0 || clip.mChannelByEvalNode.size() != mSkeleton.mEvalNodes.size())
    {
        outTransforms.clear();
        return;
    }

    LocalPose local;
    AnimationSampler::SampleClip(mSkeleton, clip, animationTime, nullptr, local);
    SkeletonEvaluator::Evaluate(mSkeleton, local, outTransforms);
}

bool Mesh::BoneTransform(const std::string& name, const std::vector<Matrix4>& palette, Matrix4& out) const
{
    auto it = mSkeleton.mBoneMapping.find(name);
    if (it == mSkeleton.mBoneMapping.end() || it->second >= palette.size())
    {
        return false;
    }
    // 共有メッシュの直近の姿勢ではなく、この個体のスキニング行列から逆バインドを取り除く。
    auto bind = mSkeleton.mInverseBindMatrices.at(it->second);
    bind.Invert();
    out = bind * palette[it->second];
    return true;
}

// クリップの 0 秒にすでに動きが付いている場合もある。clip を渡さず、
// ファイルに保存された各ノードの初期行列から姿勢を組み立てる。
void Mesh::ComputeBindPose(std::vector<Matrix4>& outTransforms)
{
    SkeletonEvaluator::Evaluate(mSkeleton, {}, outTransforms);
}

} // namespace toy
