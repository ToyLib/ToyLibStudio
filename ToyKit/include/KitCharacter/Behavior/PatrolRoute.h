#pragma once

#include "KitCharacter/Behavior/CharacterBehavior.h"
#include "Utils/MathUtil.h"
#include <functional>
#include <string>
#include <vector>

namespace toy::kit {

struct SceneLayoutDesc;

// 同じグループの地点を Layout 順に巡回する。移動側が到着を報告するまで目的地を保持する。
class PatrolRoute final
{
public:
    // 本体・目的地・移動に使える秒数を受け取り、到着したら true を返す。
    // 障害物の回避や接地、到着距離の判定はキャラクター側の移動処理に任せる。
    using MoveTo = std::function<bool(Prefab&, const Vector3&, float)>;
    // 構築時に各地点の座標と待機時間をコピーする。地点が 2 個未満、または moveTo が空なら
    // std::invalid_argument を送出する。
    PatrolRoute(const SceneLayoutDesc& scene, const std::string& group, MoveTo moveTo,
                   int walkClip = -1, int idleClip = -1);
    void Advance(Prefab& body, float dt);
    // 到着時に次の地点へ切り替わるため、待機中も次に向かう座標を返す。
    const Vector3& Destination() const { return mPoints[mIndex].position; }
    bool Waiting() const { return mWait > 0; }

private:
    struct Point { Vector3 position; float wait; };
    std::vector<Point> mPoints;
    MoveTo mMoveTo;
    size_t mIndex{};
    float mWait{};
    int mWalkClip, mIdleClip;
};

// 本編と Designer で同じ巡回 Action を組み立てる。経路の進行状態は個体ごとに保持する。
runtime::ActionHandler MakePatrolAction(const SceneLayoutDesc& scene, const std::string& group,
                                        float speed, int walkClip, int idleClip);
} // namespace toy::kit
