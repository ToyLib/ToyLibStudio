#pragma once
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "KitCharacter/CharacterModule.h"
#include <cmath>

namespace onitaiji {

class Noriko final : public toy::kit::CharacterModule
{
    // FaceTarget は一度だけでも、描画の向きは毎フレーム追従させる。
    // 本体の向きと地形用の姿勢は変えず、モデルの yaw 補正に残りの角度を加える。
    static toy::kit::runtime::CharacterRegistry::Resident BindTurn(
        toy::kit::runtime::CharacterRegistry&, toy::Application*, toy::kit::Character& body,
        const toy::kit::CharacterDesc& data)
    {
        if (data.id != "Noriko")
        {
            return {};
        }
        const auto heading = [&body] {
            const auto forward = body.GetForward();
            return std::atan2(forward.x, forward.z);
        };
        return {{}, [actor = body.GetActorHandle(), heading, yaw = heading(),
                     offset = Math::ToRadians(data.yaw), speed = 0.f](float dt) mutable {
            auto* owner = actor.Resolve();
            auto* mesh = owner ? owner->GetComponent<toy::SkeletalMeshComponent>() : nullptr;
            if (!mesh)
            {
                return;
            }
            // 最短方向の角度差を臨界減衰で解く。約0.22秒で反転の98%が終わる。
            constexpr float response = 26.f;
            const float target = heading();
            const float error = std::remainder(yaw - target, Math::TwoPi);
            const float decay = std::exp(-response * dt);
            const float step = (speed + response * error) * dt;
            const float remaining = (error + step) * decay;
            speed = (speed - response * step) * decay;
            yaw = target + remaining;
            mesh->SetYawOffset(offset + remaining);
        }};
    }

    // NorikoNew.glb の単発動作。再生時間は Lua に複製せず、実際のクリップの終了を待つ。
    class Gesture final : public toy::kit::runtime::ActionInstance
    {
        int clip;

    public:
        explicit Gesture(int clip) : clip(clip) {}

        void Start(toy::kit::Character& body, const toy::kit::runtime::ActionRequest&) override
        {
            body.PlayAnimationOnce(clip, toy::OnceOptions{.blendIn = .1f, .next = 0});
        }

        toy::kit::runtime::ActionStatus Update(toy::kit::Character& body, float) override
        {
            using toy::kit::runtime::ActionStatus;
            return body.IsPlayingAnimationOnce() ? ActionStatus::Running : ActionStatus::Completed;
        }
    };

    void RegisterActions() override
    {
        Registry().binders.emplace_back(BindTurn);
        auto gesture = [this](const char* id, const char* description, int clip) {
            toy::kit::runtime::ActionSpec spec;
            spec.id = id;
            spec.description = description;
            spec.policy.channels = {"Movement"};
            spec.create = [clip] { return std::make_unique<Gesture>(clip); };
            Registry().RegisterAction(std::move(spec));
        };
        gesture("OniTaiji.Noriko.Punch", "猫パンチで威嚇する", 3);
        gesture("OniTaiji.Noriko.Sit", "おすわりして見回す", 4);
        gesture("OniTaiji.Noriko.Stretch", "前足を伸ばして伸びをする", 5);
    }
};

} // namespace onitaiji
