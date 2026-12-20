#pragma once

#include "KitSpawn/Spawner.h"

namespace onitaiji {

// 設定が読めない場合はステージに定義された全地点・元の再出現時間を使う。
// ステージの敵の出現地点数と再出現までの時間を調整する倍率の組。
struct Difficulty
{
    double spawnPointRatio = 1.0;
    float respawnTimeScale = 1.0f;

    // 配置数と待ち時間を直接変更する。元のステージ設定から作った記述子ごとに一度だけ呼ぶ。
    void Apply(toy::kit::SpawnerDesc& spawner) const;
};

// 設定ファイルの active が指す難易度を読み込み、不正な場合は両倍率を 1 に戻す。
Difficulty LoadDifficulty(const std::string& path);

} // namespace onitaiji
