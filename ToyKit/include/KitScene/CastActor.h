#pragma once

#include "KitCharacter/Character.h"
#include "KitGameplay/Agent/Agent.h"

namespace toy::kit {

// シナリオ専用の演者。通常の NPC と同じ配置・参照の仕組みを使い、移動と演技は台本に任せる。
// 入力や AI で台本の指示を上書きしないよう、Behavior を生成せず更新も行わない。
class CastActor final : public toy::kit::TypedAgent<toy::kit::Character>
{
    toy::kit::Character body;
public:
    // 配置地点で待機モーションを開始し、台本の最初の指示を待つ。
    CastActor(toy::Application* app, const toy::kit::CharacterCreateInfo& desc, const Vector3& pos)
        : body(app, desc)
    {
        body.SetPosition(pos);
        body.PlayAnimation(desc.idleClip);
    }
    // 台本が移動と演技を進めるため、Agent の更新では何もしない。
    void Update(float) override {}
    // 演者が操作キャラクターと同じ入力に反応しないようにする。
    void ProcessInput(const toy::InputState&) override {}
    // 台本から位置やモーションを変更するための本体を返す。
    toy::kit::Character& GetBody() override { return body; }
    // カメラなどが演者の位置を読み取るための参照を返す。
    const toy::kit::Character& GetBody() const override { return body; }
    // 演者には自律行動を割り当てないため、常に nullptr を返す。
    toy::kit::IBehavior* GetBehavior() override { return nullptr; }
    // 読み取り側にも Behavior が存在しないことを伝える。
    const toy::kit::IBehavior* GetBehavior() const override { return nullptr; }
};

} // namespace toy::kit
