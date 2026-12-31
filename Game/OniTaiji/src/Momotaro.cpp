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
        // 空振りでも一振りごとに音を替え、命中時は同じ種類の音を使う。
        state->SetMeleeSoundSelector([swing = 0](const toy::kit::SkillSound& sound) mutable
        {
            if (sound.path == "Definitions/SE/Battle/SwordSwing.wav")
            {
                swing = swing % 3 + 1;
                if (swing != 1)
                {
                    return toy::kit::SkillSound{swing == 2 ? "Definitions/SE/Battle/SwordSwingLight.wav"
                                                          : "Definitions/SE/Battle/SwordSwingHeavy.wav", sound.volume};
                }
            }
            else if (sound.path == "ToyKit/SE/Hit.wav" && swing > 1)
            {
                return toy::kit::SkillSound{swing == 2 ? "Definitions/SE/Battle/SwordHitLight.wav"
                                                      : "Definitions/SE/Battle/SwordHitHeavy.wav", sound.volume * .75f};
            }
            return sound;
        });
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
