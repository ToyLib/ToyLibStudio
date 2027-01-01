#include "KitCharacter/Asset/CharacterAsset.h"
#include "RunScene.h"

namespace game_entry::StarRelay
{
// まず DefineWorld で、キャラクター、配置、ゲームの進行段階をどう組み合わせるか見てみましょう。
void RunScene::DefineEnvironment()
{
    // 晴れた午後の光に固定し、前のシーンで流れていた曲を止めます。
    auto env = Defaults().environment;
    env.time.hour = 14;
    env.time.minute = 43;
    env.time.scale = 0;
    env.time.running = false;
    env.lighting.sun.Position = Vector3(0, 10, -20);
    env.lighting.sun.DiffuseColor = Vector3(.8f, .8f, .8f);
    env.fog.base.MaxDist = 200.f;
    env.fog.base.MinDist = .001f;
    env.fog.base.Color = Vector3(.4f, .4f, .4f);
    SetEnvironment(std::move(env));

    auto audio = Defaults().audio;
    audio.mode = BGMMode::Stop;
    SetAudio(std::move(audio));
}

SceneLayoutDesc MakeRunLayout(SceneLayoutDesc layout)
{
    // マーカーは配置場所を示す目印です。X と Z をここで決め、RelayScene::OnLayoutLoaded で地形に合わせて星を作ります。
    auto star = [](const char* id, float x, float z) {
        return MarkerDesc{.id = id, .position = Vector3(x, 0, z), .group = "Stars"};
    };
    layout.markers = {
        star("Star01", -13,  7), star("Star02", -4,  7),
        star("Star03",   6,  6), star("Star04", 13,  2),
        star("Star05",  11, -6), star("Star06",  3, -7),
        star("Star07",  -7, -6), star("Star08", -13, -1)
    };
    layout.nameBoard = {.maxDistance = 30.f, .fadeDistance = 5.f};
    layout.grounds.push_back({.model = "ToyKit/Terrain/Field.glb"});
    layout.playArea = PlayArea{Vector3(-16, 0, -9), Vector3(16, 0, 9)};
    layout.player = PlacementDesc{.type = "Toby", .position = Vector3(0, 0, -3), .onTop = true};
    layout.npcs.push_back({.type = "Master", .rotation = Quaternion(Vector3::UnitY, Math::Pi), .onTop = true, .targetId = "Master"});
    layout.postEffect[0].effect = {toy::PostEffectType::Sepia, .3f};

    // トゲ 1 個につき、出発点 A と折り返し点 B を作ります。period は 1 往復の秒数、phase は開始角度です。
    auto spike = [&](const std::string& id, Vector3 start, Vector3 end, float period,
                     float phase = MarkerRoute{}.phase) {
        layout.markers.push_back({.id = id + "A", .position = start, .group = "Spikes",
                                  .route = MarkerRoute{id + "B", period, phase}});
        layout.markers.push_back({.id = id + "B", .position = end});
    };
    spike("Spike1", Vector3(-9, 0, -7), Vector3(-9, 0, 7), 5.235988f);
    spike("Spike2", Vector3( 9, 0, -7), Vector3( 9, 0, 7), 4.188790f, 90);
    spike("Spike3", Vector3(-13, 0, 4), Vector3(13, 0, 4), 6.283185f);
    return layout;
}

CharacterDesc MakeToby(CharacterDesc toby)
{
    toby.model = "ToyKit/Models/Hero/hero_f.gltf";
    toby.markers.push_back({"Camera", {0, 2.3f, 0}});
    toby.footstepSound = "ToyKit/SE/Walk.wav";
    // id は配置や行動の設定から参照する名前、name は頭上の名札に表示する文字です。
    toby.id = "Toby";
    toby.actions.emplace_back(toy::kit::ApplyEffectDesc{"StarRelay.Magnet", "StarRelay.Pulse", "磁石と無敵を発動する"});
    toby.name = "Toby";
    toby.body.scale = {.5f, 1.f, .4f};
    toby.vision.distance = 40;
    toby.vision.nearDistance = 20;
    toby.motions.idle = 17;
    toby.motions.flee = 11;
    toby.appearance.font = StandardUI::FontPath;
    toby.appearance.nameHeight = 3.5f;
    toby.appearance.toon = true;
    toby.appearance.contour = 1.01f;
    toby.appearance.showHpOnNameBoard = false;
    toby.role = CharacterRole::Player;
    // モーション番号はモデルごとに異なります。走りには上で指定した flee の番号を使い、ジャンプには 4 番を使います。
    toby.player.emplace();
    auto& motions = toby.motions;
    motions.run = 11;
    motions.jump = 4;
    motions.lockOnMove = 19;
    motions.attack = 13;
    motions.hitReact = 2;
    motions.death = 0;
    return toby;
}

CharacterDesc MakeMaster(CharacterDesc master)
{
    master.model = "ToyKit/Models/RPGCharacters/Wizard.gltf";
    master.markers.push_back({"Camera", {0, 2.5f, 0}});
    master.id = "Master";
    master.name = " 師匠";
    master.body.offset = {0, .36f, -.22f};
    master.body.scale = {.37f, .86f, .46f};
    master.motions.idle = 1;
    master.motions.wander = 14;
    master.appearance.font = StandardUI::FontPath;
    master.appearance.showHpOnNameBoard = false;
    master.role = CharacterRole::NPC;
    return master;
}

// 星を集める間は師匠を配置せず、最後の星を拾ったら受け渡しへ進みます。
PhaseDesc MakeRunPhases(int starCount)
{
    PhaseDesc phases;
    phases.initial = "Collect";
    // UpdateStars が送る Item.Collected のうち、itemId が Star のものを starCount 回受け取ると Deliver に進みます。
    phases.phases["Collect"].transitions.push_back({"Deliver", {Events::Item::Collected, {{"itemId","Star"}}, starCount}});
    phases.phases["Deliver"].npcs["Master"] = NPCState::Present;
    return phases;
}

void RunScene::DefineWorld()
{
    RegisterPlayer(MakeToby(Defaults().character));
    // ここで登録するのは師匠の作り方です。実際に登場するのは Deliver に切り替わったときです。
    auto master = MakeMaster(Defaults().character);
    auto resolver = runtime::CharacterResolver::ForRuntime(Paths(), master);
    RegisterNPC("Master", character::MakeNPCFactory(ResolveCharacterTemplate(std::move(resolver), master)));
    auto layout = MakeRunLayout(Defaults().layout);
    // 配置表から星を数えるので、星を追加しても必要な個数を別に書き換える必要はありません。
    const auto count = std::ranges::distance(layout.Markers().Group("Stars"));
    SetPhases(MakeRunPhases(static_cast<int>(count)));
    SetLayout(std::move(layout));
}

HudLayoutDesc MakeRunHud(HudLayoutDesc hud)
{
    // 子の位置は親パネルの左上から測ります。例えば Score は Header の左から 28、上から 18 の位置です。
    const HudWidgetStyle panel{.color = Vector3(.035f, .055f, .14f), .alpha = .92f};
    auto rect = [](float x, float y, float width, float height) {
        return toy::UILayout{.offset = Vector2(x, y), .size = Vector2(width, height)};
    };
    auto text = [](const char* id, toy::UILayout layout, HudWidgetStyle style = {}) {
        return HudSlotDesc{.id = id, .type = HudSlotType::Text, .layout = layout, .widget = style};
    };
    hud.id = RunScene::SceneID;
    hud.slots = {
        {.id = "Header", .layout = rect(0, 0, 1280, 68), .children = {
            text("Score", rect(28, 18, 470, 34), {.color = Gold}),
            text("Goal", rect(500, 18, 455, 34), {.color = Mint}),
            {.id = "Pulse", .type = HudSlotType::Gauge, .layout = rect(968, 18, 285, 32),
             .label = "磁石", .widget = HudWidgetStyle{.color = Mint}}
        }, .widget = panel},
        {.id = "Footer", .layout = rect(0, 650, 1280, 70),
         .children = {text("Controls", rect(28, 19, 1220, 34))}, .widget = panel},
        text(StandardHud::InteractionHint, rect(515, 570, 360, 40))
    };
    return hud;
}

void RunScene::DefineUI()
{
    SetHudLayout(MakeRunHud(Defaults().hud));
    // 作った枠に、星の数や残り時間を更新する関数を結び付けます。
    RelayScene::DefineUI();
}

} // namespace game_entry::StarRelay
