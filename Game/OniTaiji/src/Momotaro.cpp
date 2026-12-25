#include "Momotaro.h"
#include "KitCharacter/PlayerSkills.h"

namespace onitaiji {
using Skills = toy::kit::PlayerSkills<>;

void Momotaro::RegisterActions()
{
    Skills::Install(Registry());
    // 桃太郎の致死ダメージ時は攻撃とロックを解除し、死亡モーションを再生する。
    toy::kit::runtime::ResidentActions<Skills>::OnBind(Registry(), [](auto&, const auto& data, auto state) {
        if (data.id != "Momotaro") return;
        auto& body = state->Body();
        body.OnDamaged().Connect([&body, death = data.ResolvePlayerMotions().death](const auto&) {
            if (!body.IsDefeated()) return;
            body.SetAttackColliderActive(false);
            body.ReleaseTarget();
            body.PlayAnimationOnce(death, -1);
        });
    });
}

} // namespace onitaiji
