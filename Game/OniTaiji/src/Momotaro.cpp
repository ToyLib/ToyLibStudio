#include "Momotaro.h"
#include "KitCharacter/Skills/PlayerSkills.h"

namespace onitaiji {
using Skills = toy::kit::PlayerSkills<>;

void Momotaro::RegisterActions()
{
    // CharacterModule::Install から呼ばれ、ToyKit 共通のプレイヤー技を登録する。
    Skills::Install(Registry());

    // OnBind の処理は個体の構築時に実行される。Characters/Momotaro.json の ID で対象を絞り、
    // その個体の死亡モーションを被弾時のコールバックに渡す。
    toy::kit::runtime::ResidentActions<Skills>::OnBind(Registry(), [](auto&, const auto& data, auto state) {
        if (data.id != "Momotaro")
        {
            return;
        }
        auto& body = state->Body();
        body.OnDamaged().Connect([&body, death = data.ResolvePlayerMotions().death](const auto&) {
            if (!body.IsDefeated())
            {
                return;
            }
            body.SetAttackColliderActive(false);
            body.ReleaseTarget();
            body.PlayAnimationOnce(death, -1);
        });
    });
}

} // namespace onitaiji
