#include "KitLight/LocalLightRuntime.h"
#include "KitCharacter/Character.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "Asset/AssetManager.h"
#include "Audio/SoundComponent.h"
#include "Graphics/Billboard/TextBillboardComponent.h"
#include "Physics/GravityComponent.h"

namespace toy::kit {

void SyncCharacterLights(Actor& actor, const std::vector<CharacterLightDesc>& lights,
                         std::vector<PointLightComponent*>& slots)
{
    for (size_t i = lights.size(); i < slots.size(); ++i)
    {
        actor.RemoveComponent(slots[i]);
    }
    slots.resize(lights.size());
    for (size_t i = 0; i < lights.size(); ++i)
    {
        const auto& entry = lights[i];
        slots[i] = ApplyLocalLight(actor, entry.light, slots[i]);
        // プレビューのモデル差し替えや非表示にも追従する。共有 Mesh に姿勢を保存しない。
        slots[i]->SetTransformSource([bone = entry.bone](Actor& owner, Matrix4& world) {
            const auto* skin = owner.GetComponent<SkeletalMeshComponent>();
            if (!skin || !skin->IsVisible() || owner.GetState() == Actor::State::Dead)
            {
                return false;
            }
            if (!bone.empty())
            {
                return skin->BoneWorld(bone, world);
            }
            world = owner.GetRenderWorldTransform();
            return true;
        });
    }
}

Character::~Character()
{
    if (auto* actor = mNameActor.Resolve())
    {
        actor->DestroyActor();
    }
}

bool Character::SetLightEnabled(std::string_view name, bool enabled)
{
    const auto it = mLights.find(name);
    if (it == mLights.end() || !GetActorHandle().Resolve())
    {
        return false;
    }
    it->second->SetEnabled(enabled);
    return true;
}

void Character::SetupPresentation(const CharacterCreateInfo& desc)
{
    std::vector<PointLightComponent*> lights;
    SyncCharacterLights(*GetActor(), desc.lights, lights);
    for (size_t i = 0; i < lights.size(); ++i)
    {
        mLights.emplace(desc.lights[i].light.name, lights[i]);
    }
    auto sound = [&](const std::string& path, float volume) {
        auto* component = GetActor()->CreateComponent<toy::SoundComponent>();
        const auto [mount, relative] = GetApp()->GetAssetManager()->SplitPath(path);
        component->SetSound(mount, relative);
        component->SetVolume(volume);
        component->Enable3DSound(true);
        return component;
    };
    if (!desc.footstepSound.empty() && desc.footstepVolume > 0.0f)
    {
        mFootstepSound = sound(desc.footstepSound, desc.footstepVolume);
    }

    auto* assets = GetApp()->GetAssetManager();
    if (!desc.displayName.empty())
    {
        // 本体のスケールの影響を受けないよう、名前だけ別 Actor に載せる。
        auto* actor = GetApp()->GetActorManager()->Create<toy::Actor>();
        mNameActor = actor->GetHandle();
        auto* board = actor->CreateComponent<toy::TextBillboardComponent>(101);
        const auto [fontMount, fontRelative] = assets->SplitPath(desc.fontPath);
        board->SetFont(assets->GetFont(fontMount, fontRelative, desc.fontSize));
        board->SetScale(0.01f);
        board->SetColor(desc.nameColor);
        board->SetBlackOutline(desc.nameOutline);
        board->SetDistanceFade(desc.nameMaxDistance, desc.nameFadeDistance, desc.useSceneNameBoard);
        RefreshNameBoard(GetStatus());
    }
    SetupTargetSprites(desc.candidateTexture, desc.lockedTexture, desc.fitToGroundPlane);
    if (!desc.ambientSound.empty())
    {
        auto* ambient = sound(desc.ambientSound, desc.ambientSoundVolume);
        ambient->SetLoop(true);
        ambient->Play();
    }
    if (!desc.speechText.empty())
    {
        auto* board = GetActor()->CreateComponent<toy::TextBillboardComponent>(500);
        const auto [fontMount, fontRelative] = assets->SplitPath(desc.speechFontPath);
        board->SetFont(assets->GetFont(fontMount, fontRelative, desc.speechFontSize));
        board->SetColor(desc.speechColor);
        board->SetText(desc.speechText);
        board->SetScale(0.01f);
    }
}

void Character::SetFootstepContacts(std::map<int, std::array<float, 2>> contacts, FootstepSelector select)
{
    StopFootsteps();
    SetFootstepLoop(false);
    mFootstepContacts = std::move(contacts);
    mSelectFootstep = std::move(select);
    mFootstepClip = -1;
}

void Character::SetFootstepLoop(bool loop)
{
    if (mFootstepSound)
    {
        mFootstepSound->SetLoop(loop);
    }
}

void Character::StopFootsteps()
{
    if (mFootstepSound && mFootstepSound->IsPlaying())
    {
        mFootstepSound->Stop();
    }
}

void Character::SetNameBoardVisible(bool visible)
{
    if (auto* actor = mNameActor.Resolve())
    {
        actor->GetComponent<toy::TextBillboardComponent>()->SetVisible(visible);
    }
}

void Character::RefreshNameBoard(const std::optional<CharacterStatus>& status)
{
    auto* actor = mNameActor.Resolve();
    if (!actor)
    {
        return;
    }
    auto text = mDesc.displayName;
    if (status && mDesc.showHpOnNameBoard)
    {
        text += "  HP " + std::to_string(status->hp) + "/" + std::to_string(status->maxHp);
    }
    actor->GetComponent<toy::TextBillboardComponent>()->SetText(text);
}

void Character::UpdatePresentation()
{
    const auto& pos = GetPosition();
    if (auto* actor = mNameActor.Resolve())
    {
        actor->SetPosition(Vector3(pos.x, pos.y + mDesc.nameYOffset, pos.z));
    }

    if (!mFootstepSound)
    {
        return;
    }

    // 移動手段によらず足音を判定できるよう、前回からの水平移動量を使う。旋回や上下移動だけでは鳴らさない。
    const auto delta = pos - mFootstepPosition.value_or(pos);
    const bool moving = delta.x * delta.x + delta.z * delta.z > 1e-8f;
    mFootstepPosition = pos;

    const bool stepping = moving && IsMovable() && IsActive() && (!mGravity || mGravity->IsGrounded());
    if (!mFootstepContacts.empty())
    {
        const auto* motion = MotionPlayer();
        const int clip = motion ? motion->CurrentClip() : -1;
        const auto contacts = mFootstepContacts.find(clip);
        if (!motion || contacts == mFootstepContacts.end() || motion->IsPaused())
        {
            mFootstepClip = -1;
            return;
        }
        const float time = motion->GetNormalizedTime();
        const float previous = clip == mFootstepClip ? mFootstepTime : -1.f;
        mFootstepClip = clip;
        mFootstepTime = time;
        if (!stepping)
        {
            return;
        }
        for (int foot = 0; foot < 2; ++foot)
        {
            // 周回をまたぐフレームでも同じ接地を二度鳴らさない。
            const float at = contacts->second[foot];
            const bool crossed = time < previous ? at > previous || at <= time : previous < at && at <= time;
            if (!crossed)
            {
                continue;
            }
            if (mSelectFootstep)
            {
                const auto path = mSelectFootstep(pos, foot);
                const auto [mount, relative] = GetApp()->GetAssetManager()->SplitPath(path);
                mFootstepSound->SetSound(mount, relative);
            }
            mFootstepSound->Stop();
            mFootstepSound->Play();
            break;
        }
        return;
    }

    if (stepping)
    {
        if (!mFootstepSound->IsPlaying())
        {
            mFootstepSound->Play();
        }
    }
    else
    {
        StopFootsteps();
    }
}

} // namespace toy::kit
