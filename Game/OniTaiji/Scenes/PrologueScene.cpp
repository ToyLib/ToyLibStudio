#include "TitleScene.h"
#include "KitStudio/StudioPaths.h"
#include "PrologueScene.h"
#include "KitCharacter/Character.h"
#include "KitCharacter/CharacterFactory.h"
#include "ToyLib.h"

namespace onitaiji {
namespace {
// A scenario owns the animation and movement of its cast. No gameplay state is started.
class CastActor final : public toy::kit::TypedAgent<toy::kit::Character>
{
    toy::kit::Character body;
public:
    CastActor(toy::Application* app, const toy::kit::CharacterDesc& desc, const Vector3& pos)
        : body(app, desc)
    {
        body.SetPosition(pos);
        body.PlayAnimation(desc.idleClip);
    }
    void Update(float) override {}
    void ProcessInput(const toy::InputState&) override {}
    toy::kit::Character& GetBody() override { return body; }
    const toy::kit::Character& GetBody() const override { return body; }
    toy::kit::IBehavior* GetBehavior() override { return nullptr; }
    const toy::kit::IBehavior* GetBehavior() const override { return nullptr; }
};
} // namespace

void PrologueScene::RegisterCast(const std::string& id, toy::kit::TargetHandle& handle)
{
    // プレイヤーも演者として配置し、操作や戦闘 AI は持たせない。
    RegisterNPC(id, [id, &handle](toy::Application* app, const Vector3& pos, toy::kit::Prefab*)
        -> std::unique_ptr<toy::kit::IAgent>
    {
        auto data = toy::kit::character::LoadCharacter(*app, toy::kit::StudioPaths::Character(id));
        if (!data) return nullptr;
        auto desc = toy::kit::character::MakeNPCDesc(*data);
        desc.displayName.clear();
        auto actor = std::make_unique<CastActor>(app, desc, pos);
        handle = actor->GetBody().GetTargetHandle();
        return actor;
    });
}

bool PrologueScene::ApplyScenarioEnvironment(const std::string& id)
{
    if (!IScene::ApplyScenarioEnvironment(id)) return false;
    // ナレーションの間だけ通常のステージ設定にセピアを上書きする。
    std::optional<toy::PostEffectDesc> effect;
    if (id == "Narration") effect = toy::PostEffectDesc{{toy::PostEffectType::Sepia, 1.f}, {}};
    GetPostEffect().SetPostEffectOverride(effect);
    return true;
}

void PrologueScene::DefineWorld()
{
    RegisterCast("Toby", mHero);
    RegisterCast("Master", mMaster);
}

void PrologueScene::DefineUI()
{
    auto* hero = mHero.Resolve();
    auto* master = mMaster.Resolve();
    if (!hero || !master)
    {
        SDL_Log("Prologue: missing Toby or Master");
        RequestChange(TitleScene::SceneID);
        return;
    }
    const auto center = (hero->GetPosition() + master->GetPosition()) * .5f;
    if (!UseFixedCamera("OpeningEye", "OpeningTarget"))
        UseFixedCamera(center + Vector3(7.f, 3.f, 1.f), center + Vector3(0, 1.f, 0));

    // ナレーションと会話で共用するメッセージボックスを作る。
    toy::MessageBoxActor::Desc box;
    box.font = StandardFont(24);
    mDialogue = CreateDialogue("MessageBox", box);
}

void PrologueScene::Update(float dt)
{
    if (!mDialogue || mIntroSeconds <= 0.f) return;
    mIntroSeconds -= dt;
    if (mIntroSeconds > 0.f) return;

    if (!mDialogue->Play("Prologue", {"Toby", mHero}, {"Master", mMaster},
        [this](const std::string& signal) {
            if (!EmitSignal(signal)) RequestChange(TitleScene::SceneID);
        }, {.duration = 1.f}))
    {
        RequestChange(TitleScene::SceneID);
    }
}

} // namespace onitaiji
