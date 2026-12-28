#pragma once
#include "Asset/Animation/AnimationClip.h"
#include <cstdint>
#include <unordered_map>

namespace toy {
struct Skeleton
{
    // 姿勢評価用の階層。ジョイント以外の親ノードも子の位置に影響するため保持する。
    // children は mEvalNodes の添字、boneIndices と attachmentIndex は
    // 出力パレットの添字。固定パーツを持たないノードでは attachmentIndex は -1。
    struct EvalNode
    {
        std::string name;
        int         attachmentIndex{-1};
        std::vector<unsigned int> boneIndices; // 同じノードを複数のスキンが参照できる
        // チャンネルがない場合は行列をそのまま使い、部分的なアニメーションでは下の成分別初期値を使う。
        Matrix4     defaultTransform{Matrix4::Identity};
        Vector3 defaultPosition;
        Quaternion defaultRotation;
        Vector3 defaultScale;
        std::vector<int> children;
    };


    std::unordered_map<std::string, uint32_t> mBoneMapping{};

    // 各ボーンの姿勢評価で参照する。逆バインド行列の配列より前に置くと、
    // Apple M4 Pro の Release ビルドで行列のペアロードが生成されることを確認した。
    Matrix4 mGlobalInverseTransform{Matrix4::Identity};

    // スキンごとの joints 順に格納する。同名のボーンも含め、この配列長が固定パーツの開始位置になる。
    std::vector<Matrix4> mInverseBindMatrices;

    size_t mAttachmentCount{};
    std::vector<EvalNode> mEvalNodes;
    int mRootEvalNodeIndex{-1};
};

struct LocalTransform
{
    Vector3 position;
    Quaternion rotation;
    Vector3 scale;
    bool animated{};
};
using LocalPose = std::vector<LocalTransform>;
using SkinningPalette = std::vector<Matrix4>;

struct AnimationSampler
{
    static void SampleClip(const Skeleton& rig, const AnimationClip& clip, float time,
                           const std::string* fixedNode, LocalPose& output);
};

struct SkeletonEvaluator
{
    // local が空なら、分解・再合成をせずファイルの初期行列をそのまま使う。
    static void Evaluate(const Skeleton& rig, const LocalPose& local, SkinningPalette& output,
                         std::vector<Vector3>* joints = nullptr);
};
} // namespace toy
