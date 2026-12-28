#pragma once

#include "Utils/MathUtil.h"
#include <string>
#include <vector>

namespace toy {

// Mesh が所有する 1 本分のアニメーション。入力ファイルを解放した後も使えるよう、
// キーの値と対象ノードへの対応を保持する。現在時刻やループ状態は個体ごとの AnimationPlayer が持つ。
struct AnimationClip
{
    // 時刻はクリップ先頭からの秒数。各成分のキーは時刻の昇順で、同一時刻の重複はない。
    template<class T>
    struct Key
    {
        float seconds;
        T value;
    };

    // 1 ノードのローカル変換。成分ごとに独立した時刻列を持ち、空の成分にはノードの初期値を使う。
    // step が有効な成分は次のキーまで値を保持する。通常の補間は移動・拡縮が Lerp、回転が Slerp。
    struct Channel
    {
        std::vector<Key<Vector3>> positions;
        std::vector<Key<Quaternion>> rotations;
        std::vector<Key<Vector3>> scales;
        bool stepPosition{};
        bool stepRotation{};
        bool stepScale{};
    };

    std::string mName;
    // 最後のキーの時刻。ループ時はここで先頭に戻り、非ループ時はこの時刻の姿勢を保持する。
    float mDurationSeconds{};
    // 動くノードだけに Channel を確保する。姿勢評価では EvalNode 番号から下の表を引き、
    // 毎フレームの名前検索を避ける。同名のノードにも別々のチャンネルを割り当てられる。
    std::vector<Channel> mChannels;
    std::vector<int> mChannelByEvalNode; // -1 は初期姿勢
};

} // namespace toy
