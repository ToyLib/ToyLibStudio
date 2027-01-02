#include "UI/MessageTextComponent.h"
#include <fstream>
#include "KitGameplay/Encounter/BossEncounter.h"
#include "KitCore/Save/SaveSlot.h"
#include "KitScenario/Phase/PhaseHistory.h"
#include "KitGameplay/Party/PartyTarget.h"
#include "Animation/AnimationPlayer.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "../../Game/OniTaiji/src/Audio/Footsteps.h"
#include "KitStudio/Asset/AssetReferences.h"
#include "KitScenario/Direction/DirectionDocument.h"
#include "../../ToyKitGear/src/GearEditor/DirectionPreview.h"
#include "KitUI/Widgets/DetailListActor.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/Definition/CharacterCatalog.h"
#include "Asset/Animation/AnimationClip.h"
#include "KitCharacter/Actions/Combat/AttackAction.h"
#include "Physics/PhysWorld.h"
#include "Audio/SoundComponent.h"
#include "Camera/CameraManager.h"
#include "Environment/TimeOfDaySystem.h"
#include "Environment/EnvironmentSystem.h"
#include "Audio/AudioSystem.h"
#include "Movement/AgentMoveComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/GravityComponent.h"
#include "KitCore/Flow/FlowProject.h"
#include <algorithm>
#include "KitScene/Layout/SceneLayoutDocument.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "Graphics/Billboard/TextBillboardComponent.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include "Asset/Geometry/Mesh.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "Graphics/Light/SpotLightComponent.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include "KitUI/HUD/HudWidgets.h"
#include "../../Game/OniTaiji/src/TitleScene.h"
#include "../../Game/OniTaiji/Entry.h"
#include "../../Game/OniTaiji/src/Field/FieldScene.h"
#include "../../Game/OniTaiji/src/Village/VillageScene.h"
#include "../../Game/OniTaiji/src/Field/RiverScene.h"
#include "../../Game/OniTaiji/src/StoryScene.h"
#include "Physics/ColliderComponent.h"
#include "Render/RenderBackendState.h"
#include "Render/IRenderer.h"
#include "Render/RenderQueue.h"
#include <cmath>
#include <cctype>
#include "TestSupport.h"
#include "GearEditor/SceneViewer.h"
#include "../../ToyLib/src/Input/InputDevices.h"
#include <chrono>
#include <iostream>
#include <set>

int main(int argc, char** argv)
{
    using namespace toy::kit;
    toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argc > 1 ? argv[1] : "VK"));
    game_entry::OniTaiji::Application app;
    // 通常の NPC と演出用の Player / NPC が同じカタログの相対パスを使うことを確認する。
    namespace fs = std::filesystem;
    auto& assets = *app.GetAssetManager();
    const DefinitionPaths paths(assets);
    // 同じ時刻に開始した別の経路テストと作業先を共有しない。
    const auto stamp = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    fs::path temp;
    int suffix{};
    do
    {
        temp = fs::temp_directory_path() / ("OniCast_" + stamp + "_" + std::to_string(suffix++));
    } while (!fs::create_directory(temp));
    const auto actorDir = temp / "Actors";
    fs::copy(paths.DataRoot(), temp, fs::copy_options::recursive);
    fs::rename(temp / paths.Directory(DefinitionPaths::Characters).lexically_relative(paths.DataRoot()), actorDir);
    fs::create_directory(actorDir / "Cast");
    for (const auto* file : {"Momotaro.json", "Master.json", "InumaruCompanion.json",
                             "HisuiCompanion.json", "SarukichiCompanion.json"})
    {
        fs::rename(actorDir / file, actorDir / "Cast" / file);
    }
    auto mount = *assets.FindMount(DefinitionPaths::Root);
    mount.directories[DefinitionPaths::Characters] = actorDir.filename();
    assets.Mount(DefinitionPaths::Root, temp, mount.directories);
    const std::string_view requested = argc > 2 ? argv[2] : "";
    const bool editResonance = requested == "--village-field-last";
    if (editResonance)
    {
        // 編集した台本が実際の構図と光量に反映されることを一時コピーで確認する。
        const DefinitionPaths project(assets);
        ScenarioFile script;
        script.Open(project, project.Directory(DefinitionPaths::Scenarios) / "PeachResonance.json");
        CHECK(script.data.staging && script.data.staging->glow);
        script.data.staging->shot.eyeHeight = 4.25f;
        script.data.staging->glow->intensity = 3.25f;
        script.data.staging->glow->pulseIntensity = 0.f;
        script.Save(project, ProjectEvents(project));
    }
    const bool editHomecoming = requested == "--mercy-edit";
    if (editHomecoming)
    {
        // テスト用コピーで字幕と境界名を変更し、帰村経路の旧台本への依存を検出する。
        const DefinitionPaths project(assets);
        DirectionDocument document(project, "Village");
        auto data = document.Baseline();
        auto& supper = data.cuts.at("Supper");
        const auto index = std::min<std::size_t>(2, supper.rules.captions.size());
        CHECK(index > 0);
        auto& boundaryName = supper.rules.captions.at(index - 1);
        supper.captionLines.at(index) = "お婆さん「みんな、席についたかい？」";
        auto cue = supper.cues.extract(boundaryName);
        boundaryName = "TableTalk";
        CHECK(!supper.cues.contains(boundaryName));
        cue.key() = boundaryName;
        supper.cues.insert(std::move(cue));
        document.Save(data);
        CHECK(DirectionDocument(project, "Village").Baseline() == data);
    }
    const bool customThresholds = requested == "--battle-thresholds";
    const bool arts = requested == "--battle-arts" || requested == "--battle-arts-evade";
    const bool edge = requested == "--battle-low" || requested == "--battle-high";
    const bool boundary = edge || requested == "--battle-boundaries";
    const bool exerciseArts = arts || customThresholds;
    const bool missingGuard = requested == "--boss-missing-guard";
    auto mode = missingGuard ? std::string_view("--boss") : requested;
    if (editHomecoming)
    {
        mode = "--mercy";
    }
    else if (exerciseArts)
    {
        mode = requested == "--battle-arts-evade" ? "--coast-combat" : "--dawn";
    }
    // 通常の通し試験では作品の HP と遷移率を上書きしない。
    if (edge || exerciseArts)
    {
        const DefinitionPaths project(assets);
        DirectionDocument document(project, "Onigashima");
        auto data = document.Baseline();
        const int percent = mode == "--battle-high" ? 99 : edge ? 1 : 50;
        data.battles.at("Calamity").transitionPercent = customThresholds ? 43 : percent;
        data.battles.at("MagakageBoss").transitionPercent = customThresholds ? 41 : percent;
        document.Save(data);
        CHECK(DirectionDocument(project, "Onigashima").Baseline() == data);
        for (const auto* id : {"Calamity", "CalamityAwakened", "MagakageBoss"})
        {
            const auto file = actorDir / DefinitionPaths::JsonFile(id);
            const auto original = character::ReadCharacter(file);
            auto actor = original;
            actor.parameters.SetInt("maxHp", edge ? 100 : 1200);
            character::SaveCharacter(project, actorDir, actor, &original);
            CHECK(character::ReadCharacter(file).parameters == actor.parameters);
        }
    }
    const bool invalidVillage = mode == "--village-invalid";
    if (invalidVillage)
    {
        const DefinitionPaths project(assets);
        PhaseFile phases;
        phases.Open(project, project.Source(DefinitionPaths::ScenePath("Village", DefinitionPaths::SceneFile::Layout)).parent_path());
        phases.data.phases.at("OldPromise").transitions.front().objective = "Renamed";
        phases.Save(project, ProjectEvents(project));
    }
    const bool immediateEnding = mode == "--ending-immediate";
    const bool nightStart = mode == "--night";
    if (immediateEnding || nightStart)
    {
        const DefinitionPaths project(assets);
        PhaseFile phases;
        phases.Open(project, project.Source(DefinitionPaths::ScenePath("Ending", DefinitionPaths::SceneFile::Layout)).parent_path());
        if (nightStart)
        {
            gear::SceneViewer::Attach(app, app.GetGameFlow());
        }
        if (immediateEnding)
        {
            phases.data.phases.at("Return").events.front().startDelay = 0.f;
        }
        phases.data.phases.at("Night").events.front().startDelay = 0.f;
        phases.Save(project, ProjectEvents(project));
    }
    const bool missingEnding = mode == "--ending-missing";
    if (missingEnding)
    {
        // 一時コピーから終幕の台本だけを外して再生失敗時の復帰を確認する。
        const DefinitionPaths project(assets);
        fs::rename(project.Source("Definitions/Scenarios/Homecoming.json"), temp / "Homecoming.disabled");
    }
    const bool missing = mode == "--mountain-missing";
    const bool defeat = mode == "--mountain-loss";
    const bool draw = mode == "--mountain-draw";
    const bool mountainStart = mode == "--mountain" || missing || defeat || draw;
    if (mountainStart)
    {
        const DefinitionPaths project(assets);
        const auto file = project.Source(DefinitionPaths::ScenePath("Mountain", DefinitionPaths::SceneFile::Layout));
        auto layout = LoadSceneLayout(file.string());
        CHECK(layout && SaveSceneLayout(project, *layout, layout->desc));
        auto saved = LoadSceneLayout(file.string());
        CHECK(saved && saved->desc == layout->desc && saved->desc.grounds.size() == 1 && saved->desc.grounds.front().terrain ==
              "Definitions/Terrain/Mountain.terrain.json");
        if (missing)
        {
            // 一時コピーで生成を抑止し、開戦後のエラー処理を確認する。
            PhaseFile phases;
            phases.Open(project, file.parent_path());
            phases.data.phases.at("MidBoss").spawners.erase("SarukichiBoss");
            phases.Save(project, ProjectEvents(project));
        }
    }
    const int peachCount = mode == "--peach100" ? 100 : 1;
    if (peachCount == 100)
    {
        // Designer と同じ保存 API で一時コピーだけを拡張する。
        const DefinitionPaths project(assets);
        const auto dir = project.Source(DefinitionPaths::ScenePath("Field", DefinitionPaths::SceneFile::Layout)).parent_path();
        auto layout = LoadSceneLayout((dir / "Layout.json").string());
        CHECK(layout);
        auto expanded = layout->desc;
        auto& objects = expanded.staticObjects;
        expanded.dropPools.clear();
        const PlacementDesc peach{.type = "Object/Peach", .onTop = true};
        for (int i = 0; i < peachCount; ++i)
        {
            auto copy = peach;
            copy.targetId = "Peach" + std::to_string(i + 1);
            copy.position = Vector3(4.f + (i%10)*1.5f, 0, (i/10-5)*1.5f);
            objects.push_back(copy);
        }
        CHECK(SaveSceneLayout(project, *layout, expanded));
        PhaseFile phases;
        phases.Open(project, dir);
        CHECK(phases.placements.objectTypes.size() == 101);
        auto& collect = phases.data.phases.at("Exploration");
        CHECK(collect.interactions.size() == 1 && collect.transitions.size() == 1);
        collect.transitions.front().when.filter.erase("dropId");
        collect.transitions.front().when.count = peachCount;
        phases.Save(project, ProjectEvents(project));
    }
    bool selectorCalled = false;
    app.SetInitialSceneSelector([&](const GameFlow& available) {
        CHECK((available.RegisteredSceneIDs() == std::vector<std::string>{
            "Title", "Prologue", "Field", "Snow", "Mountain", "Onigashima", "Ending", "Village", "River", "Coast"}));
        CHECK(available.HasScene("Title") && available.HasScene("Prologue"));
        CHECK(available.HasScene("Field") && available.HasScene("Snow"));
        CHECK(!available.HasScene("Story") && !available.HasScene("FieldGround"));
        selectorCalled = true;
        CHECK(available.HasScene("Mountain"));
        if (missingEnding || immediateEnding || nightStart || mode == "--ending")
        {
            return std::string("Ending");
        }
        return mountainStart ? std::string("Mountain") : std::string{};
    }, nightStart ? "Night" : "");
    CHECK(app.Initialize() && selectorCalled);
    if (nightStart)
    {
        app.SetDeveloperMode(true);
    }
    if (mode == "--village")
    {
        const DefinitionPaths project(assets);
        const DefinitionFiles files(project, DefinitionPaths::Characters);
        for (const auto* id : {"Momotaro", "HisuiCompanion", "InumaruCompanion", "SarukichiCompanion", "Ninja"})
        {
            const auto data = character::ReadCharacterAsset(project, files.Require(id));
            const auto loaded = character::ParseCharacter(character::CharacterJson(data));
            CHECK(loaded.parameters.GetInt("surfaceFootsteps") == 1);
            CHECK(!loaded.footstepSound.empty() && loaded.footstepSound == data.footstepSound);
        }
        for (const auto& pair : onitaiji::sound::kSteps)
        {
            for (const auto path : {pair.left, pair.right})
            {
                const auto [mount, relative] = assets.SplitPath(std::string(path));
                CHECK(assets.GetSoundEffect(mount, relative));
            }
        }
        for (const auto* clip : {"Peach/Appear", "Peach/Get", "Peach/Resonance", "Peach/Life",
                                 "Peach/Memory", "Peach/Purify", "Shrine/Glow", "Shrine/SealBreak",
                                 "Shrine/StoneRise", "Shrine/BlackMark", "Shrine/DarkMist", "Shrine/LanternOut",
                                 "Event/MasterVision", "Event/TabletCrack", "Event/MemoryEnter", "Event/MemoryExit"})
        {
            CHECK(assets.GetSoundEffect(toy::Mount::Definitions, std::string("SE/") + clip + ".wav"));
        }
    }
    if (mode == "--boss")
    {
        // 配布先のマウントから効果音を実際にデコードする。
        for (const auto* clip : {"Battle/PlayerDamage", "Battle/SwordSwingLight", "Battle/SwordSwingHeavy",
                                 "Battle/SwordHitLight", "Battle/SwordHitHeavy", "Companion/InumaruBark",
                                 "Companion/InumaruGrowl", "Companion/InumaruRush", "Companion/HisuiCry",
                                 "Companion/HisuiWing", "Companion/HisuiFeather", "Companion/SarukichiCry",
                                 "Companion/SarukichiStaff", "Enemy/OniRoar", "Enemy/OniSlam", "Enemy/OniStomp",
                                 "Enemy/ShadowSpawn", "Enemy/ShadowVanish", "Enemy/ShadowRevive",
                                 "Enemy/EnemyDefeat", "Enemy/BossDefeat"})
        {
            CHECK(assets.GetSoundEffect(toy::Mount::Definitions, std::string("SE/") + clip + ".wav"));
        }
        const DefinitionPaths project(assets);
        const DefinitionFiles files(project, DefinitionPaths::Characters);
        for (const auto& guardian : onitaiji::kGuardians)
        {
            const auto boss = character::ReadCharacterAsset(project, files.Require(guardian.enemy));
            const auto ally = character::ReadCharacterAsset(project, files.Require(guardian.companion));
            CHECK(ally.scale == boss.scale * .5f);
            CHECK(std::abs(ally.appearance.nameHeight - boss.appearance.nameHeight * .5f) < .001f);
            const auto cameraHeight = [](const auto& data)
            {
                for (const auto& marker : data.markers)
                {
                    if (marker.id == "Camera")
                    {
                        return marker.position[1];
                    }
                }
                throw std::runtime_error("Missing Camera marker");
            };
            CHECK(std::abs(cameraHeight(ally) - cameraHeight(boss) * .5f) < .001f);
        }
    }
    if (mode == "--elders")
    {
        const DefinitionPaths project(assets);
        for (const auto* id : {"Grandfather", "Grandmother"})
        {
            const auto data = character::ReadCharacterAsset(project, DefinitionPaths::Character(id));
            CHECK(character::ValidCharacterModel(app, data));
            const auto [mount, path] = assets.SplitPath(data.model);
            const auto mesh = assets.GetMesh(mount, path);
            const auto& clips = mesh->GetAnimationClips();
            CHECK(clips.size() == 9 && data.motions.custom.size() == 6);
            CHECK(clips.at(data.ResolveMotions().idle).mName == "Idle");
            CHECK(clips.at(data.ResolveMotions().wander).mName == "Walk");
            CHECK(clips.at(data.ResolveMotions().flee).mName == "Run");
            for (const auto& [key, index] : data.motions.custom)
            {
                auto expected = key;
                expected.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(key.front())));
                CHECK(clips.at(index).mName == expected);
            }
            toy::AnimationPlayer player(mesh);
            for (int i = 0; i < static_cast<int>(clips.size()); ++i)
            {
                CHECK(clips.at(i).mDurationSeconds > 0.f);
                player.Play(i);
                // 姿勢はフレーム開始時刻で評価されるため、次の更新で中間姿勢を確認する。
                player.Update(clips.at(i).mDurationSeconds * .5f);
                player.Update(0.f);
                CHECK(!player.Pose().empty());
                CHECK(player.CurrentClip() == i && player.GetNormalizedTime() > .4f);
            }
        }
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Grandparent motions passed" << std::endl;
        return 0;
    }
    onitaiji::StoryProgress sample;
    sample.RestoreActThree();
    sample.RecordPeach(onitaiji::Guardian::Hisui);
    sample.Inspect("BlackPetals");
    const auto saved = sample.Snapshot("Village");
    onitaiji::StoryProgress restored;
    auto savedItems = app.Items();
    savedItems.Clear();
    CHECK(savedItems.Add("Peach", 1));
    const auto slot = temp / "entry.json";
    WriteSave(slot, SaveData{saved, savedItems.Items()});
    savedItems.Clear();
    const auto loadedEntry = ReadSave(slot);
    CHECK(RestoreItems(loadedEntry, savedItems) && savedItems.Count("Peach") == 1);
    CHECK(restored.Restore(loadedEntry.progress) && restored.Snapshot("Village") == saved);
    CHECK(restored.AllPurified() && restored.Inspected("BlackPetals") && restored.ShadowOniDefeated());
    auto& flow = app.GetGameFlow();
    auto* actors = app.GetActorManager();
    const auto messageFrameVisible = [](IScene* scene)
    {
        const auto& images = scene->Hud().Images();
        const auto frame = std::ranges::find(images, "MboxPics", &HudImage::id);
        CHECK(frame != images.end());
        return frame->visible;
    };
    const auto fieldMessage = [actors, messageFrameVisible](IScene* scene)
    {
        CHECK(scene->Hud().Text("Objective")->GetText().find("「") == std::string::npos);
        std::string text;
        for (auto handle : actors->ActorsWith<toy::MessageTextComponent>())
        {
            auto* box = dynamic_cast<toy::MessageBoxActor*>(handle.Resolve());
            if (box && box->IsEnabled())
            {
                CHECK(text.empty() && !box->IsOpen() && !box->IsOnUIStack());
                CHECK(box->GetPosition().x == box->GetRect().pos.x);
                CHECK(box->GetPosition().y == box->GetRect().pos.y);
                auto* body = box->GetComponent<toy::MessageTextComponent>();
                CHECK(body->IsVisible() && body->GetAlphaMultiplier() == 1.f && body->GetPageCount() == 1);
                text = body->GetText();
                std::erase(text, '\n');
            }
        }
        CHECK(messageFrameVisible(scene) == !text.empty());
        return text;
    };
    auto* ui = app.GetUIStack();
    // 本編と同じ順に入力、イベント配送、接地判定、UI 更新を進める。
    float stepTime = .05f;
    const bool checkEndingCamera = mode == "--dawn" || mode == "--coast-combat" || mode == "--mercy";
    std::string lastPhase;
    Vector3 lastEye{};
    int shotFrames{};
    auto step = [&](toy::InputState input = {}) {
        const bool captured = ui->ProcessInput(input);
        if (!captured) flow.ProcessInput(input);
        flow.Update(stepTime);
        if (!ui->IsGamePaused()) app.GetPhysWorld()->Step();
        actors->Update(stepTime,ui->IsGamePaused());
        actors->Finalize();
        if (checkEndingCamera && flow.IsSceneReady() && flow.CurrentScene())
        {
            const auto& phase = flow.CurrentScene()->Phases().Current();
            const auto eye = app.GetRenderer()->GetCameraPosition();
            // 会話終了と次の演出開始の間に、操作用の遠景が一瞬でも入ったら検出する。
            if (phase != lastPhase)
            {
                const bool continuous = phase == "IslandAltarCoreMark" || phase == "IslandAltarCoreOffer" ||
                    phase == "IslandAltarCoreShadowRise" || phase == "IslandAltarFinalBattle" ||
                    phase == "IslandAltarMercyFarewell" || phase == "IslandAltarMercyFarewellGift" ||
                    phase == "IslandAltarMercyFarewellHome" || phase == "VillageReturnFriends" ||
                    phase == "VillageReturnPorchEnd" || phase == "RiverMorningCradle";
                shotFrames = continuous ? 2 : 0;
            }
            if (shotFrames > 0)
            {
                const float distance = (eye - lastEye).Length();
                if (distance >= 3.f)
                {
                    std::cerr << "Camera jump " << lastPhase << " -> " << phase << " distance=" << distance
                              << " from=" << lastEye.x << "," << lastEye.y << "," << lastEye.z
                              << " to=" << eye.x << "," << eye.y << "," << eye.z << std::endl;
                }
                CHECK(distance < 3.f);
                --shotFrames;
            }
            lastPhase = phase;
            lastEye = eye;
        }
    };
    auto ready = [&] {
        for (int i = 0; i < static_cast<int>(6.f / stepTime) && !flow.IsSceneReady(); ++i) step();
        CHECK(flow.IsSceneReady());
    };
    if (missingEnding)
    {
        for (int i = 0; i < 300 && !(flow.IsSceneReady() && flow.CurrentRegisteredID() == "Title"); ++i)
        {
            step();
        }
        CHECK(flow.IsSceneReady() && flow.CurrentRegisteredID() == "Title");
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Ending fallback passed" << std::endl;
        return 0;
    }
    ready();
    const auto pressMenu = [&](toy::Button button)
    {
        step(toy::InputState::FromPressed({button}));
        for (int i = 0; i < 6; ++i)
        {
            step();
        }
    };
    auto confirm = [&] { step(toy::InputState::FromPressed({toy::Button::Confirm})); step(); };
    struct Probe : Prefab { using Prefab::FromActor; };
    // 距離フェード前の表示状態を調べる。カメラが遠いだけでは非表示とみなさない。
    const auto checkHeroBoard = [&](bool visible)
    {
        int found{};
        for (auto handle : actors->ActorsWith<toy::TextBillboardComponent>())
        {
            auto* board = handle.Resolve()->GetComponent<toy::TextBillboardComponent>();
            if (board->GetText() == "桃太郎")
            {
                CHECK(board->IsVisible() == visible);
                ++found;
            }
        }
        CHECK(found == 1);
    };
    auto enemies = [&] {
        std::vector<TargetHandle> result;
        for (auto handle : actors->ActorsWith<toy::ColliderComponent>())
        {
            auto* actor = handle.Resolve();
            if (!actor || !(actor->GetComponent<toy::ColliderComponent>()->GetFlags() & toy::C_ENEMY_TEAM)) continue;
            auto* body = Probe::FromActor(actor);
            if (body && body->IsActive() && !body->IsDefeated()) result.push_back(body->GetTargetHandle());
        }
        return result;
    };
    const auto waitForClones = [&](auto* island)
    {
        for (int frame = 0; frame <= 50; ++frame)
        {
            const auto targets = enemies();
            if (island->Phases().Current() == "IslandAltarFinalClones" && targets.size() == 3 &&
                std::ranges::all_of(targets, [](const auto& handle)
                {
                    const auto* clone = dynamic_cast<const Character*>(handle.Resolve());
                    return clone && clone->DefinitionId() == "MagakageClone";
                }))
            {
                return true;
            }
            if (frame == 50)
            {
                std::cerr << "Clone spawn timeout phase=" << island->Phases().Current()
                          << " enemies=" << targets.size() << std::endl;
                break;
            }
            step();
        }
        return false;
    };
    auto fightClones = [&](auto* island, Character* hero)
    {
        for (int i = 0; i < 1000 && island->Phases().Current() == "IslandAltarFinalClones"; ++i)
        {
            const auto targets = enemies();
            if (!targets.empty() && hero->IsMovable())
            {
                hero->WalkToward(targets.front().Resolve()->GetPosition(), 6.f, stepTime);
            }
            const auto key = i % 90 == 0 ? toy::Button::DPadLeft : toy::Button::East;
            step(i % 6 == 0 ? toy::InputState::FromPressed({toy::Button::L2, key}) : toy::InputState{});
        }
    };
    const auto readSupper = [&]()
    {
        return DirectionDocument(DefinitionPaths(assets), "Village").Baseline().cuts.at("Supper");
    };
    // 字幕の各区間の中央をサンプリングし、無字幕の区間も比較する。
    const auto captionSamples = [&](const CutDesc& cut)
    {
        std::map<int, std::string> subtitles;
        for (std::size_t i = 0; i < cut.captionLines.size(); ++i)
        {
            const auto& times = cut.rules.captions;
            const float begin = i ? cut.cues.at(times[i - 1]) : 0.f;
            const float finish = i < times.size() ? cut.cues.at(times[i]) : cut.Duration();
            const int frame = static_cast<int>(std::lround((begin + finish) * .5f / stepTime));
            if (frame * stepTime > begin && frame * stepTime < finish)
            {
                subtitles.emplace(frame, cut.captionLines[i]);
            }
        }
        return subtitles;
    };
    auto checkReturn = [&](auto* village)
    {
        const auto tableId = readSupper().origin;
        CHECK(village->Phases().Current().starts_with("VillageReturn") && app.Progress().ReturnedFromIsland());
        CHECK(app.Items().Count("Kibidango") == 5);
        if (village->Phases().Current().starts_with("VillageReturnFinal"))
        {
            CHECK(village->PartyMembers().size() == 1);
            CHECK(village->PlacedPrefab("Grandfather").Resolve() && village->PlacedPrefab("Grandmother").Resolve());
            return;
        }
        if (village->Phases().Current() == "VillageReturnNewborn")
        {
            CHECK(village->PlacedPrefab("Grandfather").Resolve() && village->PlacedPrefab("Grandmother").Resolve());
            CHECK(!village->PlacedActor("SwaddledBaby").Resolve()->template GetComponent<toy::MeshComponent>()->IsVisible());
            return;
        }
        if (village->Phases().Current() == "VillageReturnPeach")
        {
            CHECK(app.Progress().VillageEntry() == village->Phases().Current());
            CHECK(village->PlacedPrefab("Grandfather").Resolve() && village->PlacedPrefab("Grandmother").Resolve());
            CHECK(village->PartyMembers().size() == 1 && !village->PlacedPrefab("ReturningMaster").Resolve());
            CHECK(village->PlacedActor("CarriedPeach").Resolve()->template GetComponent<toy::MeshComponent>()->IsVisible());
            return;
        }
        if (village->Phases().Current().starts_with("VillageReturnMorning"))
        {
            const bool walking = village->Phases().Current() == "VillageReturnMorningWalk";
            const bool alone = walking || village->Phases().Current() == "VillageReturnMorningAlone";
            CHECK(app.GetTimeOfDaySystem()->GetHour() == 6 && village->GetEnvironment()->PresetID() == "Dawn");
            CHECK(bool(village->PlacedPrefab("ReturningMaster").Resolve()) == walking);
            for (const auto* id : {"InumaruCompanion", "FlyingHisui", "RunningSarukichi"})
            {
                CHECK(bool(village->PlacedPrefab(id).Resolve()) == !alone);
            }
            return;
        }
        if (village->Phases().Current().starts_with("VillageReturnPorch"))
        {
            CHECK(app.GetTimeOfDaySystem()->GetHour() == 21);
            CHECK(village->GetEnvironment()->PresetID() == "Moonlight");
            CHECK(village->PlacedPrefab("ReturningMaster").Resolve());
            CHECK(!village->PlacedPrefab("Grandfather").Resolve() && !village->PlacedPrefab("Grandmother").Resolve());
            CHECK(!village->PlacedActor(tableId.c_str()).Resolve()->template GetComponent<toy::MeshComponent>()->IsVisible());
            return;
        }
        auto members = village->PartyMembers();
        CHECK(members.size() == 4);
        auto* dog = toy::kit::party::FindByDefinition(members, "InumaruCompanion");
        CHECK(dog && dog == village->PlacedPrefab("VillageGuard").Resolve());
        const auto key = toy::kit::party::TargetKey(dog->GetTargetHandle());
        CHECK(toy::kit::party::FindTarget(members, key) == dog);
        std::erase_if(members, [dog](const auto& handle)
        {
            return handle.Resolve() == dog;
        });
        CHECK(!toy::kit::party::FindTarget(members, key));
        const bool supper = village->Phases().Current().starts_with("VillageReturnSupper");
        for (const auto* id : {tableId.c_str(), "RiceBowl", "RasetsumaruBowl"})
        {
            auto* prop = village->PlacedActor(id).Resolve();
            CHECK(prop && prop->template GetComponent<toy::MeshComponent>()->IsVisible() == supper);
        }
        for (const auto* id : {"Grandmother", "Grandfather", "ReturningMaster", "VillageGuard", "VillageHisui", "VillageSarukichi"})
        {
            CHECK(village->PlacedPrefab(id).Resolve());
        }
    };
    auto chooseMercy = [&](auto* island)
    {
        CHECK(enemies().size() == 1);
        enemies().front().Resolve()->ReceiveHit({{"damage", 9999}});
        for (int i = 0; i < 200 && island->Phases().Current() != "IslandAltarMercyChoice"; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "IslandAltarMercyChoice");
        CHECK(enemies().empty() && !island->Hud().Gauge("BossHP")->IsVisible());
        CHECK(app.GetCameraManager()->HasTemporaryView() && !island->AllowsPause());
        auto* hero = dynamic_cast<Character*>(island->PartyMembers().front().Resolve());
        auto* shadow = island->PlacedPrefab("Magakage").Resolve();
        CHECK(shadow);
        const auto checkGrounded = [&](const Prefab& body)
        {
            const auto feet = body.GetPosition();
            toy::GroundHit ground;
            CHECK(app.GetPhysWorld()->Terrain().HighestAt(feet, ground));
            CHECK(std::abs(feet.y - ground.y) < .01f);
        };
        checkGrounded(*hero);
        checkGrounded(*shadow);
        const auto* motion = hero->MotionPlayer();
        CHECK(motion->CurrentClip() == motion->Find("Armature_RPG|pumpSS") && motion->IsPaused());
        const float held = motion->GetNormalizedTime();
        for (int i = 0; i < 120; ++i)
        {
            step();
        }
        step(toy::InputState::FromPressed({toy::Button::L2, toy::Button::South}));
        step();
        CHECK(island->Phases().Current() == "IslandAltarMercyChoice" && motion->GetNormalizedTime() == held);
        confirm();
        for (int i = 0; i < 130; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "IslandAltarMercySheathe" && !hero->IsAttacking());
        checkGrounded(*hero);
        checkGrounded(*shadow);
        CHECK(motion->CurrentClip() == motion->Find("Armature_RPG|sheathe") && motion->GetNormalizedTime() > .99f);
        auto* mark = island->PlacedActor("HandMark").Resolve()->template GetComponent<toy::MeshComponent>();
        CHECK(mark->IsVisible() && mark->GetToon());
        for (int i = 0; i < 240 && island->Phases().Current() == "IslandAltarMercySheathe"; ++i)
        {
            confirm();
        }
        CHECK(island->Phases().Current() == "IslandAltarMercyRelease" && mark->IsVisible());
        auto* skin = shadow->GetActorHandle().Resolve()->template GetComponent<toy::SkeletalMeshComponent>();
        for (float time = 0.f; time < 1.2f; time += stepTime)
        {
            step();
        }
        CHECK(skin->GetOpacity() > 0.f && skin->GetOpacity() < 1.f && mark->IsVisible());
        CHECK(skin->GetToon() && skin->GetContourFactor() == 1.035f);
        CHECK(skin->GetContourColor() == Vector3(1.f, .72f, .35f));
        for (float time = 0.f; time < 5.f; time += stepTime)
        {
            step();
        }
        CHECK(!mark->IsVisible() && skin->GetOpacity() == 0.f && enemies().empty());
        for (int i = 0; i < 40; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "IslandAltarMercyFarewell" && !mark->IsVisible());
        checkHeroBoard(false);
        CHECK(!island->PlacedPrefab("Magakage").Resolve());
        for (int i = 0; i < 350 && island->Phases().Current() == "IslandAltarMercyFarewell"; ++i)
        {
            confirm();
        }
        CHECK(island->Phases().Current() == "IslandAltarMercyFarewellFade");
        auto* soul = island->PlacedPrefab("RasetsumaruSpirit").Resolve();
        CHECK(soul);
        auto* glow = soul->GetActorHandle().Resolve()->template GetComponent<toy::SkeletalMeshComponent>();
        const float startOpacity = glow->GetOpacity();
        for (int i = 0; i < 50; ++i)
        {
            step();
        }
        CHECK(glow->GetOpacity() > 0.f && glow->GetOpacity() < startOpacity);
        for (int i = 0; i < 90; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "IslandAltarMercyFarewellEnd");
        CHECK(!island->PlacedPrefab("RasetsumaruSpirit").Resolve() && island->PlacedPrefab("AltarMaster").Resolve());
        CHECK(!mark->IsVisible() && enemies().empty() && app.GetCameraManager()->HasTemporaryView());
        CHECK(app.Items().Count("Kibidango") == 6);
        for (int i = 0; i < 210; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "IslandAltarMercyFarewellGift" && app.Items().Count("Kibidango") == 5);
        for (int i = 0; i < 350 && island->Phases().Current() == "IslandAltarMercyFarewellGift"; ++i)
        {
            confirm();
        }
        CHECK(island->Phases().Current() == "IslandAltarMercyFarewellHome");
        for (int i = 0; i < 300 && flow.CurrentRegisteredID() != "Village"; ++i)
        {
            step();
        }
        ready();
        CHECK(flow.CurrentRegisteredID() == "Village");
        auto* village = flow.CurrentScene();
        checkReturn(village);
        for (const auto* phase : {"VillageReturn", "VillageReturnFriends"})
        {
            CHECK(village->Phases().Current() == phase);
            for (int i = 0; i < 400 && village->Phases().Current() == phase; ++i)
            {
                confirm();
            }
        }
        step();
        CHECK(village->Phases().Current() == "VillageReturnRest");
        CHECK(!ui->IsGamePaused() && app.GetCameraManager()->HasTemporaryView());
        checkReturn(village);
        const auto supperCut = readSupper();
        const auto subtitles = captionSamples(supperCut);
        const auto& tableId = supperCut.origin;
        const auto& petalId = supperCut.parallel.at("Petal").target;
        for (int i = 0; i < 300 && village->Phases().Current() == "VillageReturnRest"; ++i)
        {
            step();
        }
        step();
        CHECK(village->Phases().Current() == "VillageReturnSupper");
        for (const auto* id : {"PlayerHP", "InumaruHP", "HisuiHP", "SarukichiHP"})
        {
            CHECK(!village->Hud().Gauge(id)->IsVisible());
        }
        checkReturn(village);
        CHECK(app.GetCameraManager()->HasTemporaryView() && !village->AllowsPause());
        const auto center = village->PlacedActor(tableId.c_str()).Resolve()->GetPosition();
        const auto bowl = village->PlacedActor("RasetsumaruBowl").Resolve()->GetPosition();
        CHECK(bowl.z > center.z && bowl.y == center.y);
        for (const auto* id : {"Grandmother", "Grandfather", "ReturningMaster", "VillageGuard", "VillageHisui", "VillageSarukichi"})
        {
            const auto seat = village->PlacedPrefab(id).Resolve()->GetPosition();
            CHECK((seat - center).Length() < 4.f && (seat - bowl).Length() > 1.5f);
        }
        auto* petal = village->PlacedActor(petalId.c_str()).Resolve();
        CHECK(petal);
        auto* mesh = petal->GetComponent<toy::MeshComponent>();
        const auto rest = petal->GetPosition();
        auto steamCount = [&]
        {
            int count{};
            for (auto handle : actors->ActorsWith<toy::ParticleComponent>())
            {
                auto* actor = handle.Resolve();
                if (actor && actor->GetActorID() == "BowlSteam")
                {
                    auto* steam = actor->GetComponent<toy::ParticleComponent>();
                    CHECK(steam->Emitter().Emitting());
                    CHECK((steam->GetEmitterPosition() - bowl - Vector3(0, .59f, 0)).Length() < .01f);
                    ++count;
                }
            }
            return count;
        };
        CHECK(!mesh->IsVisible() && steamCount() == 0);
        const auto [fall, land] = supperCut.Interval("Petal");
        const auto frameAt = [&](float seconds) { return static_cast<int>(std::lround(seconds / stepTime)); };
        for (int frame = 1; frame < frameAt(supperCut.Duration()) - 3; ++frame)
        {
            step();
            // 入場直後に 1 フレーム進めている。
            if (subtitles.contains(frame + 1))
            {
                CHECK(fieldMessage(village) == subtitles.at(frame + 1));
            }
            if (frame == frameAt((fall + land) * .5f))
            {
                CHECK(mesh->IsVisible() && petal->GetPosition().y > rest.y + .5f);
            }
            if (frame == frameAt(land) + 2)
            {
                CHECK(petal->GetPosition() == rest);
            }
            if (frame == frameAt(supperCut.cues.at("Steam")) - 4)
            {
                CHECK(steamCount() == 0);
            }
        }
        CHECK(mesh->IsVisible() && petal->GetPosition() == rest && steamCount() == 1);
        for (int i = 0; i < 180 && village->Phases().Current() != "VillageReturnPorch"; ++i)
        {
            step();
        }
        CHECK(village->Phases().Current() == "VillageReturnPorch");
        for (int i = 0; i < 65; ++i)
        {
            step();
        }
        checkReturn(village);
        CHECK(steamCount() == 0 && !mesh->IsVisible() && ui->IsGamePaused());
        for (int i = 0; i < 420 && village->Phases().Current() == "VillageReturnPorch"; ++i)
        {
            confirm();
        }
        step();
        CHECK(village->Phases().Current() == "VillageReturnPorchEnd");
        CHECK(!ui->IsGamePaused() && app.GetCameraManager()->HasTemporaryView());
        for (int i = 0; i < 145; ++i)
        {
            step();
        }
        CHECK(village->Phases().Current() == "VillageReturnMorning" && ui->IsGamePaused());
        checkReturn(village);
        for (int i = 0; i < 420 && village->Phases().Current() == "VillageReturnMorning"; ++i)
        {
            confirm();
        }
        CHECK(village->Phases().Current() == "VillageReturnMorningSendoff");
        checkReturn(village);
        for (int i = 0; i < 300; ++i)
        {
            step();
            if (i == 36)
            {
                CHECK(village->PlacedPrefab("FlyingHisui").Resolve()->GetPosition().y > 4.f);
            }
            if (i == 110)
            {
                CHECK(village->PlacedPrefab("RunningSarukichi").Resolve()->GetPosition().x > 4.f);
            }
            if (i == 182)
            {
                auto* friendDog = village->PlacedPrefab("InumaruCompanion").Resolve();
                CHECK(friendDog->GetPosition().z > 18.f && friendDog->GetForward().z < 0.f);
            }
        }
        CHECK(village->Phases().Current() == "VillageReturnMorningAlone");
        CHECK(village->PartyMembers().size() == 1 && app.GetCameraManager()->HasTemporaryView());
        checkReturn(village);
        for (int i = 0; i < 75; ++i)
        {
            step();
        }
        CHECK(village->Phases().Current() == "VillageReturnMorningWalk");
        CHECK(!app.GetCameraManager()->HasTemporaryView() && village->AllowsPause());
        checkReturn(village);
        auto walkForward = [&](auto* walker)
        {
            const auto start = walker->GetPosition();
            for (int i = 0; i < 12; ++i)
            {
                step(toy::InputState::FromPressed({toy::Button::LeftStickUp}));
            }
            CHECK(walker->GetPosition().z < start.z - .5f);
        };
        auto* walker = village->PartyMembers().front().Resolve();
        walkForward(walker);
        step();
        walker->SetPosition(Vector3(0, 0, -14));
        step();
        CHECK(flow.IsSceneReady() && flow.CurrentScene() == village);
        walker->SetPosition(Vector3(0, 0, -25));
        step();
        step();
        ready();
        auto* stream = dynamic_cast<onitaiji::RiverScene*>(flow.CurrentScene());
        CHECK(stream && stream->Phases().Current() == "RiverMorning");
        CHECK(stream->PartyMembers().size() == 1 && !stream->PlacedPrefab("InumaruCompanion").Resolve());
        auto* riverPeach = stream->PlacedActor("RiverPeach").Resolve()->GetComponent<toy::MeshComponent>();
        CHECK(!riverPeach->IsVisible() && riverPeach->GetToon());
        CHECK(app.Progress().ReturnedFromIsland() && app.GetTimeOfDaySystem()->GetHour() == 6);
        walkForward(stream->PartyMembers().front().Resolve());
        CHECK(stream->Phases().Current() == "RiverMorning");
        auto* plain = stream->PlacedActor("MemoryPeach").Resolve();
        auto* marked = stream->PlacedActor("RiverPeach").Resolve();
        CHECK(plain && !plain->GetComponent<toy::MeshComponent>()->IsVisible());
        for (int i = 0; i < 45 && stream->Phases().Current() == "RiverMorning"; ++i)
        {
            step(toy::InputState::FromPressed({toy::Button::LeftStickUp}));
        }
        CHECK(stream->Phases().Current() == "RiverMorningDrift");
        step();
        CHECK(app.GetCameraManager()->HasTemporaryView());
        CHECK(plain->GetComponent<toy::MeshComponent>()->IsVisible() && plain->GetPosition().x < -15.f);
        bool passedMidstream{};
        for (int i = 0; i < 250 && stream->Phases().Current() == "RiverMorningDrift"; ++i)
        {
            step();
            CHECK(!marked->GetComponent<toy::MeshComponent>()->IsVisible());
            const auto x = plain->GetPosition().x;
            passedMidstream |= x > -10.f && x < -5.f;
        }
        CHECK(passedMidstream && !app.GetCameraManager()->HasTemporaryView());
        CHECK(stream->Phases().Current() == "RiverMorningPeach");
        CHECK(std::abs(plain->GetPosition().x) < .2f && std::abs(plain->GetPosition().y + 1.f) < .2f);
        confirm();
        CHECK(stream->Phases().Current() == "RiverMorningPeach");
        for (int i = 0; i < 12; ++i)
        {
            step(toy::InputState::FromPressed({toy::Button::LeftStickUp}));
        }
        step();
        CHECK(stream->Hud().Text("InteractionHint")->IsVisible());
        confirm();
        CHECK(stream->Phases().Current() == "RiverMorningCradle");
        for (int i = 0; i < 140; ++i)
        {
            step();
            if (i == 25)
            {
                CHECK(fieldMessage(stream).find("泣き声") != std::string::npos);
            }
        }
        CHECK(app.GetCameraManager()->HasTemporaryView());
        CHECK(plain->GetPosition().y > 1.f && plain->GetScale() < 1.f);
        CHECK(!marked->GetComponent<toy::MeshComponent>()->IsVisible());
        for (int i = 0; i < 80 && flow.IsSceneReady() && flow.CurrentRegisteredID() == "River"; ++i)
        {
            step();
        }
        ready();
        auto* home = flow.CurrentScene();
        CHECK(home && home->Phases().Current() == "VillageReturnPeach");
        checkReturn(home);
        auto* carried = home->PlacedActor("CarriedPeach").Resolve();
        const float startZ = carried->GetPosition().z;
        for (int i = 0; i < 145; ++i)
        {
            step();
            const auto delta = carried->GetPosition() - home->PartyMembers().front().Resolve()->GetPosition();
            CHECK(delta.y > 1.f && delta.y < 1.5f && delta.z > .5f && delta.z < .9f);
        }
        CHECK(carried->GetPosition().z > startZ + 5.f);
        CHECK(fieldMessage(home).find("この桃") != std::string::npos);
        auto visible = [&](const char* id)
        {
            return home->PlacedActor(id).Resolve()->GetComponent<toy::MeshComponent>()->IsVisible();
        };
        bool memory{};
        bool opening{};
        for (int i = 0; i < 465; ++i)
        {
            step();
            memory |= fieldMessage(home).find("川で拾った桃") != std::string::npos;
            opening |= visible("PeachLeft") && visible("PeachRight") && !visible("CarriedPeach");
        }
        CHECK(home->Phases().Current() == "VillageReturnNewborn" && memory && opening);
        CHECK(visible("SwaddledBaby") && !visible("CarriedPeach") && !visible("PeachLeft") && !visible("PeachRight"));
        auto advance = [&](int frames)
        {
            for (int i = 0; i < frames; ++i)
            {
                step();
            }
        };
        advance(65);
        CHECK(home->Phases().Current() == "VillageReturnFinalHorns" && visible("LittleHorns"));
        advance(260);
        CHECK(home->Phases().Current() == "VillageReturnFinalChoice");
        advance(70);
        CHECK(home->Hud().Text("Objective")->GetText().find("抱きしめる") != std::string::npos);
        confirm();
        advance(45);
        CHECK(home->Phases().Current() == "VillageReturnFinalEmbrace");
        CHECK(home->PlacedActor("SwaddledBaby").Resolve()->GetPosition().z < 3.6f);
        advance(155);
        CHECK(home->Phases().Current() == "VillageReturnFinalMemory" && visible("LittleFingers"));
        advance(330);
        CHECK(visible(petalId.c_str()) && !visible("LittleFingers"));
        advance(135);
        CHECK(home->Phases().Current() == "VillageReturnFinalTeacher");
        CHECK(home->PlacedPrefab("ReturningMaster").Resolve()->GetPosition().x > -2.f);
        CHECK(visible("SwaddledBaby") && visible(petalId.c_str()));
        advance(330);
        CHECK(home->Phases().Current() == "VillageReturnFinalName");
        advance(325);
        CHECK(fieldMessage(home).find("名前は") != std::string::npos);
        advance(80);
        CHECK(home->Phases().Current() == "VillageReturnFinalCredits");
        CHECK(home->PlacedPrefab("InumaruCompanion").Resolve()->GetPosition().y > 100.f);
        advance(845);
        CHECK(home->Phases().Current() == "VillageReturnFinalSpring");
        CHECK(!visible("SwaddledBaby") && !visible("LittleHorns"));
        advance(75);
        CHECK(fieldMessage(home).find("お稽古") != std::string::npos);
        advance(630);
        CHECK(home->Phases().Current() == "VillageReturnFinalTale" && ui->IsGamePaused());
        for (int i = 0; i < 200 && home->Phases().Current() == "VillageReturnFinalTale"; ++i)
        {
            confirm();
        }
        CHECK(home->Phases().Current() == "VillageReturnFinalAct");
        advance(145);
        CHECK(home->Phases().Current() == "VillageReturnFinalEnd");
        advance(100);
        ready();
        CHECK(flow.CurrentRegisteredID() == "Title" && !app.GetCameraManager()->HasTemporaryView());
    };
    if (mode == "--arrival-duration")
    {
        const DefinitionPaths project(assets);
        DirectionDocument document(project, "Village");
        auto data = document.Baseline();
        data.cuts.at("Hisui").shots.front().duration = 6.f;
        document.Save(data);
        CHECK(flow.RequestPhaseStart("Village", "FirstWaveCleared"));
        ready();
        for (int frame = 0; frame < 100; ++frame)
        {
            step();
        }
        CHECK(!ui->IsGamePaused() && app.GetCameraManager()->HasTemporaryView());
        for (int frame = 0; frame < 30 && !ui->IsGamePaused(); ++frame)
        {
            step();
        }
        CHECK(ui->IsGamePaused());
        app.Shutdown();
        fs::remove_all(temp);
        return 0;
    }
    if (mode == "--camera-busy")
    {
        CHECK(flow.RequestPhaseStart("Village", "OldPromise"));
        ready();
        auto* camera = app.GetCameraManager();
        const auto view = camera->BeginTemporaryView(Vector3(0, 4, 8), Vector3::Zero, 0.f);
        CHECK(view);
        for (int frame = 0; frame < 100; ++frame)
        {
            step();
        }
        CHECK(flow.CurrentScene()->AllowsPause());
        CHECK(camera->CancelTemporaryView(view));
        app.Shutdown();
        fs::remove_all(temp);
        return 0;
    }
    if (mode == "--coast-cuts")
    {
        const DefinitionPaths project(assets);
        for (const auto* scene : {"Village", "Coast", "River"})
        {
            DirectionDocument document(project, scene);
            auto data = document.Baseline();
            if (std::string_view(scene) == "River")
            {
                data.cuts.at("Release").shots.front().tracking->leadZ = 1.2f;
                data.cuts.at("Release").shots.back().blend = 2.f;
            }
            document.Save(data);
            CHECK(DirectionDocument(project, scene).Baseline() == data);
        }
        const auto start = [&](const char* scene, const char* phase, int frames)
        {
            CHECK(flow.RequestPhaseStart(scene, phase));
            ready();
            for (int frame = 0; frame < frames; ++frame)
            {
                step();
            }
            CHECK(flow.CurrentScene()->Phases().Current() == phase);
        };
        start("River", "Release", 0);
        const auto release = DirectionDocument(project, "River").Baseline().cuts.at("Release");
        const auto layout = LoadSceneLayout(project.Source(DefinitionPaths::ScenePath("River", DefinitionPaths::SceneFile::Layout)).string());
        CHECK(layout);
        for (int frame = 1; frame <= 80; ++frame)
        {
            step();
            if (frame == 10 || frame == 40 || frame == 60 || frame == 80)
            {
                auto preview = toy::kit::gear::DirectionPreview::ViewAt(release, Vector3::Zero,
                    Matrix4::Identity, frame * stepTime, &layout->desc);
                preview.Invert();
                CHECK((app.GetRenderer()->GetCameraPosition() - preview.GetTranslation()).Length() < .01f);
                CHECK(Vector3::Dot(app.GetRenderer()->GetInvViewMatrix().GetZAxis(), preview.GetZAxis()) > .99999f);
            }
        }
        start("Village", "VillageDawn", 40);
        CHECK(app.Items().Count("Kibidango") == 0);
        start("Village", "VillageDeparture", 20);
        CHECK(!app.GetCameraManager()->HasTemporaryView());
        start("Coast", "BlackTide", 80);
        CHECK(app.GetCameraManager()->HasTemporaryView());
        start("Coast", "ShoreClear", 135);
        CHECK(!app.GetCameraManager()->HasTemporaryView());
        start("Coast", "Sailing", 110);
        CHECK(app.GetCameraManager()->HasTemporaryView());
        start("Coast", "Shore", 100);
        CHECK(!app.GetCameraManager()->HasTemporaryView());
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Coast cuts passed" << std::endl;
        return 0;
    }
    if (mode == "--island-cuts")
    {
        const DefinitionPaths project(assets);
        DirectionDocument document(project, "Onigashima");
        const auto data = document.Baseline();
        document.Save(data);
        CHECK(DirectionDocument(project, "Onigashima").Baseline() == data);
        const auto start = [&](const char* phase)
        {
            CHECK(flow.RequestPhaseStart("Onigashima", phase));
            ready();
            CHECK(flow.CurrentScene()->Phases().Current() == phase);
        };
        const auto advance = [&](int frames)
        {
            for (int frame = 0; frame < frames; ++frame)
            {
                step();
            }
        };
        start("Landing");
        advance(66);
        CHECK(app.GetCameraManager()->HasTemporaryView());
        start("IslandGateOpening");
        advance(75);
        CHECK(flow.CurrentScene()->Phases().Current() == "IslandGateOpen");
        CHECK(!app.GetCameraManager()->HasTemporaryView());
        start("IslandAltarRupture");
        const auto* environment = app.GetEnvironmentSystem();
        CHECK(environment->Settings().weather.type == toy::WeatherType::STORM);
        CHECK(!environment->Settings().weather.overlay);
        CHECK(environment->State().dome.lightning == .8f);
        advance(239);
        CHECK(flow.CurrentScene()->Phases().Current() == "IslandAltarCalamity");
        CHECK(app.GetCameraManager()->HasTemporaryView());
        start("IslandAltarCoreMark");
        advance(65);
        start("IslandAltarMercyChoice");
        CHECK(environment->Settings().weather.type == toy::WeatherType::CLEAR);
        CHECK(environment->State().dome.lightning == 0.f);
        advance(130);
        CHECK(flow.CurrentScene()->Phases().Current() == "IslandAltarMercyChoice");
        CHECK(app.GetCameraManager()->HasTemporaryView());
        confirm();
        advance(4);
        CHECK(flow.CurrentScene()->Phases().Current() == "IslandAltarMercySheathe");
        start("IslandAltarMercyFarewellGift");
        advance(22);
        CHECK(app.Items().Count("Kibidango") == 6);
        start("IslandAltarMercyFarewellGift");
        advance(25);
        CHECK(app.Items().Count("Kibidango") == 6);
        advance(20);
        CHECK(app.Items().Count("Kibidango") == 5);
        advance(25);
        CHECK(app.Items().Count("Kibidango") == 5 && ui->IsGamePaused());
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Island cuts passed" << std::endl;
        return 0;
    }
    if (mode == "--finale")
    {
        const DefinitionPaths project(assets);
        for (const auto* id : {"River", "Village"})
        {
            DirectionDocument document(project, id);
            const auto data = document.Baseline();
            document.Save(data);
            CHECK(DirectionDocument(project, id).Baseline() == data);
        }
        const auto village = DirectionDocument(project, "Village").Baseline();
        CHECK(village.cuts.at("FinalCredits").Duration() == 42.f);
        CHECK(village.cuts.at("FinalSpring").Duration() == 36.f);
        const auto advance = [&](int frames)
        {
            for (int i = 0; i < frames; ++i)
            {
                step();
            }
        };
        CHECK(flow.RequestPhaseStart("River", "RiverMorningDrift"));
        ready();
        advance(60);
        CHECK(app.GetCameraManager()->HasTemporaryView());
        CHECK(flow.RequestPhaseStart("River", "RiverMorningPeach"));
        ready();
        advance(30);
        CHECK(!app.GetCameraManager()->HasTemporaryView());
        CHECK(flow.CurrentScene()->Phases().Current() == "RiverMorningPeach");
        // 歩き出しだけを遅らせ、差し出す区間から歩行時間を逆算していないことを確認する。
        DirectionDocument edit(project, "Village");
        auto draft = edit.Baseline();
        auto& peach = draft.cuts.at("Peach");
        peach.parallel.at("Walk").begin = "WalkStart";
        peach.cues["WalkStart"] = 2.f;
        edit.Save(draft);
        CHECK(flow.RequestPhaseStart("Village", "VillageReturnPeach"));
        ready();
        const auto actor = flow.CurrentScene()->PartyMembers().front();
        const auto start = actor.Resolve()->GetPosition();
        advance(20);
        CHECK((actor.Resolve()->GetPosition() - start).Length() < .01f);
        advance(50);
        CHECK(actor.Resolve()->GetPosition().z > start.z + 2.f);
        for (const auto* phase : {"VillageReturnNewborn", "VillageReturnFinalMemory"})
        {
            CHECK(flow.RequestPhaseStart("Village", phase));
            ready();
            advance(90);
            CHECK(flow.CurrentScene()->GetPostEffect().Current().stage0.type == toy::PostEffectType::Sepia);
        }
        CHECK(flow.RequestPhaseStart("Village", "VillageReturnFinalChoice"));
        ready();
        CHECK(!flow.CurrentScene()->GetPostEffect().HasPostEffectOverride());
        confirm();
        advance(36);
        CHECK(flow.CurrentScene()->Phases().Current() == "VillageReturnFinalChoice");
        step(toy::InputState::FromPressed({toy::Button::L2, toy::Button::South}));
        CHECK(flow.CurrentScene()->Phases().Current() == "VillageReturnFinalChoice");
        confirm();
        advance(8);
        CHECK(flow.CurrentScene()->Phases().Current() == "VillageReturnFinalEmbrace");
        CHECK(flow.RequestPhaseStart("Village", "VillageReturnFinalCredits"));
        ready();
        const auto scenery = [&](const std::string& path, bool toon)
        {
            const auto [mount, relative] = assets.SplitPath("Definitions/" + path + ".glb");
            const auto model = assets.GetMesh(mount, relative);
            CHECK(model);
            toy::ActorHandle found{};
            for (const auto& handle : actors->ActorsWith<toy::MeshComponent>())
            {
                auto* actor = handle.Resolve();
                auto* visual = actor ? actor->GetComponent<toy::MeshComponent>() : nullptr;
                if (visual && visual->GetMesh() == model)
                {
                    CHECK(visual->GetToon() == toon);
                    found = handle;
                }
            }
            CHECK(found.Resolve());
            return found;
        };
        advance(30);
        const auto hill = scenery("Objects/SummerHill", true);
        advance(120);
        CHECK(!hill.Resolve());
        scenery("Terrain/Snow", false);
        scenery("Objects/FrostCedar", true);
        advance(680);
        CHECK(flow.CurrentScene()->Phases().Current() == "VillageReturnFinalCredits");
        advance(15);
        CHECK(flow.CurrentScene()->Phases().Current() == "VillageReturnFinalSpring");
        scenery("Objects/OniChild", true);
        scenery("Objects/TeaCup", true);
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Finale passed" << std::endl;
        return 0;
    }
    if (mode == "--sendoff")
    {
        // 退場中の直接再開始でも前の台本から完了が届かないことを確認する。
        for (int frames : {180, 280})
        {
            CHECK(flow.RequestPhaseStart("Village", "VillageReturnMorningSendoff"));
            ready();
            auto* village = flow.CurrentScene();
            for (int frame = 0; frame < frames; ++frame)
            {
                step();
                if (frame == 40)
                {
                    CHECK(village->PlacedPrefab("FlyingHisui").Resolve()->GetPosition().y > 4.f);
                }
                if (frame == 110)
                {
                    CHECK(village->PlacedPrefab("RunningSarukichi").Resolve()->GetPosition().x > 4.f);
                }
                if (frame == 175)
                {
                    CHECK(village->PlacedPrefab("InumaruCompanion").Resolve()->GetForward().z < 0.f);
                }
            }
        }
        auto* village = flow.CurrentScene();
        step();
        CHECK(village->Phases().Current() == "VillageReturnMorningAlone");
        CHECK(app.GetCameraManager()->HasTemporaryView());
        for (int frame = 0; frame < 75; ++frame)
        {
            step();
        }
        CHECK(village->Phases().Current() == "VillageReturnMorningWalk" && village->AllowsPause());
        CHECK(!app.GetCameraManager()->HasTemporaryView());
        auto* walker = village->PartyMembers().front().Resolve();
        const auto start = walker->GetPosition();
        for (int frame = 0; frame < 12; ++frame)
        {
            step(toy::InputState::FromPressed({toy::Button::LeftStickUp}));
        }
        CHECK(walker->GetPosition().z < start.z - .5f);
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Sendoff passed" << std::endl;
        return 0;
    }
    if (mode == "--supper" || mode == "--supper-edit" || mode == "--supper-single")
    {
        const DefinitionPaths project(assets);
        DirectionDocument document(project, "Village");
        auto data = document.Baseline();
        if (mode != "--supper")
        {
            // 編集はテスト用コピーに限定し、参照切れがあれば元のファイルを保持する。
            const auto& petalId = data.cuts.at("Supper").parallel.at("Petal").target;
            auto broken = data;
            broken.cuts.at("Supper").parallel.at("Petal").target = "MissingPetal";
            try
            {
                document.Save(broken);
                CHECK(false);
            }
            catch (const std::invalid_argument&)
            {
            }
            CHECK(!document.ChangedOnDisk());
            const auto path = project.Source(DefinitionPaths::ScenePath("Village", DefinitionPaths::SceneFile::Layout));
            const auto layout = LoadSceneLayout(path.string());
            CHECK(layout);
            auto removed = layout->desc;
            std::erase_if(removed.staticObjects, [&](const auto& item) { return item.targetId == petalId; });
            CHECK(!SaveSceneLayout(project, *layout, removed));
            CHECK(LoadSceneLayout(path.string())->sourceJson == layout->sourceJson);
            // 外部編集で参照が切れた状態をテスト用コピーに作り、配置側から修復する。
            const auto direction = project.Source(DefinitionPaths::ScenePath("Village", DefinitionPaths::SceneFile::Direction));
            const auto backup = direction.string() + ".bak";
            fs::rename(direction, backup);
            // カットを参照するフェーズだけが残った状態でも保存を拒否する。
            CHECK(!SaveSceneLayout(project, *layout, removed));
            const auto phases = project.Source(DefinitionPaths::ScenePath("Village", DefinitionPaths::SceneFile::Phases));
            const auto phaseBackup = phases.string() + ".bak";
            fs::rename(phases, phaseBackup);
            const bool saved = SaveSceneLayout(project, *layout, removed);
            fs::rename(phaseBackup, phases);
            fs::rename(backup, direction);
            CHECK(saved);
            const auto damaged = LoadSceneLayout(path.string());
            CHECK(damaged);
            try
            {
                DirectionDocument strict(project, "Village");
                CHECK(false);
            }
            catch (const std::invalid_argument&)
            {
            }
            CHECK(DirectionDocument(project, "Village", DirectionDocument::LoadMode::Edit).Baseline() == data);
            CHECK(SaveSceneLayout(project, *damaged, layout->desc));
            CHECK(DirectionDocument(project, "Village").Baseline() == data);
            auto& supper = data.cuts.at("Supper");
            if (mode == "--supper-single")
            {
                const float duration = supper.Duration() - supper.LeadIn();
                supper.shots.resize(1);
                supper.shots.front().duration = duration;
            }
            // 全キューを同じ幅だけずらし、短い区間や同時刻の効果の順序も維持する。
            supper.captionLines.at(1) = "犬丸「おいしそう！」";
            supper.shots.front().duration += .5f;
            for (auto& [name, time] : supper.cues)
            {
                if (name != supper.rules.leadInCue)
                {
                    time += .5f;
                }
            }
            auto& edited = supper.shots.back();
            edited.eye = {1.25f, 1.8f, 4.8f};
            edited.target = {.2f, .55f, 2.04f};
            edited.blend = std::min(edited.duration, 1.5f);
            if (supper.shots.size() > 1)
            {
                supper.shots[1].blend = 0.f;
            }
        }
        document.Save(data);
        const DirectionDocument reopened(project, "Village");
        CHECK(reopened.Baseline() == data);
        const auto& cut = reopened.Baseline().cuts.at("Supper");
        const auto& track = cut.parallel.at("Petal");
        if (mode == "--supper")
        {
            // 初期コンテンツの仕様だけをここで保証する。
            CHECK(cut.CaptionAt(cut.cues.at("Bowl")).find("羅刹丸") != std::string::npos);
            CHECK(cut.origin == "SupperTable" && track.target == "SupperPetal");
            CHECK(cut.cues.at(track.begin) == 16.f && cut.cues.at(track.end) == 20.f);
            CHECK(cut.shots.size() == 8 && cut.Duration() == 32.f);
            const std::array<float, 8> starts{0.f, 3.6f, 7.5f, 11.f, 15.f, 17.3f, 20.5f, 25.5f};
            float time{};
            for (size_t i = 0; i < starts.size(); ++i)
            {
                CHECK(std::abs(time - starts[i]) < .001f);
                time += cut.shots[i].duration;
            }
        }
        const auto frameAt = [&](float seconds)
        {
            return static_cast<int>(std::lround(seconds / stepTime));
        };
        const auto [fall, land] = cut.Interval("Petal");
        const int falling = frameAt((fall + land) * .5f);
        const int end = frameAt(cut.Duration());
        const int steamFrame = frameAt(cut.cues.at("Steam"));
        // 各ショットの補間中と静止中を検査する。瞬時切替の境界は丸め誤差を避ける。
        std::set<int> samples;
        float start = cut.LeadIn();
        for (const auto& shot : cut.shots)
        {
            for (float offset : {shot.blend * .5f, (shot.blend + shot.duration) * .5f})
            {
                const int frame = frameAt(start + offset);
                if (frame * stepTime > start && frame * stepTime < start + shot.duration)
                {
                    samples.insert(frame);
                }
            }
            start += shot.duration;
        }
        CHECK(!samples.empty());
        const auto subtitles = captionSamples(cut);
        // 花びらの落下中に再開始し、旧台本の完了を持ち越さない。
        for (int frames : {falling, end + 10})
        {
            CHECK(flow.RequestPhaseStart("Village", "VillageReturnSupper"));
            ready();
            auto* village = flow.CurrentScene();
            const auto center = village->PlacedActor(cut.origin).Resolve()->GetPosition();
            auto* petal = village->PlacedActor(track.target).Resolve();
            const auto rest = petal->GetPosition();
            const auto initialView = app.GetRenderer()->GetViewMatrix();
            for (int frame = 1; frame <= frames; ++frame)
            {
                step();
                const auto eye = app.GetRenderer()->GetCameraPosition();
                if (samples.contains(frame))
                {
                    auto preview = toy::kit::gear::DirectionPreview::ViewAt(cut, center, initialView, frame * stepTime);
                    preview.Invert();
                    CHECK((eye - preview.GetTranslation()).Length() < .002f);
                    CHECK(Vector3::Dot(app.GetRenderer()->GetInvViewMatrix().GetZAxis(), preview.GetZAxis()) > .9999f);
                }
                if (subtitles.contains(frame))
                {
                    CHECK(fieldMessage(village) == subtitles.at(frame));
                }
                if (frame == steamFrame - 2 || frame == steamFrame + 2)
                {
                    int steam{};
                    for (auto handle : actors->ActorsWith<toy::ParticleComponent>())
                    {
                        if (auto* actor = handle.Resolve(); actor && actor->GetActorID() == "BowlSteam")
                        {
                            ++steam;
                        }
                    }
                    CHECK(steam == (frame < steamFrame ? 0 : 1));
                }
                if (frame == frameAt(fall * .5f))
                {
                    CHECK(!petal->GetComponent<toy::MeshComponent>()->IsVisible());
                }
                if (frame == falling)
                {
                    CHECK(petal->GetPosition().y > rest.y + .5f);
                }
                if (frame == frameAt(land) + 2)
                {
                    CHECK(petal->GetPosition() == rest);
                }
                if (frame < end - 1)
                {
                    CHECK(village->Phases().Current() == "VillageReturnSupper");
                }
            }
        }
        CHECK(flow.CurrentScene()->Phases().Current() == "VillageReturnSupperFade");
        for (int i = 0; i < 50; ++i)
        {
            step();
        }
        CHECK(flow.CurrentScene()->Phases().Current() == "VillageReturnPorch");
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Supper passed" << std::endl;
        return 0;
    }
    if (mode == "--mercy")
    {
        CHECK(flow.RequestPhaseStart("Onigashima", "IslandAltarFinalReturn"));
        ready();
        for (int i = 0; i < 25; ++i)
        {
            step();
        }
        chooseMercy(flow.CurrentScene());
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Mercy choice passed" << std::endl;
        return 0;
    }
    if (boundary)
    {
        const auto battles = DirectionDocument(DefinitionPaths(assets), "Onigashima").Baseline().battles;
        for (bool shadow : {false, true})
        {
            const auto* phase = shadow ? "IslandAltarFinalBattle" : "IslandAltarBattle";
            const auto* id = shadow ? "MagakageBoss" : "Calamity";
            CHECK(flow.RequestPhaseStart("Onigashima", phase));
            ready();
            auto* island = flow.CurrentScene();
            for (int i = 0; i < 50 && enemies().empty(); ++i)
            {
                step();
            }
            CHECK(enemies().size() == 1 && island->Phases().Current() == phase);
            auto* boss = dynamic_cast<Character*>(enemies().front().Resolve());
            CHECK(boss && boss->DefinitionId() == id);
            const auto* bossMesh = boss->GetActorHandle().Resolve()->template GetComponent<toy::SkeletalMeshComponent>();
            CHECK(bossMesh && bossMesh->GetToon());
            const int maximum = boss->GetStatus()->maxHp;
            const int limit = battles.at(id).TransitionHP(maximum);
            if (edge)
            {
                CHECK(maximum == 100 && limit == (mode == "--battle-high" ? 99 : 1));
            }
            boss->SetInt("defense", 0);
            boss->SetInt("hp", maximum);
            if (maximum - limit > 1)
            {
                boss->ReceiveHit({{"damage", maximum - limit - 1}});
            }
            CHECK(boss->GetStatus()->hp == limit + 1 && island->Phases().Current() == phase);
            boss->ReceiveHit({{"damage", shadow ? maximum : 1}});
            CHECK(!boss->IsDefeated() && boss->GetStatus()->hp == limit);
            if (shadow)
            {
                CHECK(waitForClones(island));
            }
            else
            {
                for (int i = 0; i < 10 && island->Phases().Current() == phase; ++i)
                {
                    step();
                }
                CHECK(island->Phases().Current() == "IslandAltarTransform");
            }
        }
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Battle boundaries passed" << std::endl;
        return 0;
    }
    if (mode == "--clone-combat")
    {
        CHECK(flow.RequestPhaseStart("Onigashima", "IslandAltarFinalBattle"));
        ready();
        auto* island = flow.CurrentScene();
        for (int i = 0; i < 25; ++i)
        {
            step();
        }
        CHECK(enemies().size() == 1 && island->PartyMembers().size() == 4);
        auto* hero = dynamic_cast<Character*>(island->PartyMembers().front().Resolve());
        island->PlacedPrefab("InumaruCompanion").Resolve()->ReceiveHit({{"damage", 9999}});
        step();
        CHECK(island->PartyMembers().size() == 3);
        enemies().front().Resolve()->ReceiveHit({{"damage", 9999}});
        CHECK(waitForClones(island));
        CHECK(island->PartyMembers().size() == 4);
        fightClones(island, hero);
        CHECK(island->Phases().Current() == "IslandAltarFinalReturn");
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Shadow clones and guardian revival passed" << std::endl;
        return 0;
    }
    if (mode == "--phase-start")
    {
        const DefinitionPaths project(assets);
        int count{};
        for (const std::string id : {"Coast", "Village", "River", "Mountain", "Snow", "Field", "Onigashima", "Ending", "Prologue"})
        {
            PhaseFile file;
            file.Open(project, project.Source(DefinitionPaths::ScenePath(id, DefinitionPaths::SceneFile::Layout)).parent_path());
            CHECK(!file.data.phases.empty());
            const auto order = file.data.ProgressionOrder();
            CHECK(order.size() == file.data.phases.size() && order.front() == file.data.initial);
            for (const auto& phase : order)
            {
                std::cout << "Starting " << id << "/" << phase << std::endl;
                CHECK(flow.RequestPhaseStart(id, phase));
                ready();
                auto* scene = flow.CurrentScene();
                CHECK(flow.CurrentRegisteredID() == id && !scene->LayoutBlocked());
                CHECK(scene->Phases().Current() == phase);
                CHECK(scene->Phases().CurrentType() == file.data.phases.at(phase).type);
                ++count;
                for (int i = 0; i < 6; ++i)
                {
                    step();
                }
                CHECK(flow.IsSceneReady() && flow.CurrentScene() == scene);
                if (auto* panel = scene->Hud().Panel("PlayerStatus"))
                {
                    const bool show = scene->Phases().CurrentType() == PhaseType::Gameplay;
                    CHECK(panel->IsVisible() == show);
                    for (const auto* gaugeId : {"PlayerHP", "PlayerMP", "MagicCooldown"})
                    {
                        auto* gauge = scene->Hud().Gauge(gaugeId);
                        CHECK(gauge && gauge->IsVisible() == show);
                    }
                    for (const auto* gaugeId : {"InumaruHP", "HisuiHP", "SarukichiHP"})
                    {
                        auto* gauge = scene->Hud().Gauge(gaugeId);
                        CHECK(show || !gauge || !gauge->IsVisible());
                    }
                }
                if (id == "Village" || id == "River" || id == "Onigashima")
                {
                    CHECK(app.Items().Count("Peach") == 3 && app.Progress().HasAllPeaches());
                }
                if (id == "River" && phase.starts_with("RiverMorning"))
                {
                    CHECK(app.Progress().ReturnedFromIsland() && app.Items().Count("Kibidango") == 5);
                    CHECK(!scene->PlacedPrefab("InumaruCompanion").Resolve());
                    CHECK(!scene->PlacedActor("RiverPeach").Resolve()->GetComponent<toy::MeshComponent>()->IsVisible());
                    auto* plain = scene->PlacedActor("MemoryPeach").Resolve();
                    CHECK(plain->GetComponent<toy::MeshComponent>()->IsVisible() == (phase != "RiverMorning"));
                    CHECK(app.GetCameraManager()->HasTemporaryView() == (phase == "RiverMorningDrift" || phase == "RiverMorningCradle"));
                }
                if (id == "Village")
                {
                    if (phase.starts_with("VillageReturn"))
                    {
                        checkReturn(scene);
                        continue;
                    }
                    if (phase == "VillageDawn" || phase == "VillageCoastRoad" || phase == "VillageDeparture")
                    {
                        CHECK(app.GetTimeOfDaySystem()->GetHour() == 6);
                        CHECK(app.Progress().ShadowOniDefeated() && app.Progress().AllPurified());
                        CHECK(scene->PartyMembers().size() == 4);
                        CHECK(app.Items().Count("Kibidango") == (phase == "VillageDawn" ? 0 : 6));
                        continue;
                    }
                    const bool victory = phase == "ShadowOniDefeated" || phase == "VisionFades" || phase == "ActEnd";
                    const bool boss = phase == "ThirdWaveCleared" || phase == "VillageWaveBoss" || victory;
                    const bool third = phase.starts_with("VillageWave3") || boss;
                    const bool second = third || phase.starts_with("VillageWave2") || phase == "SecondWaveCleared";
                    const bool wave = second || phase == "VillageWave1" || phase == "FirstWaveCleared";
                    const bool healed = wave || phase == "GrandmotherHealed" || phase == "TabletEcho" ||
                        phase == "SealMemory" || phase == "SealMemoryFade" || phase == "AfterSealMemory";
                    const bool silent = phase == "SilentVillage" || phase == "GrandmotherFound" || healed;
                    if (silent)
                    {
                        CHECK(scene->GetEnvironment()->PresetID() == "SilentVillage");
                        CHECK(app.Progress().AllPurified() && app.Progress().CanRevisit());
                        CHECK(app.Progress().GrandmotherFound() == (phase == "GrandmotherFound" || healed));
                        CHECK(app.Progress().GrandmotherHealed() == healed);
                        CHECK(app.Progress().SawSealMemory() == (wave || phase == "AfterSealMemory"));
                        CHECK(app.Progress().FirstWaveCleared() == (second || phase == "FirstWaveCleared"));
                        CHECK(app.Progress().SecondWaveCleared() == (third || phase == "SecondWaveCleared"));
                        CHECK(app.Progress().ThirdWaveCleared() == boss);
                        CHECK(app.Progress().ShadowOniDefeated() == victory);
                        const std::string_view entry = app.Progress().VillageEntry();
                        CHECK(entry == (victory ? "ShadowOniDefeated" : boss ? "ThirdWaveCleared" :
                            third || phase == "SecondWaveCleared" ? "SecondWaveCleared" :
                            second || phase == "FirstWaveCleared" ? "FirstWaveCleared" :
                            wave || phase == "AfterSealMemory" ? "AfterSealMemory" :
                            healed ? "GrandmotherHealed" : phase));
                        CHECK((scene->PlacedPrefab("MasterVision").Resolve() != nullptr) ==
                              (phase == "ShadowOniDefeated" || phase == "VisionFades"));
                        CHECK(scene->PlacedPrefab("FallenGrandmother").Resolve());
                    }
                    const bool castDog = phase == "IslandSeal" || phase == "SealRevealed" || phase == "RevisitLands";
                    const bool afterBattle = silent || phase == "BlackTablet" || phase == "TabletMemory" ||
                                             phase == "EldersSilent" || phase == "PillarRises" || castDog;
                    const bool unlocked = phase == "PeachPowers" || phase == "SealPurified" || afterBattle;
                    CHECK(app.Progress().PeachPowersUnlocked() == unlocked);
                    if (phase == "ShadowBattle" || phase == "PeachLesson" || unlocked)
                    {
                        CHECK(scene->PartyMembers().size() == (third ? 4u : second ? 3u : (castDog ? 1u : 2u)));
                        if (castDog)
                        {
                            CHECK(scene->PlacedPrefab("InumaruCompanion").Resolve());
                        }
                        CHECK(app.Progress().SawRiverMemory());
                    }
                    if (phase == "Unseal" || phase == "OathBreak")
                    {
                        for (int i = 0; i < 220 && scene->Phases().Current() == phase; ++i)
                        {
                            step();
                            CHECK(flow.CurrentScene() == scene && flow.IsSceneReady());
                        }
                        CHECK(scene->Phases().Current() == (phase == "Unseal" ? "Stele" : "AfterOath"));
                    }
                }
                if (id == "Coast")
                {
                    CHECK(app.Items().Count("Peach") == 3 && app.Items().Count("Kibidango") == 6);
                    CHECK(app.Progress().AllPurified() && app.Progress().ShadowOniDefeated());
                    CHECK(scene->PartyMembers().size() == 4 && scene->PlacedActor("CoastBoat").Resolve());
                }
                if (id == "Onigashima")
                {
                    CHECK(scene->PartyMembers().size() == 4);
                    const bool thirdAct = phase == "Landing" || phase == "Landed" || phase.starts_with("Island");
                    auto* boat = scene->PlacedActor("IslandBoat").Resolve();
                    CHECK(boat && boat->GetComponent<toy::MeshComponent>()->IsVisible() == thirdAct);
                    const bool marked = phase.starts_with("IslandGate") && phase != "IslandGateOpen";
                    CHECK(scene->PlacedActor("GateMark").Resolve()->GetComponent<toy::MeshComponent>()->IsVisible() == marked);
                    const bool altar = phase.starts_with("IslandAltar");
                    CHECK(scene->PlacedActor("OniAltar").Resolve()->GetComponent<toy::MeshComponent>()->IsVisible() == thirdAct);
                    CHECK(bool(scene->PlacedPrefab("Grandfather").Resolve()) == (altar || phase == "IslandGateOpen"));
                    const bool mercy = phase.starts_with("IslandAltarMercy");
                    const bool finalBattle = phase.starts_with("IslandAltarFinal");
                    const bool corePhase = phase.starts_with("IslandAltarCore");
                    CHECK(bool(scene->PlacedPrefab("AltarMaster").Resolve()) ==
                          (phase == "IslandAltarReveal" || phase == "IslandAltarConfrontation" ||
                           phase == "IslandAltarPromise" || phase == "IslandAltarTruth" ||
                           phase == "IslandAltarRupture" || phase == "IslandAltarCalamity" || phase == "IslandAltarBattle" ||
                           phase == "IslandAltarTransform" || phase == "IslandAltarAwakened" || corePhase || finalBattle || mercy));
                    const bool risen = phase == "IslandAltarCalamity" || phase == "IslandAltarBattle" ||
                        phase == "IslandAltarTransform" || phase == "IslandAltarAwakened" || corePhase || finalBattle || mercy;
                    CHECK(bool(scene->PlacedPrefab("UnfoldingCalamity").Resolve()) == (phase == "IslandAltarTransform"));
                    CHECK(scene->PlacedActor("AltarBonds").Resolve()->GetComponent<toy::MeshComponent>()->IsVisible() ==
                          (thirdAct && !risen));
                    CHECK(scene->PlacedActor("IslandSeal").Resolve()->GetComponent<toy::MeshComponent>()->IsVisible() == !risen);
                    CHECK(scene->PlacedActor("IslandCalamity").Resolve()->GetComponent<toy::MeshComponent>()->IsVisible() ==
                          (phase == "IslandAltarCalamity"));
                    if (phase == "IslandAltarBattle" || phase == "IslandAltarAwakened" || finalBattle)
                    {
                        for (int i = 0; i < 25; ++i)
                        {
                            step();
                        }
                        CHECK(scene->Hud().Gauge("BossHP")->IsVisible() == (phase != "IslandAltarFinalClones"));
                        if (phase == "IslandAltarFinalClones")
                        {
                            CHECK(enemies().size() == 3);
                        }
                        if (phase == "IslandAltarFinalReturn")
                        {
                            CHECK(enemies().size() == 1);
                            const auto* boss = dynamic_cast<Character*>(enemies().front().Resolve());
                            CHECK(boss && boss->GetStatus());
                            const int maxHp = boss->GetStatus()->maxHp;
                            const auto battles = DirectionDocument(project, "Onigashima").Baseline().battles;
                            const auto limit = battles.at("MagakageBoss").TransitionHP(maxHp);
                            CHECK(scene->Hud().Gauge("BossHP")->Ratio() <= float(limit) / maxHp + .001f);
                        }
                        CHECK(!app.GetCameraManager()->HasTemporaryView() && scene->AllowsPause());
                        CHECK(scene->PlacedPrefab("Grandfather").Resolve()->GetPosition().x < -8.f);
                    }
                    if (phase.starts_with("IslandGate") || altar)
                    {
                        const bool opening = phase == "IslandGateOpening" || phase == "IslandAltarCoreCleansing";
                        const bool purify = phase == "IslandGatePurify" || phase == "IslandAltarCorePurify";
                        auto shown = [&](const char* id)
                        {
                            return scene->PlacedActor(id).Resolve()->GetComponent<toy::MeshComponent>()->IsVisible();
                        };
                        const bool shadow = phase.starts_with("IslandAltarCoreShadow");
                        const bool farewell = phase.starts_with("IslandAltarMercyFarewell");
                        CHECK(bool(scene->PlacedPrefab("Magakage").Resolve()) == (shadow || (mercy && !farewell)));
                        const bool hand = phase == "IslandAltarCoreMark" || phase == "IslandAltarCoreOffer" || shadow || finalBattle || (mercy && !farewell);
                        const bool spirit = phase == "IslandAltarCoreSpirit" || hand ||
                            (phase == "IslandAltarMercyFarewell" || phase == "IslandAltarMercyFarewellFade");
                        CHECK(shown("HandMark") == hand);
                        CHECK(shown("CalamityCore") == (corePhase && !spirit));
                        CHECK(bool(scene->PlacedPrefab("RasetsumaruSpirit").Resolve()) == spirit);
                        CHECK(shown("GateLife") == (phase == "IslandGateMemory" ||
                              phase == "IslandAltarCoreMemory" || purify || opening));
                        CHECK(shown("GateMemory") == (purify || opening));
                        CHECK(shown("GatePurify") == opening);
                        CHECK(shown("OniGate") == marked);
                    }
                    if (thirdAct)
                    {
                        CHECK(app.Progress().AllPurified() && app.Items().Count("Kibidango") ==
                              (phase == "IslandAltarMercyFarewellHome" ? 5 : 6));
                        CHECK(!scene->PlacedPrefab("Master").Resolve());
                    }
                }
                if (id == "Coast" && phase == "Wave1")
                {
                    auto* hero = dynamic_cast<Character*>(scene->PartyMembers().front().Resolve());
                    CHECK(hero && app.Items().Count("Kibidango") == 6);
                    hero->ReceiveHit({{"damage", 10000}});
                    CHECK(hero->IsDefeated());
                    for (int i = 0; i < 15; ++i)
                    {
                        step();
                    }
                    CHECK(ui->IsGamePaused() && app.Items().Count("Kibidango") == 6);
                    confirm();
                    ready();
                    CHECK(flow.CurrentRegisteredID() == id && flow.CurrentScene()->Phases().Current() == phase);
                    CHECK(!ui->IsGamePaused() && app.Items().Count("Kibidango") == 6);
                    continue;
                }
                for (const auto& guardian : onitaiji::kGuardians)
                {
                    if (id == guardian.region)
                    {
                        auto* mark = scene->PlacedActor("ShadowSeal").Resolve();
                        CHECK(mark && !mark->GetComponent<toy::MeshComponent>()->IsVisible());
                        if (phase == "PeachResonance")
                        {
                            CHECK(app.Progress().AllPurified() && app.Progress().CanRevisit());
                            continue;
                        }
                        if (phase == "Revisit")
                        {
                            CHECK(app.Progress().CanRevisit() && app.Progress().PeachPowersUnlocked());
                            CHECK(app.Items().Count("Peach") == 3 && scene->PartyMembers().size() == 2);
                            CHECK(scene->PlacedPrefab("InumaruCompanion").Resolve());
                            step(toy::InputState::FromPressed({toy::Button::L2, toy::Button::DPadUp}));
                            CHECK(mark->GetComponent<toy::MeshComponent>()->IsVisible());
                            continue;
                        }
                        CHECK(!app.Progress().CanRevisit());
                        const int prior = static_cast<int>(guardian.id);
                        CHECK(app.Items().Count("Peach") == prior + (phase != "Exploration"));
                        CHECK(!app.Recruits().Has(guardian.id));
                        CHECK(!app.Progress().SawRiverMemory() && !app.Progress().PeachPowersUnlocked());
                        CHECK(scene->PartyMembers().size() == static_cast<std::size_t>(prior + 1));
                    }
                }
            }
        }
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << count << " phase starts passed" << std::endl;
        return 0;
    }
    const auto checkEnding = [&]
    {
        auto* ending = dynamic_cast<onitaiji::EndingScene*>(flow.CurrentScene());
        CHECK(ending && !ending->AllowsPause() && !ending->LayoutBlocked());
        for (const auto* id : {"Grandfather", "Grandmother"})
        {
            auto* elder = dynamic_cast<Character*>(ending->PlacedPrefab(id).Resolve());
            CHECK((elder != nullptr) == !nightStart);
            if (elder)
            {
                CHECK(elder->MotionPlayer() && elder->MotionPlayer()->CurrentClip() == 5);
            }
        }
        for (const auto& guardian : onitaiji::kGuardians)
        {
            CHECK((ending->PlacedPrefab(guardian.companion).Resolve() != nullptr) == !nightStart);
        }
        const int startFrames = immediateEnding || nightStart ? 1 : 120;
        for (int i = 0; i < startFrames && !dynamic_cast<toy::MessageBoxActor*>(ui->GetTop()); ++i)
        {
            step();
        }
        CHECK(dynamic_cast<toy::MessageBoxActor*>(ui->GetTop()));
        float blackoutSeconds{};
        bool sawMonologue{};
        bool sawUnderlight{};
        float cardSeconds{};
        CHECK((ending->GetEnvironment()->PresetID() == "Moonlight") == nightStart);
        for (int i = 0; i < 180 && flow.IsSceneReady(); ++i)
        {
            const auto& phase = ending->Phases().Current();
            if (phase == "Blackout" || phase == "Night")
            {
                CHECK(!app.GetAudioSystem()->IsPlaying(toy::MusicLayer::Scene));
            }
            if (phase == "Blackout")
            {
                CHECK(!dynamic_cast<toy::MessageBoxActor*>(ui->GetTop()));
                blackoutSeconds += 2.f * stepTime;
            }
            if (phase == "Night" && dynamic_cast<toy::MessageBoxActor*>(ui->GetTop()))
            {
                CHECK(nightStart || blackoutSeconds >= 2.1f);
                auto* environment = ending->GetEnvironment();
                if (environment->PresetID() == "Apology" && !sawUnderlight)
                {
                    CHECK(sawMonologue);
                    if (nightStart)
                    {
                        // 師匠の台詞の途中でエディタを開閉し、再生に戻れることを確認する。
                        auto toggleEditor = [&]()
                        {
                            toy::detail::InputDevices devices;
                            toy::InputState input;
                            bool down[SDL_SCANCODE_COUNT]{};
                            down[SDL_SCANCODE_F10] = true;
                            devices.SampleKeyboard(input, down, {});
                            CHECK(app.GetApplicationUI()->ProcessInput(input));
                        };
                        auto* dialogue = ui->GetTop();
                        toggleEditor();
                        CHECK(ui->IsGamePaused() && ui->GetTop() != dialogue);
                        toggleEditor();
                        CHECK(ui->GetTop() == dialogue);
                    }
                    auto& runtime = environment->Runtime();
                    const auto& lights = runtime.Settings().lighting.localLights;
                    const auto indexOf = [&](std::string_view name)
                    {
                        const auto it = std::ranges::find(lights, name, &LocalLightDesc::name);
                        CHECK(it != lights.end());
                        return static_cast<size_t>(it - lights.begin());
                    };
                    const auto spotIndex = indexOf("MasterUnderlight");
                    auto* moonLight = runtime.Light(indexOf("Moonlight"));
                    auto* spot = dynamic_cast<toy::SpotLightComponent*>(runtime.Light(spotIndex));
                    CHECK(spot && spot->GetDirection().y > 0.f);
                    const auto face = ending->PlacedPrefab("Master").Resolve()->FindMarkerWorldPosition("Camera");
                    CHECK(face && face->y > spot->GetPosition().y);
                    const auto direction = Vector3::Normalize(*face - spot->GetPosition());
                    CHECK(Vector3::Dot(direction, spot->GetDirection()) > std::cos(Math::ToRadians(spot->GetInnerAngle())));
                    const float initial = spot->GetIntensity();
                    const float moon = moonLight->GetIntensity();
                    for (int frame = 0; frame < 9; ++frame)
                    {
                        step();
                    }
                    CHECK(spot->GetIntensity() > initial && moonLight->GetIntensity() < moon);
                    CHECK(spot->GetIntensity() == lights.at(spotIndex).intensity);
                    auto* mentor = dynamic_cast<Character*>(ending->PlacedPrefab("Master").Resolve());
                    CHECK(mentor && mentor->MotionPlayer() && mentor->MotionPlayer()->CurrentClip() == 6);
                    CHECK(!mentor->GetActorHandle().Resolve()->GetUpdateWhilePaused());
                    CHECK(mentor->MotionPlayer()->GetNormalizedTime() > 0.f);
                    sawUnderlight = true;
                }
                CHECK(environment->PresetID() == (sawUnderlight ? "Apology" : "Moonlight"));
                CHECK(ending->PlacedPrefab("Master").Resolve());
                CHECK(!ending->PlacedPrefab("Momotaro").Resolve());
                for (const auto& guardian : onitaiji::kGuardians)
                {
                    CHECK(!ending->PlacedPrefab(guardian.companion).Resolve());
                }
                CHECK(!ending->PlacedPrefab("Grandfather").Resolve());
                CHECK(!ending->PlacedPrefab("Grandmother").Resolve());
                sawMonologue = true;
            }
            if (phase == "ActEnd")
            {
                CHECK(sawMonologue && !dynamic_cast<toy::MessageBoxActor*>(ui->GetTop()));
                CHECK(!app.GetAudioSystem()->IsPlaying(toy::MusicLayer::Scene));
                for (auto handle : actors->ActorsWith<toy::TextSpriteComponent>())
                {
                    auto* caption = handle.Resolve()->GetComponent<toy::TextSpriteComponent>();
                    if (caption->GetText() == "第一幕　鬼退治　完")
                    {
                        const auto uiScale = app.GetRenderer()->GetUIScaleInfo();
                        const auto center = caption->GetOwner()->GetPosition();
                        CHECK(center.x == uiScale.virtualW * .5f && center.y == uiScale.virtualH * .5f);
                        cardSeconds += stepTime;
                    }
                }
                step();
                continue;
            }
            confirm();
        }
        CHECK(sawMonologue && sawUnderlight && cardSeconds >= 3.5f);
        ready();
        CHECK(flow.CurrentRegisteredID() == "Title");
        CHECK(app.GetAudioSystem()->GetStats().scene.file == "MainTheme.ogg");
    };
    if (immediateEnding || nightStart || mode == "--ending")
    {
        checkEnding();
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Ending blackout and solo passed" << std::endl;
        return 0;
    }
    auto retryStage = [&](std::string_view expectedPhase = "Exploration")
    {
        const std::string stage = flow.CurrentRegisteredID();
        const auto previous = flow.CurrentScene()->PartyMembers().front();
        for (int i = 0; i < static_cast<int>(.6f / stepTime); ++i)
        {
            step();
        }
        auto* result = dynamic_cast<toy::ChoiceListActor*>(ui->GetTop());
        CHECK(result && result->GetItemCount() == 2 && result->GetSelectedIndex() == 0);
        confirm();
        ready();
        CHECK(flow.CurrentRegisteredID() == stage && !previous.Resolve());
        CHECK(flow.CurrentScene()->Phases().Current() == expectedPhase);
        auto* hero = dynamic_cast<Character*>(flow.CurrentScene()->PartyMembers().front().Resolve());
        CHECK(hero && hero->GetStatus()->hp == hero->GetStatus()->maxHp);
    };
    auto checkParty = [&](std::initializer_list<std::string_view> expected)
    {
        const auto members = flow.CurrentScene()->PartyMembers();
        CHECK(members.size() == expected.size());
        std::set<uint64_t> ids;
        size_t index{};
        for (auto name : expected)
        {
            const auto member = members[index++];
            const auto* body = dynamic_cast<Character*>(member.Resolve());
            CHECK(body && body->DefinitionId() == name && ids.insert(member.InstanceId()).second);
            if (name.ends_with("Companion"))
            {
                const auto* mesh = body->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
                CHECK(mesh && mesh->GetToon() && mesh->GetLocalScale() * body->GetScale() == .5f);
                const auto id = std::string(name.substr(0, name.size() - 9)) + "HP";
                auto* gauge = flow.CurrentScene()->Hud().Gauge(id);
                const bool show = flow.CurrentScene()->Phases().CurrentType() == PhaseType::Gameplay;
                CHECK(gauge && gauge->IsVisible() == show);
                const auto hp = body->GetStatus();
                CHECK(hp && gauge->Ratio() == float(hp->hp) / hp->maxHp);
            }
        }
    };
    auto checkBossGauge = [&](const Character& boss)
    {
        auto* gauge = flow.CurrentScene()->Hud().Gauge("BossHP");
        const auto hp = boss.GetStatus();
        CHECK(gauge && gauge->IsVisible() && hp && gauge->Ratio() == float(hp->hp) / hp->maxHp);
    };
    auto master = [](onitaiji::FieldScene* scene) -> Prefab* {
        for (const auto& npc : scene->GetSceneLayoutDesc()->npcs)
            if (npc.targetId == "Master")
                if (auto* target = scene->FindPreviewTarget(npc.position)) return target->prefab.Resolve();
        return nullptr;
    };
    // 第一幕のメニューには戻る操作がないため、再入場の検証だけは遷移イベントを直接送る。
    auto revisitForTest = [&](const char* event)
    {
        flow.EmitSignal(event);
        for (int i = 0; i < 20 && flow.IsSceneReady(); ++i)
        {
            step();
        }
        ready();
    };
    auto chooseTravel = [&](int choice) {
        auto* scene = flow.CurrentScene();
        scene->Hud().UpdateValues();
        CHECK(scene->Hud().Text("InteractionHint")->GetText().find("師匠に話しかける") != std::string::npos);
        confirm();
        auto* mentor = dynamic_cast<Character*>(scene->PlacedPrefab("Master").Resolve());
        CHECK(mentor && mentor->MotionPlayer() && mentor->MotionPlayer()->CurrentClip() == 3);
        const float startTime = mentor->MotionPlayer()->GetNormalizedTime();
        CHECK(dynamic_cast<toy::MessageBoxActor*>(ui->GetTop()));
        bool selected = false;
        int advances{};
        for (int i = 0; i < 200 && flow.IsSceneReady(); ++i)
        {
            if (i == 1)
            {
                CHECK(mentor->MotionPlayer()->GetNormalizedTime() > startTime);
            }
            if (auto* choices = dynamic_cast<toy::ChoiceListActor*>(ui->GetTop()))
            {
                CHECK(!selected && choices->GetItemCount() == 2);
                if (scene->Phases().Current() == "MasterEvent")
                {
                    CHECK(choices->GetSelectedIndex() == 1);
                }
                CHECK(choices->GetListLayout().size.x == 250);
                choices->SetSelectedIndex(choice);
                selected = true;
                confirm();
            }
            else if (dynamic_cast<toy::MessageBoxActor*>(ui->GetTop()))
            {
                if (!selected)
                {
                    ++advances;
                }
                confirm();
            }
            else if (selected && !ui->IsGamePaused()) break;
            else step();
        }
        CHECK(selected);
        for (int i = 0; i < 10 && flow.IsSceneReady(); ++i) step();
        return advances;
    };
    // 壁判定と重力を有効にして登山口と峠の間を往復する。
    auto checkFires = [&](const std::set<std::string>& lit)
    {
        auto* mountain = flow.CurrentScene();
        const auto audio = app.GetAudioSystem()->GetStats();
        int fixed{}, beacons{};
        for (const auto& item : mountain->GetSceneLayoutDesc()->staticObjects)
        {
            if (item.type == "Object/Campfire")
            {
                auto* binding = mountain->FindPreviewTarget(item.position);
                CHECK(binding && binding->actor.Resolve());
                auto* sound = binding->actor.Resolve()->GetComponent<toy::SoundComponent>();
                CHECK(!item.playSoundOnSpawn && sound && !sound->IsPlaying());
                ++fixed;
            }
            else if (item.type == "Object/Beacon")
            {
                auto* actor = mountain->PlacedActor(item.targetId).Resolve();
                CHECK(actor && !item.playSoundOnSpawn);
                auto* sound = actor->GetComponent<toy::SoundComponent>();
                CHECK(sound && sound->IsPlaying() == (lit.contains(item.targetId) && audio.ready && audio.effectsEnabled));
                ++beacons;
            }
        }
        CHECK(fixed == 4 && beacons == 3);
    };
    auto pickStagePeach = [&](const std::string& next)
    {
        auto* scene = flow.CurrentScene();
        const int before = app.Items().Count("Peach");
        auto* hint = scene->Hud().Text("InteractionHint");
        for (int i = 0; i < 30; ++i)
        {
            step();
            if (i >= 1 && hint->IsVisible() && hint->GetText().find("桃を拾う") != std::string::npos)
            {
                break;
            }
        }
        CHECK(scene->Phases().Current() == "Exploration");
        CHECK(scene->PlacedPrefab("StagePeach").Resolve());
        CHECK(app.Items().Count("Peach") == before);
        CHECK(hint->IsVisible() && hint->GetText().find("桃を拾う") != std::string::npos);
        confirm();
        step();
        CHECK(scene->Phases().Current() == next);
        CHECK(!scene->PlacedPrefab("StagePeach").Resolve());
        CHECK(app.Items().Count("Peach") == before + 1);
    };
    auto walkMountain = [&](Character& hero, bool uphill)
    {
        int frames{}, glideFrames{};
        for (int i = 0; i <= 33; ++i)
        {
            const int z = uphill ? 46 - i * 2 : -20 + i * 2;
            const float x = z > -18 ? 12.f * std::sin((46 - z) * Math::Pi / 32.f) : float(-18 - z);
            bool reached{};
            do
            {
                reached = hero.WalkToward(Vector3(x, 0, float(z)), 9.f, .05f);
                ++frames;
                CHECK(frames < 600);
                step();
                if (mode == "--boss")
                {
                    auto* bird = dynamic_cast<Character*>(flow.CurrentScene()->PartyMembers().back().Resolve());
                    CHECK(bird && bird->DefinitionId() == "HisuiCompanion");
                    if (bird->MotionPlayer()->CurrentClip() == 16 && bird->Gravity()->IsAltitudeControlled())
                    {
                        ++glideFrames;
                    }
                }
            } while (!reached);
            if (uphill && (z == 46 || z == 14 || z == -10) && flow.CurrentScene()->Phases().Current() == "Exploration")
            {
                CHECK(flow.CurrentScene()->Hud().Text("InteractionHint")->GetText().find("かがり火") != std::string::npos);
                std::cout << "Beacon " << z << " " << flow.CurrentScene()->Hud().Text("InteractionHint")->GetText()
                          << " " << flow.CurrentScene()->Hud().Text("Objective")->GetText() << std::endl;
                confirm();
                if (z == 46)
                {
                    checkFires({"LowerFire"});
                }
                else if (z == 14)
                {
                    checkFires({"LowerFire", "MiddleFire"});
                }
                else
                {
                    pickStagePeach("SummitReady");
                }
            }
            if (mode == "--boss" && uphill && z == 14)
            {
                // 中腹で翡翠だけが登山口に取り残され続ける状況を作る。
                auto* bird = flow.CurrentScene()->PartyMembers().at(2).Resolve();
                int wait{};
                for (; wait < 100; ++wait)
                {
                    bird->SetPosition(Vector3(2, 0, 51));
                    step();
                    if ((bird->GetPosition() - hero.GetPosition()).Length() < 8.f)
                    {
                        break;
                    }
                }
                std::cout << "Mountain Hisui recovery=" << wait * .05f << std::endl;
                CHECK(wait > 0 && wait < 100);
            }
            if (mode == "--boss" && uphill && (i % 5 == 0 || i == 31))
            {
                const auto party = flow.CurrentScene()->PartyMembers();
                const auto dog = party.at(1).Resolve()->GetPosition();
                const float gap = (dog - hero.GetPosition()).Length();
                std::cout << "Mountain dog i=" << i << " gap=" << gap << " xyz="
                          << dog.x << "," << dog.y << "," << dog.z << std::endl;
                if (i == 31)
                {
                    // 最後の折り返し。峠の強制合流範囲へ入る前に徒歩の追従を検査する。
                    auto* mountain = dynamic_cast<onitaiji::FieldScene*>(flow.CurrentScene());
                    CHECK(mountain && master(mountain));
                    CHECK((hero.GetPosition() - master(mountain)->GetPosition()).Length() > 5.f);
                    // 道中の交戦で出遅れても、桃太郎が待てば救済なしで合流できること。
                    const auto* follower = party.at(1).Resolve();
                    int wait{};
                    while (wait < 60 && (hero.GetPosition() - follower->GetPosition()).Length() > 8.f)
                    {
                        step();
                        ++wait;
                    }
                    const auto end = follower->GetPosition();
                    std::cout << "Mountain catch-up=" << wait * .05f << " gap=" << (hero.GetPosition() - end).Length()
                              << " xyz=" << end.x << "," << end.y << "," << end.z << std::endl;
                    CHECK((hero.GetPosition() - end).Length() <= 8.f);
                    const auto* bird = party.at(2).Resolve();
                    CHECK(bird && !bird->IsDefeated());
                    // 犬丸の到着時刻に依存せず、同じ合計3秒以内に翡翠も自然に追いつくこと。
                    // 4秒後の強制復帰は中腹の別検査で確認する。
                    while (wait < 60 && (hero.GetPosition() - bird->GetPosition()).Length() > 13.f)
                    {
                        step();
                        ++wait;
                    }
                    CHECK(!bird->IsDefeated());
                    std::cout << "Mountain Hisui gap=" << (hero.GetPosition() - bird->GetPosition()).Length() << std::endl;
                    CHECK((hero.GetPosition() - bird->GetPosition()).Length() <= 13.f);
                }
            }
        }
        CHECK(std::abs(hero.GetPosition().y - (uphill ? 16.f : 0.f)) < 1.f);
        if (mode == "--boss")
        {
            std::cout << "Mountain glide frames=" << glideFrames << std::endl;
            CHECK(glideFrames > 0);
        }
        std::cout << (uphill ? "Mountain climb " : "Mountain descent ") << frames * .05f << " s" << std::endl;
    };
    auto fightSarukichi = [&]
    {
        auto* mountain = dynamic_cast<onitaiji::FieldScene*>(flow.CurrentScene());
        CHECK(mountain && master(mountain));
        checkFires({});
        auto* hero = dynamic_cast<Character*>(mountain->PartyMembers().front().Resolve());
        CHECK(hero);
        if (mode == "--mountain" || mode == "--boss" || mode == "--recruit")
        {
            walkMountain(*hero, true);
        }
        else
        {
            for (const auto* id : {"UpperFire", "MiddleFire", "LowerFire"})
            {
                flow.EmitSignal("Interaction.Activated", {{"placementId", id}});
                step();
            }
            pickStagePeach("SummitReady");
            hero->SetPosition(master(mountain)->GetPosition());
        }
        for (int i = 0; i < 18; ++i)
        {
            step();
        }
        checkFires({"LowerFire", "MiddleFire", "UpperFire"});
        CHECK(!mountain->SetPlacementSoundEnabled("UnknownFire", true));
        CHECK(mountain->SetPlacementSoundEnabled("LowerFire", false));
        checkFires({"MiddleFire", "UpperFire"});
        CHECK(mountain->SetPlacementSoundEnabled("LowerFire", true));
        CHECK(mountain->SetPlacementSoundEnabled("LowerFire", true));
        checkFires({"LowerFire", "MiddleFire", "UpperFire"});
        if (mode == "--boss")
        {
            checkParty({"Momotaro", "InumaruCompanion", "HisuiCompanion"});
            // 追従できた場合でも、取り残された仲間の合流を必ず通す。
            auto* bird = dynamic_cast<Character*>(mountain->PartyMembers().back().Resolve());
            CHECK(bird);
            if (bird->IsGrounded())
            {
                CHECK(bird->Gravity()->BeginAltitudeControl(2.5f, 5.f, 5.f));
            }
            bird->SetPosition(mountain->GetSceneLayoutDesc()->player->position);
            step();
            CHECK(!bird->Gravity()->IsAltitudeControlled());
            for (auto member : mountain->PartyMembers())
            {
                const auto offset = member.Resolve()->GetPosition() - hero->GetPosition();
                CHECK(offset.Length() < 20.f);
            }
        }
        chooseTravel(1);
        CHECK(mountain->Phases().Current() == "SummitReady");
        chooseTravel(0);
        flow.EmitSignal("OniTaiji.StartMountainDuel");
        flow.GetEventBus().EmitSignal(Events::Character::Died, {{"role", std::string("Enemy")}},
                                       {"Sarukichi", hero->GetTargetHandle().InstanceId()});
        for (int i = 0; i < 100; ++i)
        {
            step();
        }
        CHECK(mountain->Phases().Current() == "MidBoss" && !master(mountain));
        CHECK(!app.Recruits().Has(onitaiji::Guardian::Sarukichi));
        auto live = enemies();
        if (missing)
        {
            auto* result = dynamic_cast<toy::ChoiceListActor*>(ui->GetTop());
            CHECK(live.empty() && result && result->GetItemCount() == 1);
            confirm();
            return;
        }
        CHECK(live.size() == 1);
        auto* monkey = dynamic_cast<Character*>(live.front().Resolve());
        CHECK(monkey && monkey->DefinitionId() == "Sarukichi");
        checkBossGauge(*monkey);
        if (!defeat)
        {
            // 棒術中は無敵なので、相打ちの試験でも技の終了を待つ。
            for (int i = 0; i < 80 && monkey->IsAttacking(); ++i)
            {
                step();
            }
            CHECK(!monkey->IsAttacking());
            monkey->ReceiveHit({{"damage", 10000}});
            CHECK(monkey->IsDefeated());
        }
        if (draw || defeat)
        {
            hero->ReceiveHit({{"damage", 10000}});
            CHECK(hero->IsDefeated());
            step();
            return;
        }
        for (int i = 0; i < 20; ++i)
        {
            step();
        }
        CHECK(!app.Recruits().Has(onitaiji::Guardian::Sarukichi));
        CHECK(mountain->Phases().Current() == "MasterEvent" && master(mountain) && enemies().empty());
    };
    if (mountainStart)
    {
        auto* mountain = dynamic_cast<onitaiji::FieldScene*>(flow.CurrentScene());
        CHECK(mountain && !mountain->LayoutBlocked() && mountain->Phases().Current() == "Exploration");
        CHECK(mountain->PartyMembers().size() == 1);
        CHECK(!mountain->Hud().Gauge("InumaruHP")->IsVisible());
        CHECK(!mountain->Hud().Gauge("HisuiHP")->IsVisible());
        // 登山口から峠までの路面と山頂の平坦部を実際の衝突地形で確認する。
        for (int z = 46; z >= -50; --z)
        {
            const float x = z > -18 ? 12.f * std::sin((46 - z) * Math::Pi / 32.f) : 0.f;
            Vector3 ground(x, 0, float(z));
            CHECK(mountain->SnapToTop(ground));
            const float t = std::clamp((46 - z) / 68.f, 0.f, 1.f);
            CHECK(std::abs(ground.y - 16.f * t * t * (3.f - 2.f * t)) < .25f);
        }
        if (mode == "--mountain")
        {
            auto* hero = dynamic_cast<Character*>(mountain->PartyMembers().front().Resolve());
            CHECK(hero);
            auto* gravity = hero->GetActorHandle().Resolve()->GetComponent<toy::GravityComponent>();
            CHECK(gravity);
            const auto spawn = hero->GetPosition();
            Vector3 trail(-10, 0, 0);
            CHECK(mountain->SnapToTop(trail));
            hero->SetPosition(trail);
            step();
            // 登山道から東の急斜面へ向かい、押し続けても地表を突き抜けない。
            for (int i = 0; i < 60; ++i)
            {
                hero->WalkToward(Vector3(12, 0, 0), 9.f, .05f);
                step();
                const auto foot = gravity->GetFootBottomPos();
                toy::GroundHit surface;
                CHECK(app.GetPhysWorld()->Terrain().HighestAt(foot, surface));
                CHECK(foot.y >= surface.y - .02f);
            }
            CHECK(hero->GetPosition().x > -5.f && hero->GetPosition().x < 2.f);
            // 中腹で接地した地点を保存し、強制的に地表を抜けた場合も復帰する。
            hero->SetPosition(trail);
            for (int i = 0; i < 12; ++i)
            {
                step();
            }
            CHECK(hero->IsGrounded());
            hero->SetPosition(trail - Vector3(0, 5, 0));
            for (int i = 0; i < 12; ++i)
            {
                step();
            }
            CHECK(hero->IsGrounded() && (hero->GetPosition() - trail).Length() < 1.2f);
            hero->SetPosition(spawn);
            step();
        }
        fightSarukichi();
        if (defeat || draw)
        {
            retryStage();
            checkFires({});
            CHECK(!app.Recruits().Has(onitaiji::Guardian::Sarukichi));
        }
        else if (missing)
        {
            ready();
            CHECK(flow.CurrentRegisteredID() == "Title");
        }
        else
        {
            chooseTravel(1);
            CHECK(app.Recruits().Has(onitaiji::Guardian::Sarukichi));
            CHECK(enemies().empty());
            auto* hero = dynamic_cast<Character*>(mountain->PartyMembers().front().Resolve());
            CHECK(hero);
            walkMountain(*hero, false);
            walkMountain(*hero, true);
            for (int i = 0; i < 15; ++i)
            {
                step();
            }
            CHECK(enemies().empty());
            CHECK(flow.CurrentScene()->GetPauseMenuItems().empty());
            revisitForTest("OniTaiji.GoSnow");
            CHECK(flow.CurrentRegisteredID() == "Snow" && flow.CurrentScene()->Phases().Current() == "Exploration");
        }
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Mountain terrain passed" << std::endl;
        return 0;
    }
    auto* title = dynamic_cast<onitaiji::TitleScene*>(flow.CurrentScene());
    CHECK(title && !title->AllowsPause() && title->GetSceneLayoutDesc()->fixedCamera);
    CHECK(title->GetSceneLayoutDesc()->background2D.enabled);
    CHECK(title->Hud().Text("StartHint") && title->Hud().Text("StartHint")->IsVisible());
    auto openTitle = [&](toy::Button button, int index) {
        step(toy::InputState::FromPressed({button}));
        for (int i = 0; i < 6; ++i) step();
        auto* menu = dynamic_cast<toy::ChoiceListActor*>(ui->GetTop());
        CHECK(menu && menu->GetItemCount() == 5);
        auto* hint = flow.CurrentScene()->Hud().Text("StartHint");
        CHECK(hint && !hint->IsVisible());
        CHECK(menu->GetListLayout().size.x == 240 && menu->GetListLayout().offset.y == -80);
        menu->SetSelectedIndex(index);
        confirm();
        for (int i = 0; i < 8 && flow.IsSceneReady(); ++i) step();
    };
    if (mode == "--dawn" || mode == "--coast-combat")
    {
        openTitle(toy::Button::Confirm, 2);
        ready();
        auto* dawn = dynamic_cast<onitaiji::VillageScene*>(flow.CurrentScene());
        CHECK(dawn && !dawn->LayoutBlocked() && dawn->Phases().Current() == "VillageDawn");
        CHECK(app.GetTimeOfDaySystem()->GetHour() == 6 && app.Progress().ShadowOniDefeated());
        CHECK(dawn->GetEnvironment()->PresetID() == "Dawn");
        CHECK(dawn->PartyMembers().size() == 4 && app.Items().Count("Peach") == 3);
        CHECK(!dawn->PlacedPrefab("Grandfather").Resolve() && dawn->PlacedPrefab("Grandmother").Resolve());
        auto* hero = dynamic_cast<Character*>(dawn->PartyMembers().front().Resolve());
        CHECK(hero);
        // 追従が始まっても三獣は画面右側で待ち、お婆さんへの動線を塞がない。
        for (int frame = 0; frame < 20; ++frame)
        {
            step();
            const auto right = app.GetRenderer()->GetInvViewMatrix().GetXAxis();
            for (const auto* id : {"VillageGuard", "VillageHisui", "VillageSarukichi"})
            {
                const auto offset = dawn->PlacedPrefab(id).Resolve()->GetPosition() - hero->GetPosition();
                CHECK(Vector3::Dot(offset, right) > .8f);
            }
        }
        auto move = [&](Vector3 pos)
        {
            hero->SetPosition(pos);
            for (int i = 0; i < 12; ++i)
            {
                step();
            }
        };
        move(Vector3(0, 0, 14));
        confirm();
        CHECK(dawn->Phases().Current() == "VillageDawn" && !app.Items().Count("Kibidango"));
        move(Vector3(9, 0, 2.5f));
        confirm();
        for (int i = 0; i < 250 && dawn->Phases().Current() == "VillageDawn"; ++i)
        {
            confirm();
        }
        CHECK(dawn->Phases().Current() == "VillageCoastRoad" && app.Items().Count("Kibidango") == 6);
        confirm();
        CHECK(!ui->IsGamePaused() && app.Items().Count("Kibidango") == 6);
        const auto road = dawn->FindMarker("CoastRoad")->position;
        const auto coastExit = dawn->FindMarker("CoastExit")->position;
        move(road);
        confirm();
        CHECK(dawn->Phases().Current() == "VillageCoastRoad" && hero->IsMovable());
        auto departureView = app.GetRenderer()->GetInvViewMatrix();
        for (int i = 0; i < 80 && dawn->Phases().Current() == "VillageCoastRoad"; ++i)
        {
            departureView = app.GetRenderer()->GetInvViewMatrix();
            hero->WalkToward(coastExit, 5.f, stepTime);
            step();
        }
        CHECK(hero->GetPosition().z >= coastExit.z - 3.5f);
        CHECK(dawn->Phases().Current() == "VillageDeparture" && !dawn->AllowsPause());
        // 一行だけが歩き、操作時の視点は暗転まで変わらない。
        for (int i = 0; i < 60; ++i)
        {
            const auto view = app.GetRenderer()->GetInvViewMatrix();
            CHECK((view.GetTranslation() - departureView.GetTranslation()).Length() < .001f);
            CHECK(Vector3::Dot(view.GetZAxis(), departureView.GetZAxis()) > .99999f);
            step();
        }
        CHECK(hero->GetPosition().z > 15 && dawn->PartyMembers().size() == 4);
        for (const auto& member : dawn->PartyMembers())
        {
            CHECK(member.Resolve() && member.Resolve()->GetPosition().z > 8.f);
        }
        for (int i = 0; i < 240 && flow.CurrentRegisteredID() != "Coast"; ++i)
        {
            step();
        }
        ready();
        CHECK(flow.CurrentRegisteredID() == "Coast");
        auto* coast = flow.CurrentScene();
        CHECK(!coast->LayoutBlocked() && coast->Phases().Current() == "Shore" && coast->AllowsPause());
        CHECK(coast->PartyMembers().size() == 4 && app.Items().Count("Kibidango") == 6);
        CHECK(app.Items().Count("Peach") == 3 && app.Progress().AllPurified());
        for (const auto& guardian : onitaiji::kGuardians)
        {
            CHECK(coast->PlacedPrefab(guardian.companion).Resolve());
        }
        auto* boat = coast->PlacedActor("CoastBoat").Resolve();
        auto* surf = coast->PlacedActor("CoastSurf").Resolve();
        CHECK(boat && surf);
        const float y = boat->GetPosition().y;
        const float z = surf->GetPosition().z;
        hero = dynamic_cast<Character*>(coast->PartyMembers().front().Resolve());
        CHECK(hero && coast->FindMarker("Pier"));
        const auto pier = coast->FindMarker("Pier")->position;
        for (int i = 0; i < 100; ++i)
        {
            hero->WalkToward(pier, 7.f, stepTime);
            step();
        }
        CHECK(hero->IsGrounded() && (hero->GetPosition() - pier).Length() < 1.f);
        CHECK(boat->GetPosition().y != y && surf->GetPosition().z != z);
        CHECK(fieldMessage(coast).find("犬丸") != std::string::npos);
        CHECK(coast->Phases().Current() == "BlackTide" && !coast->AllowsPause());
        CHECK(enemies().empty() && app.GetCameraManager()->HasTemporaryView());
        auto* lead = coast->PlacedPrefab("SurfCenter").Resolve();
        CHECK(lead && lead->GetPosition().z < -10.f);
        for (int i = 0; i < 140 && coast->Phases().Current() == "BlackTide"; ++i)
        {
            step();
        }
        CHECK(!app.GetCameraManager()->HasTemporaryView() && coast->AllowsPause());
        step(); // 退場した演者の破棄と第一陣の生成を待つ。
        CHECK(!coast->PlacedPrefab("SurfCenter").Resolve());
        auto repel = [&](auto* scene, const std::string& phase, int count)
        {
            CHECK(scene->Phases().Current() == phase);
            for (int i = 0; i < 20 && !scene->Phases().Objectives().at(phase).required; ++i)
            {
                step();
            }
            CHECK(scene->Phases().Objectives().at(phase).required == count);
            CHECK(app.GetAudioSystem()->GetStats().scene.file == "MidBoss.ogg");
            for (int frame = 0; frame < 900 && scene->Phases().Current() == phase; ++frame)
            {
                if (mode == "--coast-combat" && frame % 6 == 0)
                {
                    const auto key = frame % 90 == 0 ? toy::Button::DPadLeft :
                        frame % 18 == 0 ? toy::Button::North : toy::Button::East;
                    step(toy::InputState::FromPressed({toy::Button::L2, key}));
                }
                else
                {
                    if (mode == "--dawn")
                    {
                        for (auto handle : enemies())
                        {
                            handle.Resolve()->ReceiveHit({{"damage", 10000}});
                        }
                    }
                    step();
                }
            }
        };
        for (int wave = 1; wave <= 3; ++wave)
        {
            repel(coast, "Wave" + std::to_string(wave), wave + 2);
        }
        CHECK(coast->Phases().Current() == "ShoreClear" && enemies().empty());
        checkHeroBoard(true);
        CHECK(!hero->IsDefeated() && app.GetAudioSystem()->GetStats().scene.file == "Onigashima.ogg");
        hero->SetPosition(Vector3(0, 0, 7));
        confirm();
        CHECK(coast->Phases().Current() == "ShoreClear");
        // 戦闘後は仲間の位置が毎回違う。進路を塞がれたときは横へ回り込む。
        auto approach = [&](Vector3 destination, auto reached)
        {
            int detour{};
            for (int i = 0; i < 260 && !reached(); ++i)
            {
                const auto before = hero->GetPosition();
                const auto goal = detour > 0 ? before + Vector3(-1, 0, .5f) : destination;
                hero->WalkToward(goal, 7.f, stepTime);
                step();
                if (detour > 0)
                {
                    --detour;
                }
                else if ((hero->GetPosition() - before).Length() < .05f)
                {
                    detour = 6;
                }
            }
        };
        approach(pier, [&] { return (hero->GetPosition() - pier).Length() <= 1.f; });
        step();
        CHECK((hero->GetPosition() - pier).Length() < 2.f);
        CHECK(coast->Phases().Current() == "ShoreClear" && enemies().empty());
        checkHeroBoard(true);
        CHECK(coast->Hud().Text("Objective")->GetText().find("舟を調べる") != std::string::npos);
        step(toy::InputState::FromPressed({toy::Button::L2, toy::Button::South}));
        CHECK(coast->Phases().Current() == "ShoreClear");
        if (mode == "--dawn")
        {
            coast->PlacedPrefab("InumaruCompanion").Resolve()->ReceiveHit({{"damage", 10000}});
            step();
            CHECK(coast->PartyMembers().size() < 4);
        }
        const auto dock = boat->GetPosition();
        confirm();
        CHECK(coast->Phases().Current() == "Sailing" && !coast->AllowsPause());
        CHECK(app.GetCameraManager()->HasTemporaryView());
        const int provisions = app.Items().Count("Kibidango");
        for (int i = 0; i < 175; ++i)
        {
            step();
            CHECK(coast->PartyMembers().size() == 4);
            for (auto rider : coast->PartyMembers())
            {
                CHECK((rider.Resolve()->GetPosition() - boat->GetPosition()).Length() < 4.f);
            }
        }
        CHECK(!coast->AllowsPause() && boat->GetPosition().z < dock.z - 20.f);
        checkHeroBoard(false);
        CHECK(boat->GetPosition().x > dock.x && enemies().empty());
        for (int i = 0; i < 180 && flow.CurrentRegisteredID() == "Coast"; ++i)
        {
            step();
        }
        ready();
        CHECK(flow.CurrentRegisteredID() == "Onigashima");
        auto* island = flow.CurrentScene();
        CHECK(island->Phases().Current() == "Landing" && !island->AllowsPause());
        checkHeroBoard(false);
        CHECK(app.GetCameraManager()->HasTemporaryView());
        CHECK(app.Items().Count("Kibidango") == provisions && app.Items().Count("Peach") == 3);
        CHECK(island->PlacedActor("IslandBoat").Resolve());
        for (int i = 0; i < 160 && island->Phases().Current() == "Landing"; ++i)
        {
            step();
        }
        for (int i = 0; i < 12; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "Landed" && island->AllowsPause());
        checkHeroBoard(true);
        CHECK(!app.GetCameraManager()->HasTemporaryView() && !island->PlacedPrefab("Master").Resolve());
        CHECK(island->PartyMembers().size() == 4 && enemies().empty());
        for (auto rider : island->PartyMembers())
        {
            CHECK(rider.Resolve()->GetPosition().z > 80.f && rider.Resolve()->GetPosition().z < 92.f);
        }
        hero = dynamic_cast<Character*>(island->PartyMembers().front().Resolve());
        CHECK(hero && hero->IsGrounded() && hero->IsMovable());
        const auto beach = hero->GetPosition();
        for (int i = 0; i < 12; ++i)
        {
            step(toy::InputState::FromPressed({toy::Button::LeftStickUp}));
        }
        CHECK(hero->GetPosition().z < beach.z - 1.f);
        CHECK(island->Phases().Current() == "Landed" && enemies().empty());
        CHECK(island->FindMarker("ScentBreak"));
        CHECK(fieldMessage(island).find("鬼門の方") != std::string::npos);
        CHECK(island->Hud().Text("Objective")->GetText().find("青い光") != std::string::npos);
        for (int i = 0; i < 180 && island->Phases().Current() == "Landed"; ++i)
        {
            step(toy::InputState::FromPressed({toy::Button::LeftStickUp}));
        }
        CHECK(island->Phases().Current() == "IslandAmbush" && !island->AllowsPause());
        CHECK(enemies().empty());
        for (int i = 0; i < 60 && island->Phases().Current() == "IslandAmbush"; ++i)
        {
            step();
        }
        CHECK(island->AllowsPause() && island->PartyMembers().size() == 4);
        hero->SetInt("hp", 60);
        step(toy::InputState::FromPressed({toy::Button::LeftStickUp, toy::Button::L2, toy::Button::DPadLeft}));
        CHECK(hero->GetStatus()->hp > 60);
        repel(island, "IslandVanguard", 4);
        repel(island, "IslandFlank", 5);
        CHECK(island->Phases().Current() == "IslandClear" && !hero->IsDefeated());
        CHECK(app.GetAudioSystem()->GetStats().scene.file == "Onigashima.ogg");
        // 第一幕の開戦位置を越えても再び軍勢や師匠は出現しない。
        auto visible = [&](const char* id)
        {
            return island->PlacedActor(id).Resolve()->GetComponent<toy::MeshComponent>()->IsVisible();
        };
        auto peach = [&](toy::Button key)
        {
            step(toy::InputState::FromPressed({toy::Button::L2, key}));
            step();
        };
        auto* door = island->PlacedActor("OniGate").Resolve();
        const auto gate = door->GetPosition();
        CHECK(!visible("GateMark") && visible("OniGate"));
        approach(gate, [&] { return island->Phases().Current() != "IslandClear"; });
        CHECK(island->Phases().Current() == "IslandGateLife" && enemies().empty());
        CHECK(!island->PlacedPrefab("Master").Resolve());
        CHECK(visible("GateMark") && !visible("GateLife"));
        peach(toy::Button::DPadRight);
        CHECK(island->Phases().Current() == "IslandGateLife");
        hero->SetInt("hp", 100);
        peach(toy::Button::DPadLeft);
        CHECK(island->Phases().Current() == "IslandGateMemory" && visible("GateLife"));
        const auto nearGate = hero->GetPosition();
        hero->SetPosition(nearGate + Vector3(0, 0, 12));
        peach(toy::Button::DPadUp);
        CHECK(island->Phases().Current() == "IslandGateMemory" && !visible("GateMemory"));
        hero->SetPosition(nearGate);
        peach(toy::Button::DPadUp);
        CHECK(island->Phases().Current() == "IslandGatePurify" && visible("GateMemory"));
        peach(toy::Button::DPadRight);
        CHECK(island->Phases().Current() == "IslandGateOpening" && !island->AllowsPause());
        CHECK(visible("GatePurify") && app.GetCameraManager()->HasTemporaryView());
        for (int i = 0; i < 45; ++i)
        {
            step();
        }
        CHECK(!visible("GateMark") && door->GetPosition().y < gate.y);
        for (int i = 0; i < 40; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "IslandGateOpen" && island->AllowsPause());
        CHECK(!app.GetCameraManager()->HasTemporaryView() && !visible("OniGate"));
        CHECK(!door->GetComponent<toy::ColliderComponent>()->GetEnabled());
        CHECK(!visible("GateLife") && !visible("GateMemory") && !visible("GatePurify"));
        CHECK(app.Items().Count("Peach") == 3);
        approach(gate - Vector3(0, 0, 4), [&] { return hero->GetPosition().z < gate.z - 2.f; });
        CHECK(hero->GetPosition().z < gate.z && enemies().empty());
        CHECK(island->Phases().Current() == "IslandGateOpen");
        const auto altar = island->PlacedActor("OniAltar").Resolve()->GetPosition();
        if (mode == "--dawn")
        {
            island->PlacedPrefab("InumaruCompanion").Resolve()->ReceiveHit({{"damage", 10000}});
            step();
            CHECK(island->PartyMembers().size() < 4);
        }
        approach(altar, [&] { return island->Phases().Current() == "IslandAltarCaptive"; });
        step();
        auto* captiveBox = dynamic_cast<toy::MessageBoxActor*>(ui->GetTop());
        CHECK(captiveBox && captiveBox->IsOpen() && ui->IsGamePaused());
        CHECK(messageFrameVisible(island));
        CHECK(captiveBox->ShowAuto("割り込み") == 0);
        CHECK(captiveBox->ShowAuto("") == 0 && captiveBox->IsEnabled());
        CHECK(island->Phases().Current() == "IslandAltarCaptive" && !island->AllowsPause());
        CHECK(island->PlacedPrefab("Grandfather").Resolve()->GetPosition().y > altar.y + 1.f);
        CHECK(!island->PlacedPrefab("AltarMaster").Resolve() && app.GetCameraManager()->HasTemporaryView());
        for (int i = 0; i < 600 && island->Phases().Current() == "IslandAltarCaptive"; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "IslandAltarCaptive");
        for (int i = 0; i < 120 && island->Phases().Current() == "IslandAltarCaptive"; ++i)
        {
            confirm();
        }
        step();
        CHECK(island->Phases().Current() == "IslandAltarReveal" && !island->AllowsPause());
        CHECK(island->PlacedPrefab("AltarMaster").Resolve() && app.GetCameraManager()->HasTemporaryView());
        for (int i = 0; i < 400 && island->Phases().Current() == "IslandAltarReveal"; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "IslandAltarReveal");
        for (int i = 0; i < 120 && island->Phases().Current() == "IslandAltarReveal"; ++i)
        {
            confirm();
        }
        CHECK(island->Phases().Current() == "IslandAltarConfrontation");
        CHECK(enemies().empty());
        CHECK(island->PlacedPrefab("Grandfather").Resolve() && island->PlacedPrefab("AltarMaster").Resolve());
        for (int i = 0; i < 24; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "IslandAltarConfrontation" && enemies().empty());
        CHECK(app.GetCameraManager()->HasTemporaryView());
        for (int i = 0; i < 120 && island->Phases().Current() == "IslandAltarConfrontation"; ++i)
        {
            confirm();
        }
        CHECK(island->Phases().Current() == "IslandAltarDuel");
        step();
        CHECK(!app.GetCameraManager()->HasTemporaryView() && !island->PlacedPrefab("AltarMaster").Resolve());
        for (int i = 0; i < 40 && enemies().empty(); ++i)
        {
            step();
        }
        CHECK(island->PartyMembers().size() == 4);
        CHECK(enemies().size() == 1);
        CHECK(app.GetAudioSystem()->GetStats().scene.file == "ActBoss.ogg");
        auto* mentor = dynamic_cast<Character*>(enemies().front().Resolve());
        CHECK(mentor && mentor->DefinitionId() == "MasterBoss");
        auto* gauge = island->Hud().Gauge("BossHP");
        island->Hud().UpdateValues();
        CHECK(gauge && gauge->IsVisible() && gauge->Ratio() > 0.f);
        const auto initialHp = mentor->GetStatus()->hp;
        int strikes{};
        auto active = mentor->OnAttackActive().Subscribe([&](const auto&) { ++strikes; });
        for (int i = 0; i < 100; ++i)
        {
            step();
        }
        CHECK(strikes > 0);
        CHECK(mentor->GetStatus()->hp < initialHp);
        CHECK(gauge->Ratio() < 1.f);
        if (mode == "--coast-combat")
        {
            // 師匠が間合いを取る長さで決着時刻が変わる。削り続けている間は待ち、停滞を検出する。
            int lowestHp = mentor->GetStatus()->hp;
            int lastDamage{};
            for (int i = 0; i * stepTime < 120.f && island->Phases().Current() == "IslandAltarDuel"; ++i)
            {
                const auto targets = enemies();
                if (!targets.empty() && mentor->GetStatus()->hp < lowestHp)
                {
                    lowestHp = mentor->GetStatus()->hp;
                    lastDamage = i;
                }
                CHECK((i - lastDamage) * stepTime < 20.f);
                if (hero->IsMovable() && !targets.empty())
                {
                    hero->WalkToward(targets.front().Resolve()->GetPosition(), 6.f, stepTime);
                }
                const auto key = i % 90 == 0 ? toy::Button::DPadLeft :
                    i % 18 == 0 ? toy::Button::North : toy::Button::East;
                step(i % 6 == 0 ? toy::InputState::FromPressed({toy::Button::L2, key}) : toy::InputState{});
            }
        }
        else
        {
            mentor->ReceiveHit({{"damage", 10000}});
            step();
        }
        CHECK(island->Phases().Current() == "IslandAltarSilence" && !island->AllowsPause());
        CHECK(!gauge->IsVisible() && !island->PlacedPrefab("AltarMaster").Resolve());
        for (int i = 0; i < 180 && island->Phases().Current() == "IslandAltarSilence"; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "IslandAltarPromise");
        for (int i = 0; i < 28; ++i)
        {
            step();
        }
        CHECK(island->PlacedPrefab("AltarMaster").Resolve() && enemies().empty());
        CHECK(app.GetRenderer()->GetCameraPosition().y >
              island->PlacedPrefab("AltarMaster").Resolve()->GetPosition().y + 2.5f);
        CHECK(app.GetCameraManager()->HasTemporaryView() && !island->AllowsPause());
        CHECK(app.GetAudioSystem()->GetStats().scene.file == "Flashback.ogg");
        for (int i = 0; i < 260 && island->Phases().Current() == "IslandAltarPromise"; ++i)
        {
            confirm();
        }
        CHECK(island->Phases().Current() == "IslandAltarTruth");
        for (int i = 0; i < 30; ++i)
        {
            step();
        }
        CHECK(island->AllowsPause() && !app.GetCameraManager()->HasTemporaryView());
        CHECK(island->PlacedPrefab("Grandfather").Resolve() && island->PlacedPrefab("AltarMaster").Resolve());
        CHECK(enemies().empty() && !gauge->IsVisible());
        confirm();
        CHECK(island->Phases().Current() == "IslandAltarTruth" && visible("AltarBonds"));
        const auto rescue = altar + Vector3(0, 0, 3.5f);
        approach(rescue, [&] { return island->Hud().Text("Objective")->GetText().starts_with(app.GetInputSystem()->ButtonLabel(toy::InputAction::Confirm)); });
        confirm();
        CHECK(island->Phases().Current() == "IslandAltarRupture" && !island->AllowsPause());
        CHECK(app.GetCameraManager()->HasTemporaryView() && !hero->Gravity()->IsTickEnabled());
        for (int i = 0; i < 60; ++i)
        {
            step();
        }
        CHECK(!visible("AltarBonds") && visible("IslandSeal") && !visible("IslandCalamity"));
        for (int i = 0; i < 80; ++i)
        {
            step();
        }
        CHECK(!visible("IslandSeal") && visible("IslandCalamity"));
        const auto* disaster = island->PlacedActor("IslandCalamity").Resolve();
        const float risingY = disaster->GetPosition().y;
        for (int i = 0; i < 130; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "IslandAltarCalamity" && !island->AllowsPause());
        CHECK(disaster->GetPosition().y > risingY + 5.f);
        CHECK(app.GetCameraManager()->HasTemporaryView());
        CHECK(island->PlacedPrefab("Grandfather").Resolve()->GetPosition().x < altar.x - 3.f);
        CHECK(enemies().empty() && !visible("AltarBonds") && !visible("IslandSeal"));
        for (int i = 0; i < 140 && enemies().empty(); ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "IslandAltarBattle" && island->AllowsPause());
        CHECK(!app.GetCameraManager()->HasTemporaryView() && !visible("IslandCalamity"));
        CHECK(island->PartyMembers().size() == 4 && enemies().size() == 1);
        CHECK(app.GetAudioSystem()->GetStats().scene.file == "ActBoss.ogg");
        auto* calamity = dynamic_cast<Character*>(enemies().front().Resolve());
        CHECK(calamity && calamity->DefinitionId() == "Calamity");
        toy::kit::BossEncounter trackedCalamity;
        trackedCalamity.Track(*calamity);
        toy::kit::EventSource source;
        source.definitionId = calamity->DefinitionId();
        source.instanceId = calamity->GetTargetHandle().InstanceId();
        CHECK(trackedCalamity.Matches(source) && !trackedCalamity.MissingFor(3.f, 2.f));
        auto otherSource = source;
        ++otherSource.instanceId;
        CHECK(!trackedCalamity.Matches(otherSource));
        otherSource = source;
        otherSource.definitionId = "Other";
        CHECK(!trackedCalamity.Matches(otherSource));
        const auto maxHp = calamity->GetStatus()->maxHp;
        const auto battles = DirectionDocument(DefinitionPaths(assets), "Onigashima").Baseline().battles;
        const int transformHp = battles.at("Calamity").TransitionHP(maxHp);
        const auto checkBattleData = [&](const Character& body, const std::string& battle)
        {
            const auto actor = character::ReadCharacter(actorDir / DefinitionPaths::JsonFile(body.DefinitionId()));
            CHECK(actor.parameters.GetInt("maxHp") == body.GetStatus()->maxHp);
            if (!exerciseArts)
            {
                const auto original = character::ReadCharacterAsset(paths, DefinitionPaths::Character(body.DefinitionId()));
                CHECK(original.parameters.GetInt("maxHp") == body.GetStatus()->maxHp);
                const auto authored = DirectionDocument(paths, "Onigashima").Baseline().battles.at(battle);
                CHECK(authored == battles.at(battle));
            }
        };
        checkBattleData(*calamity, "Calamity");
        if (exerciseArts)
        {
            int slams{};
            int clawHits{};
            auto hits = calamity->OnAttackHit().Subscribe([&](const auto&) { ++clawHits; });
            auto attacks = calamity->OnAttackActive().Subscribe([&](const auto&) { ++slams; });
            for (int i = 0; i < 140; ++i)
            {
                step();
            }
            island->Hud().UpdateValues();
            CHECK(slams > 0 && calamity->GetStatus()->hp < maxHp);
            CHECK(clawHits > 0);
            CHECK(gauge->IsVisible() && std::abs(gauge->Ratio() - float(calamity->GetStatus()->hp) / maxHp) < .001f);
        }
        const auto checkCourt = [&](Character* boss)
        {
            const auto altarPoint = island->PlacedActor("OniAltar").Resolve()->GetPosition();
            const auto savedHero = hero->GetPosition();
            const auto savedBoss = boss->GetPosition();
            hero->SetPosition(altarPoint + Vector3(-5, 0, -1));
            boss->SetPosition(altarPoint + Vector3(5, 0, -1));
            step();
            CHECK(hero->GetPosition().z >= altarPoint.z + 4.f);
            CHECK(boss->GetPosition().z >= altarPoint.z + 5.f);
            hero->SetPosition(savedHero);
            boss->SetPosition(savedBoss);
            return 0;
        };
        if (exerciseArts)
        {
            CHECK(checkCourt(calamity) == 0);
        }
        const auto transformPoint = calamity->GetPosition() + Vector3(3, 0, 0);
        calamity->SetPosition(transformPoint);
        calamity->SetRotation(Quaternion(Vector3::UnitY, .65f));
        const auto transformForward = calamity->GetForward();
        const int beforeDamage = calamity->GetStatus()->hp;
        const int room = beforeDamage - transformHp - 1;
        CHECK(room >= 0);
        if (exerciseArts)
        {
            const int effective = std::min(room, 7);
            calamity->SetInt("defense", 3);
            calamity->ReceiveHit({{"damage", effective + 3}});
            CHECK(calamity->GetStatus()->hp == beforeDamage - effective);
        }
        calamity->SetInt("defense", 0);
        const int remaining = calamity->GetStatus()->hp - transformHp - 1;
        if (remaining > 0)
        {
            calamity->ReceiveHit({{"damage", remaining}});
        }
        CHECK(calamity->GetStatus()->hp == transformHp + 1);
        calamity->ReceiveHit({{"damage", mode == "--dawn" ? 1 : 10000}});
        calamity->ReceiveHit({{"damage", 10000}});
        CHECK(calamity->GetStatus()->hp == transformHp && !calamity->IsDefeated());
        step();
        step();
        CHECK(island->Phases().Current() == "IslandAltarTransform" && !island->AllowsPause());
        CHECK(enemies().empty() && island->PlacedPrefab("UnfoldingCalamity").Resolve());
        CHECK(trackedCalamity.Matches(source));
        CHECK((island->PlacedPrefab("UnfoldingCalamity").Resolve()->GetPosition() - transformPoint).Length() < .25f);
        CHECK((island->PlacedPrefab("UnfoldingCalamity").Resolve()->GetForward() - transformForward).Length() < .01f);
        CHECK(app.GetCameraManager()->HasTemporaryView() && !gauge->IsVisible());
        for (int i = 0; i < 140 && enemies().empty(); ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "IslandAltarAwakened" && island->AllowsPause());
        CHECK(!app.GetCameraManager()->HasTemporaryView() && !island->PlacedPrefab("UnfoldingCalamity").Resolve());
        CHECK(enemies().size() == 1);
        auto* awakened = dynamic_cast<Character*>(enemies().front().Resolve());
        CHECK(awakened && awakened->DefinitionId() == "CalamityAwakened");
        CHECK((awakened->GetPosition() - transformPoint).Length() < .25f);
        checkBattleData(*awakened, "Calamity");
        const int awakenedMax = awakened->GetStatus()->maxHp;
        const int awakenedHp = battles.at("Calamity").TransitionHP(awakenedMax);
        CHECK(awakened->GetStatus()->hp == awakenedHp);
        island->Hud().UpdateValues();
        CHECK(gauge->IsVisible() && std::abs(gauge->Ratio() - float(awakenedHp) / awakenedMax) < .001f);
        if (exerciseArts)
        {
            awakened->ReceiveHit({{"damage", 1}});
            step();
            CHECK(awakened->GetStatus()->hp < awakenedHp && island->Phases().Current() == "IslandAltarAwakened");
            std::set<std::uint64_t> shards;
            bool wingWarning{}, beamWarning{}, beamActive{}, heroHit{};
            Vector3 aim{}, escape{};
            int beforeBeam{};
            auto retaliation = awakened->OnAttackHit().Subscribe([&](const auto& event)
            {
                if (awakened->GetInt("OniTaiji.CalamityAttack").value_or(0) == 2 &&
                    event.target == hero->GetActorHandle().Resolve())
                {
                    heroHit = true;
                }
            });
            for (int i = 0; i < 220; ++i)
            {
                step();
                const auto line = island->Hud().Text("Objective")->GetText();
                wingWarning |= line.starts_with("六翼連弾") && shards.empty();
                if (line.starts_with("紅蓮砲") && !beamWarning)
                {
                    CHECK(!awakened->IsAttackColliderActive());
                    beamWarning = true;
                    aim = awakened->GetForward();
                    const auto onLine = awakened->GetPosition() + aim * 7.f;
                    hero->SetPosition(onLine);
                    escape = onLine + Vector3(aim.z, 0, -aim.x) * 5.f;
                    beforeBeam = hero->GetStatus()->hp;
                }
                if (beamWarning && awakened->IsAttacking())
                {
                    beamActive |= awakened->IsAttackColliderActive();
                    CHECK(Vector3::Dot(aim, awakened->GetForward()) > .999f);
                    if (mode == "--coast-combat")
                    {
                        hero->WalkToward(escape, 6.f, stepTime);
                    }
                }
                for (auto handle : actors->ActorsWith<toy::ColliderComponent>())
                {
                    auto* actor = handle.Resolve();
                    if (actor && actor->GetComponent<toy::ColliderComponent>()->HasFlag(toy::C_ENEMY_TEAM))
                    {
                        if (auto* shot = dynamic_cast<Projectile*>(Probe::FromActor(actor)))
                        {
                            shards.insert(shot->GetTargetHandle().InstanceId());
                        }
                    }
                }
                if (beamWarning && !awakened->IsAttacking())
                {
                    break;
                }
            }
            std::cout << "Calamity shards=" << shards.size() << " beamActive=" << beamActive
                      << " heroHit=" << heroHit << std::endl;
            CHECK(wingWarning && beamWarning && shards.size() == 6);
            // 回避時に仲間が射線へ入るかどうかは AI の行動次第。発射と主人公への命中を分けて検証する。
            CHECK(beamActive && island->Phases().Current() == "IslandAltarAwakened");
            CHECK(heroHit == (mode == "--dawn"));
            CHECK((hero->GetStatus()->hp < beforeBeam) == heroHit);
            CHECK(checkCourt(awakened) == 0);
        }
        awakened->ReceiveHit({{"damage", awakenedMax}});
        step();
        step();
        CHECK(island->Phases().Current() == "IslandAltarCoreExpose" && !island->AllowsPause());
        CHECK(!gauge->IsVisible() && visible("CalamityCore") && app.GetCameraManager()->HasTemporaryView());
        for (int i = 0; i < 85; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "IslandAltarCoreLife" && island->AllowsPause());
        CHECK(enemies().empty() && !app.GetCameraManager()->HasTemporaryView());
        const auto core = island->PlacedActor("CalamityCore").Resolve()->GetPosition();
        hero->SetPosition(Vector3(0, 0, 8));
        peach(toy::Button::DPadLeft);
        CHECK(island->Phases().Current() == "IslandAltarCoreLife" && !visible("GateLife"));
        approach(core, [&] { return (hero->GetPosition() - core).Length() < 4.5f; });
        peach(toy::Button::DPadRight);
        CHECK(island->Phases().Current() == "IslandAltarCoreLife");
        peach(toy::Button::DPadLeft);
        CHECK(island->Phases().Current() == "IslandAltarCoreMemory" && visible("GateLife"));
        peach(toy::Button::DPadUp);
        CHECK(island->Phases().Current() == "IslandAltarCorePurify" && visible("GateMemory"));
        peach(toy::Button::DPadRight);
        CHECK(island->Phases().Current() == "IslandAltarCoreCleansing" && visible("GatePurify"));
        CHECK(!island->AllowsPause() && app.GetCameraManager()->HasTemporaryView());
        for (int i = 0; i < 90; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "IslandAltarCoreSpirit" && !island->AllowsPause());
        CHECK(!visible("CalamityCore") && app.GetCameraManager()->HasTemporaryView());
        auto* spirit = island->PlacedPrefab("RasetsumaruSpirit").Resolve();
        CHECK(spirit && enemies().empty());
        auto* skin = spirit->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
        CHECK(skin && skin->GetOpacity() < .2f);
        for (int i = 0; i < 95; ++i)
        {
            step();
        }
        CHECK(skin->GetOpacity() > .6f && skin->GetOpacity() < .8f);
        CHECK(app.GetCameraManager()->HasTemporaryView() && !island->AllowsPause());
        CHECK(app.GetAudioSystem()->GetStats().scene.file == "Flashback.ogg");
        for (int i = 0; i < 320 && island->Phases().Current() == "IslandAltarCoreSpirit"; ++i)
        {
            confirm();
        }
        for (const char* cut : {"IslandAltarCoreMark", "IslandAltarCoreOffer"})
        {
            CHECK(island->Phases().Current() == cut && !island->AllowsPause());
            step();
            CHECK(app.GetCameraManager()->HasTemporaryView() && visible("HandMark"));
            auto* heroSkin = hero->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
            auto* mark = island->PlacedActor("HandMark").Resolve();
            for (int i = 0; i < 135; ++i)
            {
                step();
                // 会話に切り替わって向きや待機姿勢が変わっても、同じフレームの手首に追従する。
                Matrix4 wrist;
                CHECK(heroSkin && heroSkin->BoneWorld("hand_L", wrist));
                const auto expected = Vector3::Transform(Vector3::Zero, wrist) + Vector3(0, .04f, -.2f);
                CHECK((mark->GetPosition() - expected).Length() < .001f);
            }
            CHECK(island->Phases().Current() == cut && !island->AllowsPause());
            CHECK(app.GetCameraManager()->HasTemporaryView());
            const auto* master = island->PlacedPrefab("AltarMaster").Resolve();
            CHECK(master && (master->GetPosition() - hero->GetPosition()).Length() < 3.f);
            for (int i = 0; i < 240 && island->Phases().Current() == cut; ++i)
            {
                confirm();
            }
        }
        CHECK(island->Phases().Current() == "IslandAltarCoreShadowRise" && !island->AllowsPause());
        for (int i = 0; i < 25; ++i)
        {
            step();
        }
        auto* doubleBody = island->PlacedPrefab("Magakage").Resolve();
        CHECK(doubleBody && app.GetCameraManager()->HasTemporaryView());
        CHECK((hero->GetPosition() - doubleBody->GetPosition()).Length() < .3f);
        CHECK(doubleBody->GetForward().y > .95f);
        for (int i = 0; i < 52; ++i)
        {
            step();
        }
        CHECK(doubleBody->GetForward().y > .25f && doubleBody->GetForward().y < .95f);
        for (int i = 0; i < 110; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "IslandAltarCoreShadowReady" && !island->AllowsPause());
        CHECK(island->PlacedPrefab("Magakage").Resolve() == doubleBody);
        CHECK(doubleBody->GetForward().z > .99f);
        CHECK((hero->GetPosition() - doubleBody->GetPosition()).Length() > 5.f);
        const auto hasSolidColor = [](toy::kit::Prefab& cast)
        {
            toy::RenderQueue queue;
            cast.GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>()->GatherRenderItems(queue);
            for (const auto& item : queue.Items())
            {
                if (item.type == toy::RenderItemType::SkinnedMesh && item.depthWrite)
                {
                    return queue.GetSkinnedMeshPayload(item.payloadIndex).overrideColor;
                }
            }
            throw std::runtime_error("missing skinned body");
        };
        CHECK(hasSolidColor(*doubleBody) && !hasSolidColor(*hero));
        CHECK(visible("HandMark"));
        CHECK(island->PlacedPrefab("RasetsumaruSpirit").Resolve());
        for (int i = 0; i < 18; ++i)
        {
            step();
        }
        CHECK(app.GetCameraManager()->HasTemporaryView() && enemies().empty());
        for (int i = 0; i < 200 && island->Phases().Current() == "IslandAltarCoreShadowReady"; ++i)
        {
            confirm();
        }
        CHECK(island->Phases().Current() == "IslandAltarFinalBattle" && island->AllowsPause());
        CHECK(!visible("CalamityCore") && !app.GetCameraManager()->HasTemporaryView());
        CHECK(!visible("GateLife") && !visible("GateMemory") && !visible("GatePurify"));
        for (int i = 0; i < 35 && enemies().empty(); ++i)
        {
            step();
        }
        CHECK(app.Items().Count("Peach") == 3 && enemies().size() == 1);
        CHECK(!island->PlacedPrefab("Magakage").Resolve() && island->PartyMembers().size() == 4);
        auto* rival = dynamic_cast<Character*>(enemies().front().Resolve());
        CHECK(rival && rival->DefinitionId() == "MagakageBoss");
        CHECK(hasSolidColor(*rival) && !hasSolidColor(*hero));
        CHECK(gauge->IsVisible() && app.GetAudioSystem()->GetStats().scene.file == "ActBoss.ogg");
        checkBattleData(*rival, "MagakageBoss");
        const int rivalMaxHp = rival->GetStatus()->maxHp;
        const int splitHp = battles.at("MagakageBoss").TransitionHP(rivalMaxHp);
        if (exerciseArts)
        {
            const int reserve = rivalMaxHp - splitHp;
            // 吸命の試験では分身前に回復可能な HP が必要。
            CHECK(reserve >= 2);
            const int recoveryHp = rivalMaxHp - std::max(1, reserve / 3);
            int slashes{};
            auto slash = rival->OnAttackActive().Subscribe([&](const auto&) { ++slashes; });
            std::map<int, std::set<std::uint64_t>> projectiles;
            std::set<int> warnings;
            bool drained{}, cursed{};
            const auto duelCenter = rival->GetPosition();
            int incoming{};
            auto damageTaken = rival->OnDamaged().Subscribe([&](const auto& hit)
            {
                incoming += hit.amount;
            });
            auto received = hero->OnAttackReceived().Subscribe([&](const auto& hit)
            {
                cursed |= hit.parameters.GetInt("OniTaiji.PeachCurse").value_or(0) == 1;
            });
            for (int i = 0; i < 600 && projectiles[14].size() < 12; ++i)
            {
                // 一巡するまで被弾に耐え、呪印は放射線上で受ける。
                hero->SetInt("hp", 100);
                const int art = rival->GetInt("OniTaiji.ShadowArt").value_or(0);
                if (art == 2 && rival->GetStatus()->hp == rival->GetStatus()->maxHp)
                {
                    // 満タンだと吸命が命中しても回復量を検証できない。
                    rival->SetInt("hp", recoveryHp);
                }
                // 吸命は詠唱開始時の位置を狙う。黒炎の終了後から中央弾の着弾まで射線を保つ。
                const bool receiveDrain = !projectiles[22].empty() && art != 1 && !drained &&
                    (projectiles[12].empty() || art == 2);
                if (receiveDrain || art == 4)
                {
                    // 壁や仲間に遮られないよう、開けた決闘開始地点で受ける。
                    rival->SetPosition(duelCenter);
                    for (auto member : island->PartyMembers())
                    {
                        if (auto* ally = member.Resolve(); ally && ally != hero)
                        {
                            ally->SetPosition(rival->GetPosition() + Vector3(-5, 0, 0));
                        }
                    }
                    const auto offset = receiveDrain ? Vector3(0, 0, 3.f) : Vector3(1.04f, 0, 3.86f);
                    hero->SetPosition(duelCenter + offset);
                }
                // 分身への移行前に必ず専用技を一巡させる。
                if (rival->GetStatus()->hp < splitHp + reserve / 3)
                {
                    rival->SetInt("hp", recoveryHp);
                }
                const int hp = rival->GetStatus()->hp;
                incoming = 0;
                step();
                // 同じフレームで三獣の攻撃が当たった場合も、実際の回復量を判定する。
                drained |= rival->GetStatus()->hp + incoming > hp;
                const auto text = island->Hud().Text("Objective")->GetText();
                if (art > 0 && art <= 4 && text.starts_with(std::array{"黒炎弾", "吸命", "残響", "呪印"}[art - 1]))
                {
                    warnings.insert(art);
                }
                for (auto handle : actors->ActorsWith<toy::ColliderComponent>())
                {
                    auto* actor = handle.Resolve();
                    auto* collider = actor ? actor->GetComponent<toy::ColliderComponent>() : nullptr;
                    if (collider && collider->HasFlag(toy::C_ENEMY_TEAM))
                    {
                        if (auto* shot = dynamic_cast<Projectile*>(Probe::FromActor(actor)))
                        {
                            projectiles[collider->GetHitParameters().GetInt("damage").value_or(0)].insert(
                                shot->GetTargetHandle().InstanceId());
                        }
                    }
                }
            }
            for (int i = 0; i < 12; ++i)
            {
                step();
            }
            std::cout << "Shadow arts " << warnings.size() << " shots " << projectiles[22].size() << " "
                      << projectiles[12].size() << " " << projectiles[9].size() << " " << projectiles[14].size()
                      << " drain " << drained << " curse " << cursed << std::endl;
            CHECK(warnings.size() == 4 && projectiles[22].size() == 1 && projectiles[12].size() == 3);
            CHECK(projectiles[9].size() == 3 && projectiles[14].size() == 12);
            CHECK(drained && cursed);
            hero->SetInt("hp", 60);
            peach(toy::Button::DPadLeft);
            CHECK(hero->GetStatus()->hp <= 60);
            for (int i = 0; i < 85; ++i)
            {
                hero->SetInt("hp", 100);
                step();
            }
            hero->SetInt("hp", 60);
            peach(toy::Button::DPadLeft);
            CHECK(hero->GetStatus()->hp > 60);
            CHECK(slashes > 0 && rival->GetStatus()->hp < rival->GetStatus()->maxHp);
            CHECK(gauge->Ratio() < 1.f && island->Phases().Current() == "IslandAltarFinalBattle");
            // 呪印の検証後は三獣と敵の位置が毎回異なる。間合いに入ってから刀を振る。
            bool landed{};
            auto strike = hero->OnAttackHit().Subscribe([&](const auto& event)
            {
                landed |= event.target == rival->GetActorHandle().Resolve();
            });
            for (int i = 0; i < 140 && !landed; ++i)
            {
                rival->SetInt("hp", recoveryHp);
                if (hero->IsMovable())
                {
                    hero->WalkToward(rival->GetPosition(), 6.f, stepTime);
                }
                const bool inRange = GetDistanceXZ(*hero, rival->GetPosition()) < 1.8f;
                step(inRange ? toy::InputState::FromPressed({toy::Button::L2, toy::Button::East}) : toy::InputState{});
            }
            CHECK(landed);
        }
        // 最大 HP を超えず、分身への遷移直前から同じフレームで境界に到達させる。
        CHECK(island->Phases().Current() == "IslandAltarFinalBattle");
        const int untilSplit = rival->GetStatus()->hp - splitHp - 1;
        CHECK(untilSplit >= 0);
        if (untilSplit > 0)
        {
            rival->ReceiveHit({{"damage", untilSplit}});
        }
        CHECK(rival->GetStatus()->hp == splitHp + 1);
        rival->ReceiveHit({{"damage", mode == "--dawn" ? 1 : 9999}});
        CHECK(!rival->IsDefeated() && rival->GetStatus()->hp == splitHp);
        CHECK(waitForClones(island));
        // Actor 更新で生成された分身を次のシーン更新で HUD に反映する。
        step();
        CHECK(!gauge->IsVisible());
        CHECK(island->Hud().Text("Objective")->GetText().find("残り 3 体") != std::string::npos);
        CHECK(island->PartyMembers().size() == 4);
        for (auto handle : enemies())
        {
            auto* clone = dynamic_cast<Character*>(handle.Resolve());
            CHECK(clone && clone->DefinitionId() == "MagakageClone" && hasSolidColor(*clone));
        }
        if (mode == "--dawn")
        {
            const auto clones = enemies();
            clones[0].Resolve()->ReceiveHit({{"damage", 9999}});
            step();
            step();
            CHECK(island->Hud().Text("Objective")->GetText().find("残り 2 体") != std::string::npos);
            clones[1].Resolve()->ReceiveHit({{"damage", 9999}});
            clones[2].Resolve()->ReceiveHit({{"damage", 9999}});
        }
        fightClones(island, hero);
        CHECK(island->Phases().Current() == "IslandAltarFinalReturn");
        for (int i = 0; i < 40 && enemies().empty(); ++i)
        {
            step();
        }
        CHECK(enemies().size() == 1);
        auto* returned = dynamic_cast<Character*>(enemies().front().Resolve());
        CHECK(returned && returned->DefinitionId() == "MagakageBoss" && returned->GetStatus()->hp == splitHp);
        island->Hud().UpdateValues();
        CHECK(gauge->IsVisible() && std::abs(gauge->Ratio() - float(splitHp) / returned->GetStatus()->maxHp) < .001f);
        if (splitHp > 1)
        {
            returned->ReceiveHit({{"damage", std::min(10, splitHp - 1)}});
            step();
            CHECK(returned->GetStatus()->hp < splitHp && island->Phases().Current() == "IslandAltarFinalReturn");
        }
        chooseMercy(island);
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Village dawn, core purification and final battle passed" << std::endl;
        return 0;
    }
    if (invalidVillage)
    {
        openTitle(toy::Button::Confirm, 1);
        for (int i = 0; i < 300 && !(flow.IsSceneReady() && flow.CurrentRegisteredID() == "Title"); ++i)
        {
            step();
        }
        CHECK(flow.IsSceneReady() && flow.CurrentRegisteredID() == "Title");
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Invalid village fallback passed" << std::endl;
        return 0;
    }
    // 通しテストは敵の撃破を制御する。実戦の勝敗は専用モードで検証する。
    const bool liveCombat = mode == "--village-combat";
    if (liveCombat || mode == "--village" || mode == "--village-reverse" ||
        mode == "--village-field-last" || mode == "--village-snow-last")
    {
        openTitle(toy::Button::Confirm, 1);
        ready();
        auto* village = dynamic_cast<onitaiji::VillageScene*>(flow.CurrentScene());
        CHECK(flow.CurrentRegisteredID() == "Village" && village && !village->LayoutBlocked());
        CHECK(village->Phases().Current() == "Home" && village->AllowsPause());
        CHECK(app.GetAudioSystem()->GetStats().scene.file == "Village.ogg");
        auto* hero = dynamic_cast<Character*>(village->PartyMembers().front().Resolve());
        CHECK(hero && enemies().empty());
        using onitaiji::sound::Footing;
        CHECK(Footing("Field", {}) == "Grass" && Footing("Snow", {}) == "Snow");
        CHECK(Footing("Mountain", {}) == "Stone" && Footing("Onigashima", {}) == "Stone");
        CHECK(Footing("Village", Vector3(0, 0, 10)) == "Soil");
        CHECK(Footing("Village", Vector3(9, 0, 10)) == "Grass");
        CHECK(Footing("Village", Vector3(4.2f, 0, -21.5f)) == "Soil");
        CHECK(Footing("River", Vector3(12, 0, 10)) == "Grass");
        CHECK(Footing("River", Vector3(0, 0, 10)) == "Soil");
        SceneLayoutDesc rotated;
        PlacementDesc view;
        view.type = "Object/VillageView";
        view.position = Vector3(-17, 3.65f, -2.75f);
        view.rotation = Quaternion(Vector3::UnitY, Math::Pi * .5f);
        rotated.staticObjects.push_back(view);
        CHECK(Footing("Ending", view.position + Vector3(15, 0, 0), &rotated) == "Soil");
        CHECK(Footing("Ending", view.position + Vector3(0, 0, 15), &rotated) == "Grass");
        CHECK(Footing("Coast", {}) == "Sand" && Footing("River", {}) == "Gravel");
        auto* footsteps = hero->GetActorHandle().Resolve()->GetComponent<toy::SoundComponent>();
        CHECK(footsteps);
        const auto audio = app.GetAudioSystem()->GetStats();
        int contacts{};
        for (int i = 0; i < 24; ++i)
        {
            const float time = hero->MotionPlayer()->GetNormalizedTime();
            step(toy::InputState::FromPressed({toy::Button::LeftStickUp}));
            if (footsteps->IsPlaying())
            {
                // 走りは一周期約 0.67 秒。1 フレーム以内に接地点を通過したか。
                CHECK((time >= .33f && time < .41f) || (time >= .83f && time < .91f));
                ++contacts;
                footsteps->Stop();
            }
        }
        if (audio.ready && audio.effectsEnabled)
        {
            CHECK(contacts >= 2 && contacts <= 5);
        }
        auto walk = [&](float x, float z)
        {
            for (int i = 0; i < 240; ++i)
            {
                const bool reached = hero->WalkToward(Vector3(x, 0, z), 8.f, .05f);
                step();
                if (reached)
                {
                    break;
                }
            }
            for (int i = 0; i < 8; ++i)
            {
                step();
            }
            CHECK(hero->IsGrounded() && (hero->GetPosition() - Vector3(x,0,z)).Length() < 1.f);
        };
        auto greet = [&](bool grandpa)
        {
            const float x = grandpa ? -9.f : 9.f;
            walk(x, 2.5f);
            auto* hint = village->Hud().Text("InteractionHint");
            CHECK(hint->IsVisible() && hint->GetText().find(grandpa ? "お爺さん" : "お婆さん") != std::string::npos);
            auto* dialogueSteps = hero->GetActorHandle().Resolve()->GetComponent<toy::SoundComponent>();
            CHECK(dialogueSteps);
            dialogueSteps->Play();
            CHECK(dialogueSteps->IsPlaying() == (audio.ready && audio.effectsEnabled));
            confirm();
            CHECK(dynamic_cast<toy::MessageBoxActor*>(ui->GetTop()));
            CHECK(!dialogueSteps->IsPlaying());
            auto* speaker = dynamic_cast<Character*>(village->PlacedPrefab(grandpa ? "Grandfather" : "Grandmother").Resolve());
            CHECK(speaker && speaker->MotionPlayer()->CurrentClip() == 3);
            auto* other = dynamic_cast<Character*>(village->PlacedPrefab(grandpa ? "Grandmother" : "Grandfather").Resolve());
            CHECK(other);
            other->PlayAnimationOnce(3);
            const auto frozen = other->MotionPlayer()->GetNormalizedTime();
            const auto before = speaker->MotionPlayer()->GetNormalizedTime();
            step();
            CHECK(ui->IsGamePaused() && speaker->MotionPlayer()->GetNormalizedTime() > before);
            CHECK(other->MotionPlayer()->GetNormalizedTime() == frozen);
            for (int i = 0; i < 80 && ui->IsGamePaused(); ++i)
            {
                confirm();
            }
            CHECK(!ui->IsGamePaused());
            if (village->Phases().Current() != "OldFriends")
            {
                walk(0, 3);
            }
        };
        const bool first = mode != "--village-reverse";
        walk(0, 3);
        greet(first);
        CHECK(village->Phases().Current() == "Home");
        CHECK(village->Hud().Text("Objective")->GetText().find(first ? "お婆さん" : "お爺さん") != std::string::npos);
        greet(!first);
        CHECK(village->Phases().Current() == "FindShrine");
        CHECK(village->Hud().Text("Objective")->GetText().find("祠") != std::string::npos);
        const float side = first ? 1.f : -1.f;
        // 犬丸が走る前は祠の裏に回っても村に留まる。
        walk(side * 2.55f, -15.9f);
        walk(side * 4.2f, -17.6f);
        walk(side * 4.2f, -24);
        walk(0, -25);
        CHECK(flow.CurrentRegisteredID() == "Village");
        walk(side * 4.2f, -24);
        walk(side * 4.2f, -17.6f);
        walk(side * 2.55f, -15.9f);
        walk(0, -16.5f);
        CHECK(village->Hud().Text("InteractionHint")->IsVisible());
        confirm();
        CHECK(village->Phases().Current() == "OldPromise");
        CHECK(app.GetCameraManager()->HasTemporaryView() && !village->AllowsPause());
        for (int frame = 0; frame < 1.4f / stepTime; ++frame)
        {
            step();
        }
        const auto crestEye = app.GetRenderer()->GetCameraPosition();
        CHECK((crestEye - Vector3(0, 2.48f, -15.75f)).Length() < .1f);
        for (int frame = 0; frame < 2.f / stepTime && app.GetCameraManager()->HasTemporaryView(); ++frame)
        {
            step();
        }
        CHECK(!app.GetCameraManager()->HasTemporaryView() && village->AllowsPause());
        walk(0, 3);
        greet(first);
        greet(!first);
        CHECK(village->Phases().Current() == "HomeAgain");
        CHECK(village->Hud().Text("Objective")->GetText().find("自由に散策") != std::string::npos);
        const auto dog = village->PlacedPrefab("InumaruCompanion");
        CHECK(dog.Resolve() && !ui->IsGamePaused());
        CHECK(app.GetAudioSystem()->IsPlaying(toy::MusicLayer::Scene));
        CHECK(app.GetAudioSystem()->GetStats().scene.file == "Village.ogg");
        for (int i = 0; i < 100; ++i)
        {
            step();
        }
        CHECK(village->Phases().Current() == "HomeAgain");
        for (int i = 0; i < 240 && !ui->IsGamePaused(); ++i)
        {
            step();
        }
        CHECK(village->Phases().Current() == "Dusk");
        CHECK(app.GetAudioSystem()->GetStats().oneShots > 0);
        const auto* barking = dynamic_cast<Character*>(dog.Resolve());
        CHECK(barking && barking->MotionPlayer()->CurrentClip() == 8);
        step();
        CHECK(barking->MotionPlayer()->GetNormalizedTime() > 0.f);
        CHECK(!app.GetAudioSystem()->IsPlaying(toy::MusicLayer::Scene));
        CHECK(dynamic_cast<toy::MessageBoxActor*>(ui->GetTop()));
        for (int i = 0; i < 80 && ui->IsGamePaused(); ++i)
        {
            confirm();
        }
        step();
        CHECK(village->Phases().Current() == "InumaruRun");
        CHECK(app.GetCameraManager()->HasTemporaryView());
        const auto* runner = dynamic_cast<Character*>(dog.Resolve());
        CHECK(runner && runner->MotionPlayer()->CurrentClip() == 2);
        bool passedShrine{};
        for (int i = 0; i < 160 && village->Phases().Current() == "InumaruRun"; ++i)
        {
            CHECK(dog.Resolve());
            const auto pos = dog.Resolve()->GetPosition();
            if (pos.z < -19 && pos.z > -21)
            {
                CHECK(pos.x > 3.f);
                passedShrine = true;
            }
            step();
        }
        CHECK(passedShrine && village->Phases().Current() == "BeyondShrine");
        CHECK(!app.GetCameraManager()->HasTemporaryView() && !ui->IsGamePaused());
        CHECK(!dog.Resolve() || !dog.Resolve()->IsActive());
        CHECK(app.GetTimeOfDaySystem()->GetHour() == 18);
        walk(0, -14);
        CHECK(!dog.Resolve());
        CHECK(village->Hud().Text("Objective")->GetText().find("祠の奥") != std::string::npos);
        walk(side * 2.55f, -15.9f);
        walk(side * 4.2f, -17.6f);
        walk(side * 4.2f, -24);
        for (int i = 0; i < 40 && flow.IsSceneReady() && flow.CurrentRegisteredID() == "Village"; ++i)
        {
            hero->WalkToward(Vector3(0, 0, -25), 8.f, stepTime);
            step();
        }
        ready();
        auto* river = dynamic_cast<onitaiji::RiverScene*>(flow.CurrentScene());
        CHECK(river && !river->LayoutBlocked() && river->Phases().Current() == "Approach");
        CHECK(river->PlacedPrefab("InumaruCompanion").Resolve() && river->AllowsPause());
        CHECK(app.GetTimeOfDaySystem()->GetHour() == 18);
        const auto current = river->PlacedActor("RiverCurrent");
        CHECK(current.Resolve());
        const float startX = current.Resolve()->GetPosition().x;
        hero = dynamic_cast<Character*>(river->PartyMembers().front().Resolve());
        CHECK(hero);
        auto& riverHud = river->GetActorHud();
        const auto board = riverHud.Track(*hero, {"桃太郎"});
        CHECK(board && riverHud.IsVisible(board));
        const auto fruit = river->PlacedActor("RiverPeach");
        CHECK(fruit.Resolve());
        const auto* skin = fruit.Resolve()->GetComponent<toy::MeshComponent>();
        CHECK(skin && !skin->IsVisible());
        const auto upstream = fruit.Resolve()->GetPosition();
        walk(-2, 2.35f);
        CHECK(river->Phases().Current() == "Riverbank");
        CHECK(river->Phases().CurrentType() == PhaseType::Cutscene);
        CHECK(!riverHud.IsVisible(board));
        CHECK(!river->Hud().Gauge("PlayerHP")->IsVisible());
        CHECK(current.Resolve()->GetPosition().x != startX);
        CHECK(fieldMessage(river).find("川上") != std::string::npos);
        CHECK(skin->IsVisible() && app.GetCameraManager()->HasTemporaryView());
        CHECK(std::abs(fruit.Resolve()->GetRotation().y) > .95f);
        bool sawPeach{};
        bool sawSeal{};
        float lastX = upstream.x;
        for (int i = 0; i < 260 && river->Phases().Current() == "Riverbank"; ++i)
        {
            step();
            const auto pos = fruit.Resolve()->GetPosition();
            CHECK(pos.x >= lastX - .001f);
            lastX = pos.x;
            const auto text = fieldMessage(river);
            sawPeach |= pos.x > upstream.x + 2.f && pos.x < -4.f && text.find("ドンブラコ") != std::string::npos;
            sawSeal |= text.find("首輪") != std::string::npos && std::abs(fruit.Resolve()->GetRotation().y) < .1f;
        }
        CHECK(sawPeach && sawSeal && river->Phases().Current() == "MarkedPeach");
        CHECK(riverHud.IsVisible(board));
        riverHud.Remove(board);
        CHECK(!app.GetCameraManager()->HasTemporaryView() && !ui->IsGamePaused());
        CHECK((fruit.Resolve()->GetPosition() - river->FindMarker("PeachShallows")->position).Length() < .12f);
        walk(-2, 7);
        walk(-2, 2.35f);
        CHECK(skin->IsVisible() && river->Phases().Current() == "MarkedPeach");
        CHECK(river->Phases().CurrentType() == PhaseType::Story);
        for (const auto* id : {"PlayerHP", "PlayerMP", "MagicCooldown"})
        {
            CHECK(!river->Hud().Gauge(id)->IsVisible());
        }
        for (const auto* id : {"BossHP", "InumaruHP", "HisuiHP", "SarukichiHP"})
        {
            auto* gauge = river->Hud().Gauge(id);
            CHECK(gauge && !gauge->IsVisible());
        }
        // 値が 0 でも供給元があれば表示し、解除すると再び隠す。
        const auto registration = river->Hud().BindGauge("BossHP", [] { return 0.f; });
        step();
        CHECK(river->Hud().Gauge("BossHP")->IsVisible());
        CHECK(river->Hud().UnbindGauge("BossHP", registration));
        step();
        CHECK(!river->Hud().Gauge("BossHP")->IsVisible());
        const auto memoryPeach = river->PlacedActor("MemoryPeach");
        CHECK(memoryPeach.Resolve());
        auto* oldSkin = memoryPeach.Resolve()->GetComponent<toy::MeshComponent>();
        CHECK(oldSkin && !oldSkin->IsVisible());
        auto* prompt = river->Hud().Text("InteractionHint");
        CHECK(prompt && !prompt->IsVisible());
        walk(2, 2);
        walk(1, -2.65f);
        CHECK(prompt->IsVisible() && prompt->GetText().find("桃に触れる") != std::string::npos);
        const auto beforeMemory = hero->GetPosition();
        confirm();
        CHECK(river->Phases().Current() == "Touch");
        for (int i = 0; i < 50 && !ui->IsGamePaused(); ++i)
        {
            step();
        }
        CHECK(river->Phases().Current() == "Memory" && ui->IsGamePaused());
        CHECK(dynamic_cast<toy::MessageBoxActor*>(ui->GetTop()));
        CHECK(app.GetTimeOfDaySystem()->GetHour() == 6);
        CHECK(!skin->IsVisible() && oldSkin->IsVisible());
        CHECK(river->GetPostEffect().Current().stage0.type == toy::PostEffectType::Sepia);
        CHECK(app.GetAudioSystem()->GetStats().scene.file == "Flashback.ogg");
        for (const auto* role : {"YoungMaster", "Rasetsumaru"})
        {
            auto* actor = dynamic_cast<Character*>(river->PlacedPrefab(role).Resolve());
            CHECK(actor && actor->DefinitionId() == role && actor->MotionPlayer());
        }
        for (int i = 0; i < 100 && ui->IsGamePaused(); ++i)
        {
            confirm();
        }
        step();
        CHECK(river->Phases().Current() == "Release");
        const auto origin = memoryPeach.Resolve()->GetPosition();
        for (int i = 0; i < 160 && river->Phases().Current() == "Release"; ++i)
        {
            step();
        }
        CHECK(river->Phases().Current() == "Awaken");
        CHECK(river->GetPostEffect().Current().stage0.type == toy::PostEffectType::Sepia);
        CHECK(app.GetAudioSystem()->GetStats().scene.file == "Flashback.ogg");
        CHECK(memoryPeach.Resolve()->GetPosition().x > origin.x + 9.f);
        for (int i = 0; i < 45; ++i)
        {
            step();
        }
        CHECK(river->Phases().Current() == "AfterMemory" && !ui->IsGamePaused());
        CHECK(app.GetAudioSystem()->GetStats().scene.file.empty());
        CHECK(skin->IsVisible() && !oldSkin->IsVisible());
        CHECK(river->GetPostEffect().Current().stage0.type != toy::PostEffectType::Sepia);
        CHECK(!app.GetCameraManager()->HasTemporaryView() && app.GetTimeOfDaySystem()->GetHour() == 18);
        CHECK(river->PlacedPrefab("InumaruCompanion").Resolve());
        CHECK((hero->GetPosition() - beforeMemory).Length() < .2f);
        CHECK(!prompt->IsVisible());
        confirm();
        CHECK(river->Phases().Current() == "AfterMemory");
        CHECK(app.GetAudioSystem()->GetStats().scene.file.empty());
        walk(2, 4);
        for (int i = 0; i < 90 && flow.IsSceneReady() && flow.CurrentRegisteredID() == "River"; ++i)
        {
            hero->WalkToward(Vector3(0, 0, 18), 8.f, stepTime);
            step();
        }
        ready();
        village = dynamic_cast<onitaiji::VillageScene*>(flow.CurrentScene());
        CHECK(village && village->Phases().Current() == "AskElders");
        CHECK(app.GetTimeOfDaySystem()->GetHour() == 18);
        hero = dynamic_cast<Character*>(village->PartyMembers().front().Resolve());
        CHECK(hero && hero->GetPosition().z < -14.f);
        walk(0, 3);
        greet(first);
        CHECK(village->Phases().Current() == "AskElders");
        CHECK(village->Hud().Text("Objective")->GetText().find(first ? "お婆さん" : "お爺さん") != std::string::npos);
        greet(!first);
        CHECK(village->Phases().Current() == "OldFriends" && !ui->IsGamePaused());
        CHECK(app.Items().Count("Peach") == 3 && app.Progress().HasAllPeaches());
        const auto shrine = village->PlacedActor("PeachShrine");
        CHECK(shrine.Resolve());
        const auto glowCount = [&]()
        {
            int count{};
            for (const auto* id : {"FieldGlow", "SnowGlow", "MountainGlow"})
            {
                auto* peach = village->PlacedActor(id).Resolve();
                CHECK(peach);
                auto* light = peach->GetComponent<toy::PointLightComponent>();
                const bool visible = peach->GetComponent<toy::MeshComponent>()->IsVisible();
                CHECK(visible == (light && light->IsEnabled() && light->GetIntensity() > 0.f));
                count += visible;
            }
            return count;
        };
        CHECK(glowCount() == 0);
        int peak{};
        for (int i = 0; i < 280 && !ui->IsGamePaused(); ++i)
        {
            step();
            const int count = glowCount();
            if (count > peak)
            {
                CHECK(count == peak + 1 && app.GetCameraManager()->HasTemporaryView());
                peak = count;
            }
        }
        CHECK(peak == 3 && glowCount() == 0);
        CHECK(app.GetTimeOfDaySystem()->GetHour() == 21);
        CHECK(shrine.Resolve()->GetComponent<toy::PrimitiveComponent>());
        CHECK(village->Phases().Current() == "PeachSecret" && ui->IsGamePaused());
        for (int i = 0; i < 100 && ui->IsGamePaused(); ++i)
        {
            confirm();
        }
        walk(0, 3);
        CHECK(village->Phases().Current() == "NightShrine" && !app.GetCameraManager()->HasTemporaryView());
        CHECK(village->Hud().Text("Objective")->GetText().find("光の柱") != std::string::npos);
        walk(0, -16.5f);
        CHECK(village->Hud().Text("Objective")->GetText().find("脈打") != std::string::npos);
        const auto stele = village->PlacedActor("OathStele");
        CHECK(stele.Resolve() && village->Hud().Text("InteractionHint")->IsVisible());
        const auto goal = stele.Resolve()->GetPosition();
        auto* stone = stele.Resolve()->GetComponent<toy::MeshComponent>();
        auto* beam = shrine.Resolve()->GetComponent<toy::PrimitiveComponent>();
        CHECK(stone && !stone->IsVisible() && beam && beam->IsVisible());
        confirm();
        CHECK(village->Phases().Current() == "Unseal");
        bool resonated{}, rising{};
        for (int i = 0; i < 220 && village->Phases().Current() == "Unseal"; ++i)
        {
            step();
            resonated |= glowCount() == 3 && beam->IsVisible() && !stone->IsVisible()
                      && app.GetCameraManager()->HasTemporaryView();
            if (stone->IsVisible())
            {
                CHECK(resonated && glowCount() == 0 && !beam->IsVisible());
                rising |= stele.Resolve()->GetPosition().y < goal.y - 1.f;
            }
        }
        CHECK(rising && stone->IsVisible() && (stele.Resolve()->GetPosition() - goal).Length() < .01f);
        CHECK(!app.GetCameraManager()->HasTemporaryView() && !village->GetPostEffect().HasPostEffectOverride());
        CHECK(village->Phases().Current() == "Stele" && !ui->IsGamePaused());
        walk(0, -12);
        CHECK(!village->Hud().Text("InteractionHint")->IsVisible());
        walk(0, -16.5f);
        CHECK(village->Hud().Text("InteractionHint")->GetText().find("石碑") != std::string::npos);
        const auto beforeOath = hero->GetPosition();
        confirm();
        CHECK(village->Phases().Current() == "TouchStele");
        for (int i = 0; i < 50 && !ui->IsGamePaused(); ++i)
        {
            step();
        }
        CHECK(village->Phases().Current() == "FourOaths" && ui->IsGamePaused());
        CHECK(!stone->IsVisible() && app.GetTimeOfDaySystem()->GetHour() == 6);
        CHECK(village->GetPostEffect().Current().stage0.type == toy::PostEffectType::Sepia);
        CHECK(app.GetAudioSystem()->GetStats().scene.file == "Flashback.ogg");
        for (const auto* role : {"YoungMaster", "Rasetsumaru", "YoungGrandfather", "YoungGrandmother"})
        {
            auto* actor = dynamic_cast<Character*>(village->PlacedPrefab(role).Resolve());
            CHECK(actor && actor->DefinitionId() == role && actor->MotionPlayer());
        }
        for (int i = 0; i < 180 && ui->IsGamePaused(); ++i)
        {
            confirm();
        }
        step();
        CHECK(village->Phases().Current() == "OathBreak" && app.GetCameraManager()->HasTemporaryView());
        CHECK(app.GetAudioSystem()->GetStats().scene.file == "Flashback.ogg");
        for (int i = 0; i < 45; ++i)
        {
            step();
        }
        CHECK(village->Phases().Current() == "AfterOath" && app.GetTimeOfDaySystem()->GetHour() == 21);
        CHECK(app.GetAudioSystem()->GetStats().scene.file.empty());
        CHECK(stone->IsVisible() && !village->GetPostEffect().HasPostEffectOverride());
        CHECK(!app.GetCameraManager()->HasTemporaryView() && !village->Hud().Text("InteractionHint")->IsVisible());
        CHECK((hero->GetPosition() - beforeOath).Length() < .2f);
        const auto companion = village->PlacedPrefab("InumaruCompanion");
        CHECK(companion.Resolve() && (companion.Resolve()->GetPosition() - beforeOath).Length() > 3.f);
        for (int i = 0; i < 80 && !ui->IsGamePaused(); ++i)
        {
            step();
        }
        CHECK(ui->IsGamePaused() && dynamic_cast<toy::MessageBoxActor*>(ui->GetTop()));
        CHECK(app.GetCameraManager()->HasTemporaryView() && village->Phases().Current() == "AfterOath");
        for (int i = 0; i < 160 && ui->IsGamePaused(); ++i)
        {
            confirm();
        }
        step();
        CHECK(app.Items().Count("Peach") == 3 && village->Phases().Current() == "PromiseKept");
        CHECK(companion.Resolve() && !ui->IsGamePaused() && !app.GetCameraManager()->HasTemporaryView());
        CHECK(fieldMessage(village).find("羅刹丸") != std::string::npos);
        auto startDefense = [&]()
        {
            checkParty({"Momotaro"});
            int dark{};
            for (int i = 0; i < 230 && !ui->IsGamePaused(); ++i)
            {
                step();
                int count{};
                for (int j = 1; j <= 6; ++j)
                {
                    auto* lamp = village->PlacedActor("StoneLantern" + std::to_string(j)).Resolve();
                    CHECK(lamp && lamp->GetComponent<toy::PointLightComponent>());
                    count += !lamp->GetComponent<toy::PointLightComponent>()->IsEnabled();
                }
                CHECK(count == dark || count == dark + 2);
                dark = count;
                CHECK(enemies().empty());
            }
            CHECK(dark == 6 && ui->IsGamePaused() && village->Phases().Current() == "ShadowWarning");
            for (int i = 0; i < 80 && ui->IsGamePaused(); ++i)
            {
                confirm();
            }
            for (int i = 0; i < 20; ++i)
            {
                step();
            }
            CHECK(village->Phases().Current() == (app.Progress().PeachPowersUnlocked() ? "PeachPowers" : "ShadowBattle"));
            CHECK(!app.GetCameraManager()->HasTemporaryView());
            checkParty({"Momotaro", "InumaruCompanion"});
            CHECK(enemies().size() == 1);
        };
        startDefense();
        CHECK(!companion.Resolve());
        auto usePower = [&](toy::Button key)
        {
            step(toy::InputState::FromPressed({toy::Button::L2, key}));
            step();
        };
        auto* seal = village->PlacedActor("ShadowSeal").Resolve()->GetComponent<toy::MeshComponent>();
        usePower(toy::Button::DPadUp);
        CHECK(!seal->IsVisible() && !app.Progress().PeachPowersUnlocked());
        auto beast = enemies().front();
        auto* shadow = dynamic_cast<Character*>(beast.Resolve());
        CHECK(shadow && shadow->DefinitionId() == "ShadowBeast");
        const int initialHp = shadow->GetStatus()->hp;
        for (int i = 0; i < 160 && shadow->GetStatus()->hp == initialHp; ++i)
        {
            step();
        }
        CHECK(shadow->GetStatus()->hp < initialHp);
        bool playerAttack{};
        for (int i = 0; i < 60 && !playerAttack; ++i)
        {
            step(toy::InputState::FromPressed({toy::Button::L2, toy::Button::East}));
            playerAttack = hero->IsAttacking();
        }
        CHECK(playerAttack);
        // 通常入力だけで犬丸と共闘し、退場してから復活するまでの空白を確認する。
        for (int i = 0; i < 520 && beast.Resolve() && !beast.Resolve()->IsDefeated(); ++i)
        {
            if (i % 12 == 0)
            {
                step(toy::InputState::FromPressed({toy::Button::L2, toy::Button::North}));
            }
            else
            {
                step();
            }
        }
        CHECK(!hero->IsDefeated() && (!beast.Resolve() || beast.Resolve()->IsDefeated()));
        for (int i = 0; i < 70; ++i)
        {
            step();
            CHECK(enemies().empty());
        }
        for (int i = 0; i < 140 && enemies().empty(); ++i)
        {
            step();
        }
        CHECK(enemies().size() == 1 && enemies().front().InstanceId() != beast.InstanceId());
        const auto revived = enemies().front();
        for (int i = 0; i < 40 && !ui->IsGamePaused(); ++i)
        {
            step();
        }
        CHECK(village->Phases().Current() == "PeachLesson" && ui->IsGamePaused());
        CHECK(!app.Progress().PeachPowersUnlocked());
        for (int i = 0; i < 130 && ui->IsGamePaused(); ++i)
        {
            confirm();
        }
        step();
        CHECK(village->Phases().Current() == "PeachPowers" && app.Progress().PeachPowersUnlocked());
        CHECK(revived.Resolve() && !app.GetCameraManager()->HasTemporaryView());
        auto* dogFighter = dynamic_cast<Character*>(village->PartyMembers().back().Resolve());
        CHECK(dogFighter);
        hero->SetInt("hp", 20);
        dogFighter->SetInt("hp", 20);
        const auto lifeSound = assets.GetSoundEffect(toy::Mount::Definitions, "SE/Peach/Life.wav");
        const auto lifeRefs = lifeSound.use_count();
        const auto audioStats = app.GetAudioSystem()->GetStats();
        CHECK(village->Hud().ManualType("CommandBar") == toy::kit::HudSlotType::Panel);
        step(toy::InputState::FromPressed({toy::Button::DPadLeft, toy::Button::DPadUp}));
        CHECK(!seal->IsVisible() && hero->GetStatus()->hp == 20);
        step(toy::InputState::FromPressed({toy::Button::L2, toy::Button::DPadDown}));
        CHECK(hero->GetStatus()->hp == 20 && dogFighter->GetStatus()->hp == 20);
        step(toy::InputState::FromPressed({toy::Button::L2, toy::Button::DPadLeft}));
        step();
        CHECK(hero->GetStatus()->hp == 60 && dogFighter->GetStatus()->hp == 60);
        if (audioStats.ready && audioStats.effectsEnabled)
        {
            CHECK(lifeSound.use_count() == lifeRefs + 1);
        }
        usePower(toy::Button::DPadLeft);
        CHECK(hero->GetStatus()->hp == 60 && dogFighter->GetStatus()->hp == 60);
        if (audioStats.ready && audioStats.effectsEnabled)
        {
            CHECK(lifeSound.use_count() == lifeRefs + 1);
        }
        CHECK(village->Hud().Text("PeachKeys")->GetText().find("秒") != std::string::npos);
        usePower(toy::Button::DPadRight);
        CHECK(!seal->IsVisible() && village->Phases().Current() == "PeachPowers");
        hero->SetPosition(Vector3(0, 0, 3));
        usePower(toy::Button::DPadUp);
        CHECK(seal->IsVisible());
        usePower(toy::Button::DPadRight);
        CHECK(seal->IsVisible() && village->Phases().Current() == "PeachPowers");
        const auto drop = revived.Resolve()->GetPosition();
        if (!first)
        {
            // 復活待ちの間に浄化しても、すでに倒した場所から木札を拾える。
            revived.Resolve()->ReceiveHit({{"damage", 10000}});
            for (int i = 0; i < 30; ++i)
            {
                step();
            }
            CHECK(enemies().empty());
        }
        hero->SetPosition(Vector3(0, 0, -15));
        usePower(toy::Button::DPadRight);
        CHECK(!seal->IsVisible() && village->Phases().Current() == "SealPurified");
        CHECK(app.Items().Count("Peach") == 3);
        CHECK(village->PlacedActor("StoneLantern1").Resolve()->GetComponent<toy::PointLightComponent>()->IsEnabled());
        if (first)
        {
            CHECK(revived.Resolve() && !revived.Resolve()->IsDefeated());
            revived.Resolve()->ReceiveHit({{"damage", 10000}});
        }
        for (int i = 0; i < 180; ++i)
        {
            step();
            CHECK(enemies().empty());
        }
        CHECK(village->Phases().Current() == "BlackTablet");
        hero->SetPosition(Vector3(0, 0, 12));
        confirm();
        CHECK(village->Phases().Current() == "BlackTablet" && !ui->IsGamePaused());
        hero->SetPosition(drop);
        step();
        CHECK(village->Hud().Text("Objective")->GetText().find("木札を拾う") != std::string::npos);
        confirm();
        CHECK(app.GetCameraManager()->HasTemporaryView());
        CHECK(fieldMessage(village).find("金色の紋") != std::string::npos);
        for (int i = 0; i < 60 && !ui->IsGamePaused(); ++i)
        {
            step();
        }
        CHECK(village->Phases().Current() == "TabletMemory" && ui->IsGamePaused());
        for (int i = 0; i < 150 && ui->IsGamePaused(); ++i)
        {
            confirm();
        }
        step();
        CHECK(village->Phases().Current() == "EldersSilent" && !ui->IsGamePaused());
        CHECK(enemies().empty() && app.Items().Count("Peach") == 3);
        CHECK(village->Hud().Text("Objective")->GetText().find("師匠の杖") != std::string::npos);
        if (!first)
        {
            auto* guard = village->PlacedPrefab("VillageGuard").Resolve();
            CHECK(guard);
            guard->ReceiveHit({{"damage", 10000}});
        }
        bool sawPillar{};
        for (int i = 0; i < 210 && !ui->IsGamePaused(); ++i)
        {
            step();
            if (village->Phases().Current() == "PillarRises" &&
                fieldMessage(village).find("黒い光") != std::string::npos)
            {
                CHECK(app.GetCameraManager()->HasTemporaryView());
                sawPillar = true;
            }
        }
        CHECK(sawPillar && village->Phases().Current() == "IslandSeal" && ui->IsGamePaused());
        CHECK(village->PartyMembers().size() == 1);
        CHECK(village->PlacedPrefab("InumaruCompanion").Resolve());
        for (int i = 0; i < 180 && ui->IsGamePaused(); ++i)
        {
            confirm();
        }
        step();
        CHECK(village->Phases().Current() == "SealRevealed" && !app.GetCameraManager()->HasTemporaryView());
        CHECK(village->Hud().Text("Objective")->GetText().find("お爺さん") != std::string::npos);
        walk(0, 3);
        greet(true);
        CHECK(village->Phases().Current() == "RevisitLands");
        CHECK(village->Hud().Text("Objective")->GetText().find("草原・雪原・山岳") != std::string::npos);
        CHECK(!app.GetCameraManager()->HasTemporaryView() && app.Progress().PeachPowersUnlocked());
        CHECK(app.Items().Count("Peach") == 3 && app.GetTimeOfDaySystem()->GetHour() == 21);
        if (first)
        {
            auto checkBattle = [&](toy::kit::IScene& scene)
            {
                const auto remaining = enemies();
                const auto* player = scene.PartyMembers().front().Resolve();
                if (!remaining.empty() || !player || player->IsDefeated())
                {
                    throw std::runtime_error("Combat failed in " + scene.Phases().Current() +
                        ", enemies=" + std::to_string(remaining.size()) +
                        ", player=" + (player && !player->IsDefeated() ? "alive" : "defeated"));
                }
            };
            auto history = flow.WatchPhases();
            std::set<std::string> visited;
            auto travel = [&](int index, const std::string& destination)
            {
                step(toy::InputState::FromPressed({toy::Button::Start}));
                auto* list = dynamic_cast<toy::ChoiceListActor*>(ui->GetTop());
                CHECK(flow.IsPauseMenuOpen() && list && list->GetItemCount() == 5);
                list->SetSelectedIndex(index);
                list->Decide();
                for (int frame = 0; frame < 20 && flow.IsSceneReady(); ++frame)
                {
                    step();
                }
                ready();
                CHECK(flow.CurrentRegisteredID() == destination);
                auto* scene = flow.CurrentScene();
                const auto home = app.Progress().ShadowOniDefeated() ? "ShadowOniDefeated" :
                    app.Progress().ThirdWaveCleared() ? "ThirdWaveCleared" :
                    app.Progress().SecondWaveCleared() ? "SecondWaveCleared" :
                    app.Progress().FirstWaveCleared() ? "FirstWaveCleared" :
                    app.Progress().SawSealMemory() ? "AfterSealMemory" :
                    app.Progress().GrandmotherHealed() ? "GrandmotherHealed" :
                    app.Progress().GrandmotherFound() ? "GrandmotherFound" :
                    (app.Progress().AllPurified() ? "SilentVillage" : "RevisitLands");
                CHECK(scene->Phases().Current() == (destination == "Village" ? home : "Revisit"));
                if (destination != "Village")
                {
                    CHECK(scene->Phases().ProgressValue("PurifiedRegions") == app.Progress().PurifiedCount());
                }
                CHECK(app.Progress().CanRevisit() && app.Progress().PeachPowersUnlocked());
                CHECK(app.Items().Count("Peach") == 3 && app.Progress().HasAllPeaches());
                CHECK(enemies().empty() && scene->DropPlacements().empty());
                CHECK(!scene->PlacedPrefab("Master").Resolve());
                if (destination == "Village" && app.Progress().AllPurified())
                {
                    CHECK(!app.Progress().ReturningHome());
                    CHECK(!scene->PlacedPrefab("Grandfather").Resolve() && !scene->PlacedPrefab("Grandmother").Resolve());
                    auto* granny = scene->PlacedPrefab("FallenGrandmother").Resolve();
                    CHECK(granny && (std::abs(granny->GetRotation().z) > .65f) == !app.Progress().GrandmotherHealed());
                    for (int n = 1; n <= 6; ++n)
                    {
                        auto* lamp = scene->PlacedActor("StoneLantern" + std::to_string(n)).Resolve();
                        CHECK(lamp && !lamp->GetComponent<toy::PointLightComponent>()->IsEnabled());
                    }
                    auto inspect = [&](const char* id, const char* prompt)
                    {
                        auto* marker = scene->FindMarker(id);
                        CHECK(marker);
                        scene->PartyMembers().front().Resolve()->SetPosition(marker->position + Vector3(0, 0, 1.8f));
                        step();
                        scene->Hud().UpdateValues();
                        CHECK(scene->Hud().Text("Objective")->GetText().find(prompt) != std::string::npos);
                        confirm();
                        CHECK(ui->IsGamePaused());
                        if (std::string_view(id) == "FindGrandmother")
                        {
                            for (int i = 0; i < 16; ++i)
                            {
                                step();
                            }
                            const auto* eye = scene->FindMarker("GrandmotherApproach");
                            CHECK(eye && eye->position.z > marker->position.z);
                            CHECK((app.GetRenderer()->GetCameraPosition() - eye->position).Length() < .1f);
                        }
                        for (int frame = 0; frame < 150 && ui->IsGamePaused(); ++frame)
                        {
                            confirm();
                        }
                        step();
                        CHECK(!ui->IsGamePaused() && !app.GetCameraManager()->HasTemporaryView());
                        if (std::string_view(id) == "FindGrandmother")
                        {
                            const auto* target = scene->FindMarker("GrandmotherFocus");
                            CHECK(target && app.GetRenderer()->GetCameraPosition().z > target->position.z);
                        }
                    };
                    if (!app.Progress().GrandmotherFound())
                    {
                        if (mode != "--village-snow-last")
                        {
                            if (!app.Progress().Inspected("BlackPetals"))
                            {
                                inspect("BlackPetals", "花びら");
                                if (mode == "--village-field-last")
                                {
                                    return;
                                }
                            }
                            inspect("BrokenStaff", "折れた杖");
                            inspect("ScorchedLantern", "焼け跡");
                            CHECK(app.Progress().Inspected("BlackPetals") && app.Progress().Inspected("BrokenStaff"));
                            CHECK(app.Progress().Inspected("ScorchedLantern"));
                        }
                        inspect("FindGrandmother", "駆け寄る");
                    }
                    if (!app.Progress().GrandmotherHealed())
                    {
                        CHECK(app.Progress().GrandmotherFound() && scene->Phases().Current() == "GrandmotherFound");
                        scene->Hud().UpdateValues();
                        CHECK(scene->Hud().Text("Objective")->GetText().find("LeftShift＋J") != std::string::npos);
                        auto* player = scene->PartyMembers().front().Resolve();
                        const auto near = player->GetPosition();
                        player->SetPosition(Vector3(0, 0, 0));
                        usePower(toy::Button::DPadLeft);
                        CHECK(scene->AllowsPause());
                        player->SetPosition(near);
                        step(toy::InputState::FromPressed({toy::Button::DPadLeft}));
                        usePower(toy::Button::DPadUp);
                        CHECK(scene->AllowsPause() && !app.Progress().GrandmotherHealed());
                        usePower(toy::Button::DPadLeft);
                        CHECK(!scene->AllowsPause());
                        for (int frame = 0; frame < 160 && !ui->IsGamePaused(); ++frame)
                        {
                            step();
                        }
                        CHECK(ui->IsGamePaused() && std::abs(granny->GetRotation().z) < .01f);
                        for (int i = 0; i < 16; ++i)
                        {
                            step();
                        }
                        const auto* awake = scene->FindMarker("GrandmotherAwake");
                        CHECK(awake && awake->position.z > granny->GetPosition().z);
                        CHECK((app.GetRenderer()->GetCameraPosition() - awake->position).Length() < .1f);
                        for (int frame = 0; frame < 240 && ui->IsGamePaused(); ++frame)
                        {
                            confirm();
                        }
                        step();
                    }
                    CHECK(app.Progress().GrandmotherHealed());
                    if (!app.Progress().SawSealMemory())
                    {
                        CHECK(scene->Phases().Current() == "GrandmotherHealed");
                        scene->Hud().UpdateValues();
                        CHECK(scene->Hud().Text("Objective")->GetText().find("LeftShift＋I") != std::string::npos);
                        step(toy::InputState::FromPressed({toy::Button::DPadUp}));
                        CHECK(!app.GetCameraManager()->HasTemporaryView());
                        usePower(toy::Button::DPadUp);
                        CHECK(app.GetCameraManager()->HasTemporaryView() && !scene->AllowsPause());
                        for (int frame = 0; frame < 240 && !ui->IsGamePaused(); ++frame)
                        {
                            step();
                        }
                        CHECK(ui->IsGamePaused() && scene->Phases().Current() == "SealMemory");
                        CHECK(scene->GetPostEffect().Current().stage0.type == toy::PostEffectType::Sepia);
                        CHECK(app.GetAudioSystem()->GetStats().scene.file == "Flashback.ogg");
                        for (const auto* role : {"YoungMaster", "Rasetsumaru", "YoungGrandfather", "YoungGrandmother"})
                        {
                            CHECK(scene->PlacedPrefab(role).Resolve());
                        }
                        for (int frame = 0; frame < 300 && ui->IsGamePaused(); ++frame)
                        {
                            confirm();
                        }
                        for (int frame = 0; frame < 120; ++frame)
                        {
                            step();
                        }
                    }
                    CHECK(app.Progress().SawSealMemory());
                    const auto checkWaveMusic = [&]()
                    {
                        const auto track = app.GetAudioSystem()->GetStats().scene;
                        // 手動ステップではストリームを補充しないため、開始後は選択中の曲を検証する。
                        CHECK(track.file == "MidBoss.ogg");
                    };
                    if (!app.Progress().FirstWaveCleared())
                    {
                        CHECK(scene->Phases().Current() == "AfterSealMemory" && ui->IsGamePaused());
                        const auto* ambushEye = scene->FindMarker("AmbushEye");
                        CHECK(ambushEye && ambushEye->position.z > granny->GetPosition().z);
                        CHECK((app.GetRenderer()->GetCameraPosition() - ambushEye->position).Length() < .1f);
                        CHECK(app.GetAudioSystem()->GetStats().scene.file.empty());
                        for (int i = 0; i < 160 && ui->IsGamePaused(); ++i)
                        {
                            confirm();
                        }
                        step();
                        CHECK(scene->Phases().Current() == "VillageWave1");
                        CHECK(scene->Phases().CurrentType() == PhaseType::Gameplay);
                        CHECK(scene->Hud().Gauge("PlayerHP")->IsVisible());
                        CHECK(app.GetAudioSystem()->IsPlaying(toy::MusicLayer::Scene));
                        checkWaveMusic();
                        if (mode == "--village-field-last")
                        {
                            scene->PartyMembers().front().Resolve()->ReceiveHit({{"damage", 10000}});
                            retryStage("VillageWave1");
                            scene = flow.CurrentScene();
                            step();
                        }
                        checkParty({"Momotaro", "InumaruCompanion"});
                        for (int frame = 0; frame < 20 && enemies().size() < 3; ++frame)
                        {
                            step();
                        }
                        CHECK(enemies().size() == 3);
                        CHECK(scene->Phases().Objectives().at("ApproachPack").required == 3);
                        CHECK(!scene->PlacedActor("ShadowSeal").Resolve()->GetComponent<toy::MeshComponent>()->IsVisible());
                        auto* fighter = dynamic_cast<Character*>(scene->PartyMembers().front().Resolve());
                        CHECK(fighter);
                        fighter->SetInt("hp", 50);
                        if (mode == "--village")
                        {
                            pressMenu(toy::Button::North);
                            pressMenu(toy::Button::DPadDown);
                            pressMenu(toy::Button::Confirm);
                            pressMenu(toy::Button::Confirm);
                            auto* targets = dynamic_cast<DetailListActor*>(ui->GetTop());
                            CHECK(targets && scene->IsMenuOpen("PartyTarget") && targets->Entries().size() == 2);
                            CHECK(targets->Entries()[0].label == "桃太郎" && targets->Entries()[1].label == "犬丸");
                            pressMenu(toy::Button::Cancel);
                            pressMenu(toy::Button::Cancel);
                            pressMenu(toy::Button::Cancel);
                        }
                        usePower(toy::Button::DPadLeft);
                        CHECK(fighter->GetStatus()->hp == 90);
                        if (mode == "--village")
                        {
                            auto* dog = scene->PlacedPrefab("VillageGuard").Resolve();
                            CHECK(dog && dog->IsActive());
                            dog->ReceiveHit({{"damage", 10000}});
                            CHECK(dog->IsDefeated() && scene->PartyMembers().size() == 1);
                        }
                        if (liveCombat)
                        {
                            // 通常の戦闘入力と犬丸の自動攻撃だけで撃退する。
                            for (int i = 0; i < 850 && scene->Phases().Current() == "VillageWave1"; ++i)
                            {
                                if (i % 6 == 0)
                                {
                                    usePower(i % 18 == 0 ? toy::Button::North : toy::Button::East);
                                }
                                else
                                {
                                    step();
                                }
                            }
                            checkBattle(*scene);
                        }
                        else
                        {
                            for (const auto& beast : enemies())
                            {
                                auto* enemy = dynamic_cast<Character*>(beast.Resolve());
                                CHECK(enemy && enemy->DefinitionId() == "ShadowBeast");
                                beast.Resolve()->ReceiveHit({{"damage", 10000}});
                            }
                        }
                        for (int i = 0; i < 130; ++i)
                        {
                            step();
                        }
                    }
                    CHECK(app.Progress().FirstWaveCleared());
                    CHECK(scene->PlacedPrefab("VillageGuard").Resolve()->IsActive());
                    // 仲間を追いかけた敵が間合いから外れたら、桃太郎も追ってから攻撃する。
                    auto pursue = [](toy::kit::Prefab& hero, const Vector3& target)
                    {
                        toy::kit::MoveTowardPointXZ(hero, target, 6.f, .3f, 2.5f);
                        toy::kit::FaceTowardPointXZ(hero, target);
                    };
                    if (!app.Progress().SecondWaveCleared())
                    {
                        CHECK(scene->Phases().Current() == "FirstWaveCleared" && ui->IsGamePaused());
                        checkWaveMusic();
                        CHECK(scene->PlacedPrefab("FlyingHisui").Resolve());
                        CHECK((scene->PlacedPrefab("FlyingHisui").Resolve()->GetPosition() - Vector3(2.f, 0, -9.f)).Length() < .2f);
                        for (int frame = 0; frame < 160 && ui->IsGamePaused(); ++frame)
                        {
                            confirm();
                        }
                        step();
                        CHECK(scene->Phases().Current() == "VillageWave2WestMist");
                        checkWaveMusic();
                        for (int i = 0; i < 15 && scene->PlacedPrefab("FlyingHisui").Resolve(); ++i)
                        {
                            step();
                        }
                        CHECK(!scene->PlacedPrefab("FlyingHisui").Resolve());
                        if (mode == "--village-snow-last")
                        {
                            scene->PartyMembers().front().Resolve()->ReceiveHit({{"damage", 10000}});
                            retryStage("VillageWave2WestMist");
                            scene = flow.CurrentScene();
                            step();
                        }
                        checkParty({"Momotaro", "InumaruCompanion", "HisuiCompanion"});
                        for (bool east : {false, true})
                        {
                            const std::string battle = east ? "VillageWave2East" : "VillageWave2West";
                            const auto hidden = battle + "Mist";
                            auto* player = scene->PartyMembers().front().Resolve();
                            player->SetPosition(Vector3(0, 0, -14));
                            for (int i = 0; i < 140; ++i)
                            {
                                step();
                            }
                            CHECK(enemies().empty() && scene->Phases().Current() == hidden);
                            usePower(toy::Button::DPadUp);
                            CHECK(scene->Phases().Current() == hidden);
                            usePower(toy::Button::DPadLeft);
                            const Vector3 mist = east ? Vector3(2, 0, -2.5f) : Vector3(-2, 0, -7.5f);
                            player->SetPosition(mist);
                            step(toy::InputState::FromPressed({toy::Button::DPadUp}));
                            CHECK(scene->Phases().Current() == hidden && enemies().empty());
                            // 仲間との押し合いで調査範囲から出ないよう、入力時に霧の中心へ戻す。
                            player->SetPosition(mist);
                            usePower(toy::Button::DPadUp);
                            for (int i = 0; i < 20 && enemies().size() < 2; ++i)
                            {
                                step();
                            }
                            CHECK(scene->Phases().Current() == battle && enemies().size() == 2);
                            if (liveCombat)
                            {
                                for (int frame = 0; frame < 850 && scene->Phases().Current() == battle; ++frame)
                                {
                                    if (frame % 6 == 0)
                                    {
                                        const auto targets = enemies();
                                        if (!targets.empty())
                                        {
                                            pursue(*player, targets.front().Resolve()->GetPosition());
                                        }
                                        usePower(frame % 90 == 0 ? toy::Button::DPadLeft :
                                            (frame % 18 == 0 ? toy::Button::North : toy::Button::East));
                                    }
                                    else
                                    {
                                        step();
                                    }
                                }
                                checkBattle(*scene);
                            }
                            else
                            {
                                for (const auto& beast : enemies())
                                {
                                    beast.Resolve()->ReceiveHit({{"damage", 10000}});
                                }
                            }
                            for (int frame = 0; frame < 60; ++frame)
                            {
                                step();
                            }
                            CHECK(scene->Phases().Current() == (east ? "SecondWaveCleared" : "VillageWave2EastMist"));
                        }
                    }
                    CHECK(app.Progress().SecondWaveCleared());
                    if (!app.Progress().ThirdWaveCleared())
                    {
                        CHECK(scene->Phases().Current() == "SecondWaveCleared");
                        checkWaveMusic();
                        for (int i = 0; i < 120 && !ui->IsGamePaused(); ++i)
                        {
                            step();
                        }
                        CHECK(ui->IsGamePaused() && scene->PlacedPrefab("RunningSarukichi").Resolve());
                        CHECK((scene->PlacedPrefab("RunningSarukichi").Resolve()->GetPosition() - Vector3(1.8f, 0, -8.f)).Length() < .2f);
                        for (int i = 0; i < 180 && ui->IsGamePaused(); ++i)
                        {
                            confirm();
                        }
                        step();
                        CHECK(scene->Phases().Current() == "VillageWave3");
                        checkWaveMusic();
                        if (mode == "--village-field-last")
                        {
                            scene->PartyMembers().front().Resolve()->ReceiveHit({{"damage", 10000}});
                            retryStage("VillageWave3");
                            scene = flow.CurrentScene();
                            step();
                        }
                        for (int i = 0; i < 24 && enemies().size() < 3; ++i)
                        {
                            step();
                        }
                        checkParty({"Momotaro", "InumaruCompanion", "HisuiCompanion", "SarukichiCompanion"});
                        CHECK(scene->Phases().Current() == "VillageWave3" && enemies().size() == 3);
                        auto* rift = scene->PlacedActor("ShadowSeal").Resolve();
                        auto* mark = rift->GetComponent<toy::MeshComponent>();
                        CHECK(mark->IsVisible());
                        auto* player = scene->PartyMembers().front().Resolve();
                        player->SetPosition(Vector3(0, 0, -13));
                        usePower(toy::Button::DPadRight);
                        CHECK(mark->IsVisible());
                        if (mode == "--village-field-last")
                        {
                            const auto initial = enemies();
                            auto victim = initial.front();
                            victim.Resolve()->ReceiveHit({{"damage", 10000}});
                            step();
                            CHECK(enemies().size() == 2);
                            bool respawned{};
                            for (int i = 0; i < 220 && !respawned; ++i)
                            {
                                step();
                                for (const auto& enemy : enemies())
                                {
                                    if (std::ranges::none_of(initial, [&](const auto& old)
                                        { return old.InstanceId() == enemy.InstanceId(); }))
                                    {
                                        respawned = true;
                                    }
                                }
                            }
                            CHECK(respawned && !victim.Resolve());
                        }
                        if (mode == "--village")
                        {
                            for (const auto* id : {"VillageGuard", "VillageHisui", "VillageSarukichi"})
                            {
                                auto* ally = scene->PlacedPrefab(id).Resolve();
                                ally->ReceiveHit({{"damage", 10000}});
                                CHECK(ally->IsDefeated());
                            }
                        }
                        if (mode == "--village-snow-last")
                        {
                            for (const auto& beast : enemies())
                            {
                                beast.Resolve()->ReceiveHit({{"damage", 10000}});
                            }
                            step();
                            CHECK(enemies().empty() && scene->Phases().Current() == "VillageWave3");
                        }
                        player->SetPosition(rift->GetPosition());
                        step(toy::InputState::FromPressed({toy::Button::DPadRight}));
                        usePower(toy::Button::DPadUp);
                        CHECK(mark->IsVisible());
                        player->SetPosition(rift->GetPosition());
                        usePower(toy::Button::DPadRight);
                        CHECK(!mark->IsVisible());
                        if (liveCombat)
                        {
                            CHECK(scene->Phases().Current() == "VillageWave3Purified");
                            for (int frame = 0; frame < 850 && !enemies().empty(); ++frame)
                            {
                                if (frame % 6 == 0)
                                {
                                    pursue(*player, enemies().front().Resolve()->GetPosition());
                                    usePower(frame % 90 == 0 ? toy::Button::DPadLeft :
                                        (frame % 18 == 0 ? toy::Button::North : toy::Button::East));
                                }
                                else
                                {
                                    step();
                                }
                            }
                            checkBattle(*scene);
                        }
                        else
                        {
                            for (const auto& beast : enemies())
                            {
                                beast.Resolve()->ReceiveHit({{"damage", 10000}});
                            }
                        }
                        for (int i = 0; i < 160; ++i)
                        {
                            step();
                        }
                    }
                    CHECK(app.Progress().ThirdWaveCleared());
                    if (!app.Progress().ShadowOniDefeated())
                    {
                        CHECK(scene->Phases().Current() == "ThirdWaveCleared");
                        CHECK(!app.GetAudioSystem()->IsPlaying(toy::MusicLayer::Scene));
                        CHECK(ui->IsGamePaused() && scene->PlacedPrefab("RisingOni").Resolve());
                        CHECK((scene->PlacedPrefab("RisingOni").Resolve()->GetPosition() - Vector3(0.f, 0, -2.f)).Length() < .2f);
                        for (int i = 0; i < 180 && ui->IsGamePaused(); ++i)
                        {
                            confirm();
                        }
                        step();
                        CHECK(scene->Phases().Current() == "VillageWaveBoss");
                        if (mode == "--village-field-last")
                        {
                            scene->PartyMembers().front().Resolve()->ReceiveHit({{"damage", 10000}});
                            retryStage("VillageWaveBoss");
                            scene = flow.CurrentScene();
                            step();
                        }
                        for (int i = 0; i < 24 && enemies().empty(); ++i)
                        {
                            step();
                        }
                        checkParty({"Momotaro", "InumaruCompanion", "HisuiCompanion", "SarukichiCompanion"});
                        CHECK(!scene->PlacedPrefab("RisingOni").Resolve());
                        CHECK(enemies().size() == 1);
                        const auto* boss = dynamic_cast<Character*>(enemies().front().Resolve());
                        CHECK(boss && boss->DefinitionId() == "ShadowOni");
                        scene->Hud().UpdateValues();
                        scene->Hud().UpdateVisibility();
                        checkBossGauge(*boss);
                        CHECK(app.GetAudioSystem()->IsPlaying(toy::MusicLayer::Scene));
                        CHECK(app.GetAudioSystem()->GetStats().scene.file == "ActBoss.ogg");
                        auto* hero = scene->PartyMembers().front().Resolve();
                        if (liveCombat)
                        {
                            for (int i = 0; i < 1300 && !enemies().empty(); ++i)
                            {
                                if (i % 6 == 0)
                                {
                                    pursue(*hero, enemies().front().Resolve()->GetPosition());
                                    usePower(i % 90 == 0 ? toy::Button::DPadLeft :
                                        (i % 18 == 0 ? toy::Button::North : toy::Button::East));
                                }
                                else
                                {
                                    step();
                                }
                            }
                            checkBattle(*scene);
                        }
                        else
                        {
                            enemies().front().Resolve()->ReceiveHit({{"damage", 10000}});
                        }
                        for (int i = 0; i < 120; ++i)
                        {
                            step();
                        }
                    }
                    CHECK(app.Progress().ShadowOniDefeated());
                    CHECK(scene->Phases().Current() == "ShadowOniDefeated");
                    CHECK(!app.GetAudioSystem()->IsPlaying(toy::MusicLayer::Scene));
                    CHECK(!scene->Hud().Gauge("BossHP")->IsVisible());
                    CHECK(ui->IsGamePaused() && !scene->AllowsPause());
                    auto* vision = scene->PlacedPrefab("MasterVision").Resolve();
                    CHECK(vision);
                    auto* skin = vision->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
                    CHECK(skin && skin->GetOpacity() > .4f && skin->GetOpacity() < .7f);
                    for (int i = 0; i < 350 && ui->IsGamePaused(); ++i)
                    {
                        confirm();
                    }
                    step();
                    CHECK(scene->Phases().Current() == "VisionFades");
                    for (int i = 0; i < 60 && scene->Phases().Current() == "VisionFades"; ++i)
                    {
                        step();
                    }
                    CHECK(scene->Phases().Current() == "ActEnd" && !scene->AllowsPause());
                    step(); // フェーズ変更で退場した演者の破棄を待つ。
                    CHECK(!scene->PlacedPrefab("MasterVision").Resolve() && enemies().empty());
                    float cardSeconds{};
                    for (int i = 0; i < 140 && flow.IsSceneReady() && flow.CurrentScene() == scene; ++i)
                    {
                        CHECK(!app.GetAudioSystem()->IsPlaying(toy::MusicLayer::Scene));
                        for (auto handle : actors->ActorsWith<toy::TextSpriteComponent>())
                        {
                            auto* caption = handle.Resolve()->GetComponent<toy::TextSpriteComponent>();
                            if (caption->GetText() == "第二幕　桃の記憶　完")
                            {
                                const auto scale = app.GetRenderer()->GetUIScaleInfo();
                                const auto center = caption->GetOwner()->GetPosition();
                                CHECK(center.x == scale.virtualW * .5f && center.y == scale.virtualH * .5f);
                                cardSeconds += stepTime;
                            }
                        }
                        step();
                    }
                    CHECK(cardSeconds >= 3.5f);
                    ready();
                    CHECK(app.GetAudioSystem()->GetStats().scene.file == "MainTheme.ogg");
                    CHECK(flow.CurrentRegisteredID() == "Title" && !app.GetCameraManager()->HasTemporaryView());
                }
                if (destination != "Village")
                {
                    checkParty({"Momotaro", "InumaruCompanion"});
                    auto* mark = scene->PlacedActor("ShadowSeal").Resolve();
                    CHECK(mark);
                    auto* mesh = mark->GetComponent<toy::MeshComponent>();
                    CHECK(mesh && !mesh->IsVisible());
                    const bool guest = destination != "Field";
                    const bool snow = destination == "Snow";
                    auto* cast = scene->PlacedPrefab(snow ? "SnowGuardian" : "MountainGuardian").Resolve();
                    CHECK((cast != nullptr) == guest);
                    auto* skin = cast ? cast->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>() : nullptr;
                    CHECK(!guest || (skin && !skin->IsVisible()));
                    if (!visited.insert(destination).second)
                    {
                        usePower(toy::Button::DPadUp);
                        CHECK(!mesh->IsVisible());
                        return;
                    }
                    auto* player = dynamic_cast<Character*>(scene->PartyMembers().front().Resolve());
                    auto* dog = dynamic_cast<Character*>(scene->PartyMembers().back().Resolve());
                    CHECK(player && dog);
                    player->SetInt("hp", 20);
                    dog->SetInt("hp", 20);
                    step(toy::InputState::FromPressed({toy::Button::DPadLeft}));
                    CHECK(player->GetStatus()->hp == 20);
                    usePower(toy::Button::DPadLeft);
                    CHECK(player->GetStatus()->hp == 60 && dog->GetStatus()->hp == 60);
                    step(toy::InputState::FromPressed({toy::Button::DPadUp}));
                    CHECK(!mesh->IsVisible());
                    usePower(toy::Button::DPadUp);
                    CHECK(mesh->IsVisible());
                    usePower(toy::Button::DPadRight);
                    CHECK(mesh->IsVisible());
                    player->SetPosition(mark->GetPosition() + Vector3(0, 0, 2));
                    step(toy::InputState::FromPressed({toy::Button::DPadRight}));
                    CHECK(mesh->IsVisible());
                    auto* guardian = cast ? cast : dog;
                    const auto scale = guardian->GetScale();
                    auto* model = guardian->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
                    CHECK(model && model->GetLocalScale() * scale == .5f);
                    usePower(toy::Button::DPadRight);
                    CHECK(ui->IsGamePaused() && app.GetCameraManager()->HasTemporaryView());
                    CHECK(guardian->GetScale() == scale);
                    CHECK(model->GetLocalScale() * guardian->GetScale() == 1.f && model->IsVisible());
                    const bool last = visited.size() == 3;
                    for (int frame = 0; frame < 240 && ui->IsGamePaused() && !app.Progress().AllPurified(); ++frame)
                    {
                        confirm();
                    }
                    step();
                    CHECK(app.Progress().AllPurified() == last);
                    const auto& records = history->Records();
                    const auto found = std::find_if(records.rbegin(), records.rend(), [&](const auto& row)
                    {
                        return row.scene == destination && row.event.name == "OniTaiji.RegionPurified";
                    });
                    CHECK(found != records.rend());
                    CHECK(std::filesystem::path(found->location.file_name()).filename() == "FieldPowers.cpp");
                    const auto& decision = found->decision;
                    CHECK(decision.state.phase == "Revisit" && decision.selected.has_value() == last);
                    CHECK(decision.before.at("PurifiedRegions") == app.Progress().PurifiedCount() - 1);
                    CHECK(decision.state.values.at("PurifiedRegions") == app.Progress().PurifiedCount());
                    CHECK(decision.state.routes.front().conditionsMet == last);
                    if (last)
                    {
                        CHECK(ui->IsGamePaused() && !app.Progress().ReturningHome());
                        for (int frame = 0; frame < 2.f / stepTime; ++frame)
                        {
                            step();
                        }
                        if (editResonance)
                        {
                            const auto center = (player->GetPosition() + dog->GetPosition()) * .5f;
                            CHECK(std::abs(app.GetRenderer()->GetCameraPosition().y - center.y - 4.25f) < .1f);
                        }
                        for (const auto* id : {"FieldGlow", "SnowGlow", "MountainGlow"})
                        {
                            auto* glow = scene->PlacedActor(id).Resolve();
                            CHECK(glow && glow->GetComponent<toy::MeshComponent>()->IsVisible());
                            if (editResonance)
                            {
                                const auto* light = glow->GetComponent<toy::PointLightComponent>();
                                CHECK(light && std::abs(light->GetIntensity() - 3.25f) < .01f);
                            }
                            CHECK(glow->GetComponent<toy::PrimitiveComponent>()->IsVisible());
                        }
                        for (int frame = 0; frame < 240 && ui->IsGamePaused(); ++frame)
                        {
                            confirm();
                        }
                        step();
                        scene->Hud().UpdateValues();
                        CHECK(app.Progress().ReturningHome());
                        CHECK(scene->Hud().Text("Objective")->GetText().find("村へ戻ろう") != std::string::npos);
                    }
                    CHECK(!ui->IsGamePaused() && !app.GetCameraManager()->HasTemporaryView());
                    CHECK(model->GetLocalScale() * scale == .5f);
                    CHECK(guardian->GetScale() == scale && (!guest || !skin->IsVisible()));
                    const auto region = !guest ? onitaiji::Guardian::Inumaru :
                        (snow ? onitaiji::Guardian::Hisui : onitaiji::Guardian::Sarukichi);
                    CHECK(app.Progress().IsPurified(region));
                    CHECK(scene->Phases().ProgressValue("PurifiedRegions") == app.Progress().PurifiedCount());
                    checkParty({"Momotaro", "InumaruCompanion"});
                    CHECK(!mesh->IsVisible() && app.Items().Count("Peach") == 3);
                    CHECK(scene->Phases().Current() == "Revisit");
                }
            };
            if (mode == "--village-field-last")
            {
                travel(2, "Snow");
                travel(2, "Mountain");
                travel(1, "Field");
                travel(3, "Village");
                CHECK(app.Progress().Inspected("BlackPetals") && !app.Progress().GrandmotherFound());
                travel(1, "Field");
                CHECK(app.Progress().Inspected("BlackPetals"));
                travel(3, "Village");
            }
            else if (mode == "--village-snow-last")
            {
                travel(3, "Mountain");
                travel(1, "Field");
                travel(1, "Snow");
                travel(3, "Village");
            }
            else
            {
                // 村への往復も三つ目の浄化前に確認する。
                travel(1, "Field");
                travel(1, "Snow");
                travel(3, "Village");
                travel(2, "Snow");
                travel(1, "Field");
                travel(2, "Mountain");
                travel(2, "Snow");
                travel(1, "Field");
                travel(3, "Village");
            }
        }
        else
        {
            hero->ReceiveHit({{"damage",10000}});
            retryStage("PromiseKept");
            village = dynamic_cast<onitaiji::VillageScene*>(flow.CurrentScene());
            CHECK(village && app.Items().Count("Peach") == 3);
            startDefense();
            CHECK(village->Phases().Current() == "PeachPowers" && app.Progress().PeachPowersUnlocked());
            seal = village->PlacedActor("ShadowSeal").Resolve()->GetComponent<toy::MeshComponent>();
            usePower(toy::Button::DPadUp);
            CHECK(seal->IsVisible());
            for (int i = 0; i < 250; ++i)
            {
                step();
            }
            CHECK(!seal->IsVisible() && !ui->IsGamePaused());
            usePower(toy::Button::DPadUp);
            CHECK(seal->IsVisible() && app.Items().Count("Peach") == 3);
        }
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Village homecoming and river passed" << std::endl;
        return 0;
    }
    openTitle(toy::Button::Confirm, 3);
    CHECK(title->IsMenuOpen("LoadEntry"));
    auto* load = dynamic_cast<DetailListActor*>(ui->GetTop());
    CHECK(load && load->Entries().size() == 1 && load->Entries().front().id == "entry");
    pressMenu(toy::Button::Cancel);
    pressMenu(toy::Button::Cancel);
    openTitle(toy::Button::Confirm, 4);
    CHECK(flow.IsSceneReady() && flow.CurrentScene() == title);
    openTitle(toy::Button::Start, 0);
    ready();
    auto* intro = dynamic_cast<onitaiji::PrologueScene*>(flow.CurrentScene());
    CHECK(intro && !intro->AllowsPause() && !intro->LayoutBlocked() && intro->GetSceneLayoutDesc()->staging);
    bool narration = false, conversation = false;
    bool clearing{};
    for (int i = 0; i < 500 && flow.IsSceneReady() && flow.CurrentScene() == intro; ++i)
    {
        if (dynamic_cast<toy::MessageBoxActor*>(ui->GetTop()))
        {
            const auto effect = intro->GetPostEffect().Current().stage0;
            if (intro->GetEnvironment()->PresetID() == "Default")
            {
                CHECK(effect.type == toy::PostEffectType::Sepia && effect.intensity == 1.f);
                narration = true;
            }
            else if (intro->GetEnvironment()->PresetID() == "TrailRain")
            {
                CHECK(narration && effect.type == toy::PostEffectType::None);
                conversation = true;
            }
            else if (!clearing && intro->GetEnvironment()->PresetID() == "Clear")
            {
                const auto* sky = app.GetEnvironmentSystem();
                CHECK(conversation && sky->Settings().weather.type == toy::WeatherType::CLEAR);
                CHECK(sky->WeatherFadeRemaining() > 0.f && sky->State().overlay.rain > 0.f);
                clearing = true;
            }
            confirm();
        }
        else step();
    }
    CHECK(narration && conversation && clearing);
    ready();
    if (mode.empty())
    {
        flow.CurrentScene()->PartyMembers().front().Resolve()->ReceiveHit({{"damage", 10000}});
        retryStage();
    }
    if (mode == "--drop-retry")
    {
        for (const float dt : {.05f, 1.f / 60.f})
        {
            stepTime = dt;
            for (int pickups = 0; pickups <= (dt < .05f ? 1 : 0); ++pickups)
            {
                auto* scene = flow.CurrentScene();
                auto* hero = scene->PartyMembers().front().Resolve();
                for (int i = 0; i < 60; ++i)
                {
                    step();
                }
                CHECK(scene->Drops("FieldPeaches").remaining == 10 && scene->DropPlacements().empty());
                for (auto handle : enemies())
                {
                    if (scene->CarriesDrop(handle.InstanceId()))
                    {
                        handle.Resolve()->SetPosition(hero->GetPosition());
                        handle.Resolve()->ReceiveHit({{"damage", 10000}});
                        handle.Resolve()->ReceiveHit({{"damage", 10000}});
                    }
                }
                step();
                CHECK(scene->Drops("FieldPeaches").remaining == 9 && scene->Drops("FieldPeaches").available == 1);
                for (int i = 0; i < pickups; ++i)
                {
                    for (int frame = 0; frame < 60 && !scene->Hud().Text("InteractionHint")->IsVisible(); ++frame)
                    {
                        step();
                    }
                    confirm();
                    CHECK(app.Items().Count("Peach") == i + 1);
                    CHECK(scene->Drops("FieldPeaches").available == 0);
                }
                hero->ReceiveHit({{"damage", 10000}});
                retryStage(pickups ? "MidBoss" : "Exploration");
                CHECK(app.Items().Count("Peach") == pickups);
                CHECK(flow.CurrentScene()->Phases().Current() == (pickups ? "MidBoss" : "Exploration"));
            }
        }
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Drop retries passed" << std::endl;
        return 0;
    }
    auto* field = dynamic_cast<onitaiji::FieldScene*>(flow.CurrentScene());
    CHECK(field && !field->LayoutBlocked() && field->AllowsPause() && std::string_view(field->GetSceneID()) == "Field");
    CHECK(app.GetAudioSystem()->GetStats().scene.file == "Grassland.ogg");
    CHECK(field->CapturePresets().contains("FieldMirror") && field->CapturePresets().contains("FieldWater"));
    auto checkStatus = [](IScene& scene)
    {
        scene.Hud().UpdateValues();
        CHECK(!scene.Hud().Text("Clock"));
        CHECK(scene.Hud().Text("InteractionHint"));
        for (const auto* id : {"PlayerHP", "PlayerMP", "MagicCooldown"})
        {
            auto* gauge = scene.Hud().Gauge(id);
            CHECK(gauge && gauge->IsVisible() && gauge->Ratio() == 1.f);
        }
    };
    checkStatus(*field);
    auto checkInventory = [&](int count) {
        auto* scene = flow.CurrentScene();
        CHECK(scene->MenuProviderIds() == std::vector<std::string>({"PartyMembers", "PlayerInventory", "PlayerMagic", "SaveEntry"}));
        auto press = [&](toy::Button b) { step(toy::InputState::FromPressed({b})); step(); };
        press(toy::Button::North);
        CHECK(scene->IsMenuOpen("MainMenu") && ui->IsGamePaused());
        auto* parent = dynamic_cast<toy::ChoiceListActor*>(ui->GetTop());
        CHECK(parent && parent->GetItemCount() == 4);
        parent->SetSelectedIndex(2);
        press(toy::Button::Confirm);
        auto* save = dynamic_cast<DetailListActor*>(ui->GetTop());
        CHECK(save && scene->IsMenuOpen("SaveEntry") && save->Entries().size() == 1);
        CHECK(save->Entries().front().id == "entry");
        press(toy::Button::Cancel);
        CHECK(ui->GetTop() == parent);
        parent->SetSelectedIndex(0);
        press(toy::Button::Confirm);
        auto* list = dynamic_cast<DetailListActor*>(ui->GetTop());
        CHECK(list && scene->IsMenuOpen("Inventory") && ui->IsGamePaused());
        const auto& entries = list->Entries();
        if (!count) CHECK(entries.empty());
        else
        {
            CHECK(entries.size() == 1 && entries[0].id == "Peach" && entries[0].label == "桃");
            CHECK(entries[0].value == "× " + std::to_string(count));
            CHECK(!entries[0].description.empty() && !entries[0].icon.empty());
        }
        if (entries.empty() || !entries.front().enabled) press(toy::Button::Confirm);
        CHECK(ui->GetTop() == list && app.Items().Count("Peach") == count);
        press(toy::Button::Cancel);
        CHECK(ui->GetTop() == parent && parent->GetSelectedIndex() == 0 && ui->IsGamePaused());
        press(toy::Button::Cancel);
        CHECK(!scene->IsMenuOpen("MainMenu") && !ui->IsGamePaused());
    };
    checkInventory(0);
    CHECK(field->GetPauseMenuItems().empty());
    checkParty({"Momotaro"});
    const auto* layout = field->GetSceneLayoutDesc();
    CHECK(layout && layout->player);
    for (int i = 0; i < 20; ++i) step();
    CHECK(enemies().size() == 10);
    CHECK(!field->Hud().Gauge("BossHP")->IsVisible());
    const bool shortRoute = mode == "--recruit";
    if (peachCount == 1)
    {
        CHECK(field->Drops("FieldPeaches").remaining == 10);
        CHECK(std::ranges::count_if(enemies(), [&](auto h) { return field->CarriesDrop(h.InstanceId()); }) == 1);
    }
    std::set<uint64_t> defeated, reported;
    std::set<uint64_t> exited;
    auto onExited = [&](const Event& event) {
        CHECK(std::get<std::string>(event.payload.at("role")) == "Enemy");
        CHECK(exited.insert(event.source.instanceId).second);
    };
    auto exits = flow.GetEventBus().ConnectSlot(Events::Character::Exited, onExited);
    int goSnow = 0;
    auto onDied = [&](const Event& event) {
        CHECK(std::get<std::string>(event.payload.at("role")) == "Enemy");
        CHECK(reported.insert(event.source.instanceId).second);
    };
    auto deaths = flow.GetEventBus().ConnectSlot(Events::Character::Died, onDied);
    auto travel = flow.GetEventBus().ConnectSlot("OniTaiji.GoSnow", [&](const Event&) { ++goSnow; });
    for (int i = 0; i < (shortRoute ? 1 : 10); ++i)
    {
        CHECK(!master(field));
        auto live = enemies();
        CHECK(!live.empty());
        auto victim = i % 2 ? live.back() : live.front();
        if (shortRoute)
        {
            auto carrier = std::ranges::find_if(live, [&](auto h) { return field->CarriesDrop(h.InstanceId()); });
            CHECK(carrier != live.end());
            victim = *carrier;
        }
        CHECK(defeated.insert(victim.InstanceId()).second);
        victim.Resolve()->ReceiveHit({{"damage",10000}});
        CHECK(victim.Resolve()->IsDefeated());
        step();
        CHECK(reported == defeated);
    }
    // 草原は敵を10体倒しても探索中。別種の取得も桃の個数に加算しない。
    CHECK(field->Phases().Current() == "Exploration");
    const auto& collect = field->Phases().Desc().phases.at("Exploration");
    CHECK(collect.interactions.size() == 1 && collect.interactions.at("Object/Peach"));
    CHECK(collect.transitions.size() == 1 && collect.transitions.front().when.count == peachCount);
    const auto* hero = field->FindPreviewTarget(layout->player->position);
    CHECK(hero && hero->prefab.Resolve());
    auto* player = hero->prefab.Resolve();
    int midBossEntries = 0;
    std::set<std::string> picked;
    std::set<uint64_t> instances;
    auto enter = flow.GetEventBus().ConnectSlot(Events::Phase::Entered, [&](const Event& e) {
        if (std::get<std::string>(e.payload.at("phaseId")) == "MidBoss") ++midBossEntries;
    });
    std::map<std::string, TargetHandle> peaches;
    for (const auto& item : layout->staticObjects)
    {
        if (item.type != "Object/Peach") continue;
        auto* binding = field->FindPreviewTarget(item.position);
        CHECK(binding && binding->prefab.Resolve() && binding->actor.Resolve());
        auto* mesh = binding->actor.Resolve()->GetComponent<toy::MeshComponent>();
        CHECK(mesh && mesh->IsVisible() && mesh->GetMesh() && !mesh->GetMesh()->GetVertexArray().empty());
        CHECK(peaches.emplace(item.targetId, binding->prefab).second);
    }
    if (peachCount == 1)
    {
        CHECK(field->Drops("FieldPeaches").remaining == (shortRoute ? 9 : 0));
        CHECK(field->Drops("FieldPeaches").available == 1);
        for (const auto& [id, item] : field->DropPlacements())
        {
            CHECK(field->PlacedPrefab(id).Resolve());
            peaches.emplace(id, field->PlacedPrefab(id));
        }
    }
    CHECK(peaches.size() == peachCount);
    auto pickup = flow.GetEventBus().ConnectSlot(Events::Item::Collected, [&](const Event& e) {
        if (flow.CurrentRegisteredID() != "Field" || std::get<std::string>(e.payload.at("itemId")) != "Peach")
        {
            return;
        }
        CHECK(std::get<std::string>(e.payload.at("collectorId")) == "Momotaro");
        CHECK(e.source.definitionId == "Object/Peach");
        CHECK(e.payload.contains("dropId") == (peachCount == 1));
        CHECK(picked.insert(e.source.placementId).second && instances.insert(e.source.instanceId).second);
        CHECK(!peaches.at(e.source.placementId).Resolve());
        peaches.erase(e.source.placementId);
    });
    CHECK(!master(field));
    flow.EmitSignal(Events::Item::Collected, {{"itemId","Apple"}});
    step();
    // 密集時は接地までに隣の桃が最寄りになることもある。実際に取得した配置を除外する。
    while (!peaches.empty())
    {
        CHECK(field->Phases().Current() == "Exploration" && !midBossEntries);
        const auto before = picked.size();
        const auto handle = peaches.begin()->second;
        CHECK(handle.Resolve());
        player->SetPosition(handle.Resolve()->GetPosition());
        auto* hint = field->Hud().Text("InteractionHint");
        for (int i = 0; i < 30; ++i)
        {
            step();
            if (hint->IsVisible() && hint->GetText().find("桃を拾う") != std::string::npos) break;
        }
        CHECK(hint->IsVisible() && hint->GetText().find("桃を拾う") != std::string::npos);
        toy::RenderQueue queue;
        hint->GatherRenderItems(queue);
        CHECK(queue.Items().size() == 2);
        const auto& shadow = queue.Items()[0];
        const auto& text = queue.Items()[1];
        CHECK(shadow.texture.ptr == text.texture.ptr && shadow.drawOrder == text.drawOrder);
        const auto& ink = queue.GetSpritePayload(shadow.payloadIndex);
        const auto& body = queue.GetSpritePayload(text.payloadIndex);
        CHECK(ink.tint == Vector3{} && body.tint != ink.tint);
        CHECK(body.opacity > 0.0f && std::abs(ink.opacity - body.opacity * 0.8f) < 0.0001f);
        const auto delta = shadow.world.GetTranslation() - text.world.GetTranslation();
        const float shift = 2.0f * app.GetRenderer()->GetUIScaleInfo().scale;
        CHECK(std::abs(delta.x - shift) < 0.001f && std::abs(delta.y + shift) < 0.001f);
        confirm();
        CHECK(picked.size() == before + 1);
    }
    CHECK(app.Items().Count("Peach") == peachCount);
    checkInventory(peachCount);
    CHECK(picked.size() == peachCount && midBossEntries == 1 && field->Phases().Current() == "MidBoss");
    CHECK(!master(field));
    for (int i = 0; i < 20; ++i) step();
    auto bosses = enemies();
    CHECK(bosses.size() == 1 && !master(field));
    auto boss = bosses.front();
    checkBossGauge(*dynamic_cast<Character*>(boss.Resolve()));
    CHECK(defeated.insert(boss.InstanceId()).second);
    boss.Resolve()->ReceiveHit({{"damage",10000}});
    CHECK(boss.Resolve()->IsDefeated());
    step();
    step();
    CHECK(!app.Recruits().Has(onitaiji::Guardian::Inumaru));
    CHECK(field->GetPauseMenuItems().empty());
    CHECK(reported == defeated && field->Phases().Current() == "MasterEvent");
    CHECK(!field->Hud().Gauge("BossHP")->IsVisible());
    step();
    CHECK(master(field) && master(field)->IsActive());
    // 両キャンプの再出現間隔を超えても雑魚・中ボスが再出現しない。
    for (int i = 0; i < 500; ++i)
    {
        step();
        CHECK(enemies().empty());
    }
    CHECK(reported == defeated);
    auto* target = field->FindPreviewTarget(layout->player->position);
    CHECK(target && target->prefab.Resolve());
    target->prefab.Resolve()->SetPosition(master(field)->GetPosition());
    for (int i = 0; i < 10; ++i) step();
    if (mode == "--recruit")
    {
        // 初回の会話でそのまま出発しても、雪原の初期化までに加入が確定する。
        chooseTravel(0);
    }
    else
    {
        const int firstField = chooseTravel(1);
        CHECK(goSnow == 0 && flow.CurrentScene() == field);
        CHECK(app.Recruits().Has(onitaiji::Guardian::Inumaru));
        CHECK(field->GetPauseMenuItems().empty());
        CHECK(chooseTravel(0) < firstField);
    }
    CHECK(goSnow == 1);
    ready();
    CHECK(app.Items().Count("Peach") == peachCount);
    checkInventory(peachCount);
    auto* snow = dynamic_cast<onitaiji::FieldScene*>(flow.CurrentScene());
    CHECK(snow && snow->AllowsPause() && std::string_view(snow->GetSceneID()) == "Snow");
    checkParty({"Momotaro", "InumaruCompanion"});
    CHECK(snow->CapturePresets().contains("PlayerCamera"));
    checkStatus(*snow);
    // Once の両拠点を最後の一体まで倒す。仲間の撃破も同じ通知を使う。
    deaths = flow.GetEventBus().ConnectSlot(Events::Character::Died, onDied);
    reported.clear();
    for (int i = 0; i < 20; ++i)
    {
        step();
    }
    if (mode == "--damage-trail")
    {
        const auto party = snow->PartyMembers();
        const auto opponents = enemies();
        CHECK(party.size() == 2 && !opponents.empty());
        auto mesh = [](TargetHandle handle)
        {
            return handle.Resolve()->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
        };
        for (auto target : {party.front(), party.back(), opponents.front()})
        {
            CHECK(mesh(target) && !mesh(target)->IsTrailRecording());
            target.Resolve()->ReceiveHit({{"damage", 0}});
            CHECK(!mesh(target)->IsTrailRecording());
            target.Resolve()->ReceiveHit({{"damage", 1}});
            CHECK(mesh(target)->IsTrailRecording());
        }
        step();
        step();
        toy::RenderQueue queue;
        mesh(party.front())->GatherRenderItems(queue);
        CHECK(std::ranges::any_of(queue.Items(), [](const auto& item) { return item.blend == toy::BlendMode::Additive; }));
        for (int i = 0; i < 12; ++i)
        {
            step();
        }
        CHECK(!mesh(party.front())->IsTrailRecording());
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Damage trails passed" << std::endl;
        return 0;
    }
    for (int i = 0; i < 120 && !snow->PlacedPrefab("StagePeach").Resolve(); ++i)
    {
        auto live = enemies();
        if (!live.empty())
        {
            live.back().Resolve()->ReceiveHit({{"damage",10000}});
        }
        step();
    }
    pickStagePeach("MidBoss");
    CHECK(reported.size() == 8 && snow->Phases().Current() == "MidBoss" && !master(snow));
    const int snowPeaches = peachCount + 1;
    // フェーズ遷移で発行された入場通知を配送する。
    step();
    CHECK(app.Items().Count("Peach") == snowPeaches);
    const auto snowDeaths = reported;
    auto* snowHero = dynamic_cast<Character*>(snow->PartyMembers().front().Resolve());
    auto* snowDog = dynamic_cast<Character*>(snow->PartyMembers().back().Resolve());
    CHECK(snowHero && snowDog && snowHero != snowDog);
    snowHero->SetPosition(Vector3(0, 0, 20));
    snowDog->SetPosition(Vector3(3, 0, 20));
    for (int i = 0; i < 20; ++i)
    {
        step();
    }
    const auto pheasants = enemies();
    CHECK(pheasants.size() == 1 && !master(snow));
    auto* hisui = dynamic_cast<Character*>(pheasants.front().Resolve());
    CHECK(hisui && hisui->DefinitionId() == "Hisui");
    // 通常の段差補正が届かない地表下から復帰し、そのまま射撃と着地ができること。
    auto buried = hisui->GetPosition();
    toy::GroundHit snowSurface;
    CHECK(app.GetPhysWorld()->Terrain().HighestAt(buried, snowSurface));
    buried.y = snowSurface.y - 2.f;
    hisui->SetPosition(buried);
    step();
    step();
    CHECK(hisui->Gravity()->HasFootBottom());
    const auto hisuiFeet = hisui->Gravity()->GetFootBottomPos();
    CHECK(app.GetPhysWorld()->Terrain().HighestAt(hisuiFeet, snowSurface));
    CHECK(hisuiFeet.y >= snowSurface.y - .02f);
    checkBossGauge(*hisui);
    // 射撃中に犬丸が接近しないよう、初弾の後に桃太郎だけ横へ移す。
    const auto base = hisui->GetPosition();
    const auto forward = hisui->GetForward();
    const Vector3 side(forward.z, 0, -forward.x);
    const int heroHp = snowHero->GetStatus()->hp;
    bool fired{}, dodged{}, landed{};
    int airFrames{};
    for (int i = 0; i < 120; ++i)
    {
        snowDog->SetPosition(base + forward * 16.f);
        snowHero->SetPosition(base + forward * 8.f + side * (dodged ? 4.f : 0.f));
        step();
        if (hisui->Gravity()->IsAltitudeControlled())
        {
            ++airFrames;
        }
        if (hisui->IsAttacking() && hisui->MotionPlayer()->CurrentClip() == 7)
        {
            CHECK(!hisui->IsAttackColliderActive() && hisui->Gravity()->AtAltitude());
            if (!fired)
            {
                const int before = hisui->GetStatus()->hp;
                hisui->ReceiveHit({{"damage", 10000}});
                CHECK(hisui->GetStatus()->hp == before);
                fired = true;
            }
            dodged = dodged || hisui->MotionPlayer()->GetNormalizedTime() >= .45f;
        }
        if (fired && hisui->IsGrounded())
        {
            landed = true;
            break;
        }
    }
    std::cout << "Snow Hisui air=" << airFrames * .05f << " landed=" << landed
              << " damage=" << heroHp - snowHero->GetStatus()->hp << " dogHP=" << snowDog->GetStatus()->hp << std::endl;
    CHECK(fired && dodged && landed && snowHero->GetStatus()->hp == heroHp);
    // 犬丸が同行していても翼の攻撃中は無敵で、終了直後には反撃できる。
    snowHero->SetPosition(hisui->GetPosition() + forward * 3.f);
    for (int i = 0; i < 120 && !hisui->IsAttacking(); ++i)
    {
        step();
    }
    CHECK(hisui->IsAttacking() && hisui->MotionPlayer()->CurrentClip() == 6);
    const int protectedHp = hisui->GetStatus()->hp;
    hisui->ReceiveHit({{"damage", 10000}});
    CHECK(hisui->GetStatus()->hp == protectedHp);
    for (int i = 0; i < 80 && hisui->IsAttacking(); ++i)
    {
        step();
    }
    CHECK(!hisui->IsAttacking());
    hisui->ReceiveHit({{"damage", 10000}});
    CHECK(hisui->IsDefeated());
    step();
    CHECK(reported.size() == snowDeaths.size() + 1 && reported.contains(pheasants.front().InstanceId()));
    step();
    CHECK(!app.Recruits().Has(onitaiji::Guardian::Hisui));
    CHECK(snow->Phases().Current() == "MasterEvent");
    CHECK(snow->GetPauseMenuItems().empty());
    layout = snow->GetSceneLayoutDesc();
    CHECK(layout && layout->player && master(snow));
    target = snow->FindPreviewTarget(layout->player->position);
    CHECK(target && target->prefab.Resolve());
    target->prefab.Resolve()->SetPosition(master(snow)->GetPosition());
    for (int i = 0; i < 10; ++i) step();
    int goField = 0;
    auto returnTrip = flow.GetEventBus().ConnectSlot("OniTaiji.GoField", [&](const Event&) { ++goField; });
    const int firstSnow = chooseTravel(1);
    CHECK(app.Recruits().Has(onitaiji::Guardian::Hisui));
    CHECK(goField == 0 && flow.CurrentScene() == snow);
    if (mode == "--boss")
    {
        CHECK(chooseTravel(0) < firstSnow);
        ready();
        CHECK(flow.CurrentRegisteredID() == "Mountain" && app.Items().Count("Peach") == snowPeaches);
        checkParty({"Momotaro", "InumaruCompanion", "HisuiCompanion"});
        fightSarukichi();
        const int firstSummit = chooseTravel(1);
        CHECK(app.Recruits().Has(onitaiji::Guardian::Sarukichi));
        CHECK(enemies().empty());
        CHECK(chooseTravel(0) < firstSummit);
        ready();
        auto* island = dynamic_cast<onitaiji::FieldScene*>(flow.CurrentScene());
        CHECK(island);
        CHECK(flow.CurrentRegisteredID() == "Onigashima" && !island->LayoutBlocked());
        CHECK(app.Items().Count("Peach") == 3 && island->Phases().Current() == "Arrival");
        CHECK(app.GetAudioSystem()->GetStats().scene.file == "Onigashima.ogg");
        CHECK(enemies().empty() && master(island));
        checkParty({"Momotaro", "InumaruCompanion", "HisuiCompanion", "SarukichiCompanion"});
        auto* heroBody = island->PartyMembers().front().Resolve();
        auto* walker = dynamic_cast<Character*>(heroBody);
        CHECK(walker);
        for (int frame = 0; frame < 80; ++frame)
        {
            walker->WalkToward(Vector3(0, 0, 23), 9.f, .05f);
            step();
        }
        for (size_t index : {1u, 3u})
        {
            const auto* ally = island->PartyMembers().at(index).Resolve();
            const float gap = (ally->GetPosition() - walker->GetPosition()).Length();
            std::cout << "Island companion=" << index << " gap=" << gap << std::endl;
            CHECK(gap < 9.f && gap > 4.f);
        }
        flow.EmitSignal("OniTaiji.StartDuel");
        step();
        CHECK(island->Phases().Current() == "Arrival");
        auto gateClosed = [&]
        {
            for (const auto& item : island->GetSceneLayoutDesc()->staticObjects)
            {
                if (item.targetId == "OniGate")
                {
                    CHECK(!island->PlacedActor("Unknown").Resolve());
                    CHECK(island->PlacedPrefab("InumaruCompanion").Resolve());
                    const auto* target = island->FindPreviewTarget(item.position);
                    CHECK(target && island->PlacedActor(item.targetId).Resolve() == target->actor.Resolve());
                    CHECK(target && target->actor.Resolve());
                    const bool closed = target->actor.Resolve()->GetComponent<toy::ColliderComponent>()->GetEnabled();
                    CHECK(target->actor.Resolve()->GetComponent<toy::MeshComponent>()->IsVisible() == closed);
                    return closed;
                }
            }
            throw std::runtime_error("Missing OniGate");
        };
        const auto guardSound = assets.GetSoundEffect(toy::Mount::Definitions, "SE/Enemy/ShadowSpawn.wav");
        CHECK(guardSound);
        const auto idleRefs = guardSound.use_count();
        // 0 は敵の消失、1〜3 は各陣での敗北、4 は全陣突破。
        const int firstAttempt = missingGuard ? 0 : 1;
        for (int attempt = firstAttempt; attempt <= 4; ++attempt)
        {
            CHECK(gateClosed());
            heroBody->SetPosition(Vector3(0, 0, 20));
            for (int wave = 1; wave <= 3; ++wave)
            {
                const auto phase = "Wave" + std::to_string(wave);
                for (int i = 0; i < 50 && enemies().empty(); ++i)
                {
                    step();
                }
                CHECK(island->Phases().Current() == phase);
                CHECK(app.GetAudioSystem()->GetStats().scene.file == "Onigashima.ogg");
                CHECK(enemies().size() == (wave == 2 ? 4u : 3u));
                const auto audio = app.GetAudioSystem()->GetStats();
                if (audio.ready && audio.effectsEnabled)
                {
                    CHECK(guardSound.use_count() > idleRefs);
                }
                if (attempt == 0 || wave == attempt)
                {
                    // 第三陣は最後の撃破とプレイヤー死亡が同じ配信に入る。
                    if (wave == 3)
                    {
                        for (auto target : enemies())
                        {
                            target.Resolve()->ReceiveHit({{"damage", 10000}});
                        }
                        CHECK(enemies().empty());
                    }
                    if (attempt == 0)
                    {
                        std::cout << "Testing guard loss, expecting Missing group Guard1Orc" << std::endl;
                        enemies().front().Resolve()->Despawn();
                    }
                    else
                    {
                        heroBody->ReceiveHit({{"damage", 10000}});
                    }
                    for (int i = 0; i < (attempt == 0 ? 80 : 12); ++i)
                    {
                        step();
                    }
                    CHECK(gateClosed() && island->Phases().Current() == phase);
                    if (attempt == 0)
                    {
                        CHECK(island->Phases().MissingGroup(2.f) == "Guard1Orc");
                    }
                    auto* result = dynamic_cast<toy::ChoiceListActor*>(ui->GetTop());
                    CHECK(result && result->GetItemCount() == 2);
                    result->SetSelectedIndex(0);
                    confirm();
                    ready();
                    island = dynamic_cast<onitaiji::FieldScene*>(flow.CurrentScene());
                    CHECK(island && island->Phases().Current() == "Arrival");
                    CHECK(app.Items().Count("Peach") == 3);
                    heroBody = island->PartyMembers().front().Resolve();
                    for (int i = 0; i < 20; ++i)
                    {
                        step();
                    }
                    break;
                }
                for (int i = 0; i < 100 && island->Phases().Current() == phase; ++i)
                {
                    for (auto target : enemies())
                    {
                        target.Resolve()->ReceiveHit({{"damage", 10000}});
                    }
                    step();
                }
            }
        }
        step();
        CHECK(island->Phases().Current() == "GateReady" && enemies().empty() && !gateClosed());
        CHECK(app.GetAudioSystem()->GetStats().scene.file.empty());
        heroBody->SetPosition(master(island)->GetPosition());
        for (int i = 0; i < 12; ++i)
        {
            step();
        }
        chooseTravel(1);
        CHECK(enemies().empty());
        // 初戦では犬丸が門の左壁と外側のかがり火の間に残った状態から始める。
        auto* gateDog = dynamic_cast<Character*>(island->PlacedPrefab("InumaruCompanion").Resolve());
        CHECK(gateDog && !gateDog->IsDefeated());
        Vector3 outside(-10, 0, 19);
        CHECK(island->SnapToTop(outside));
        gateDog->SetPosition(outside);
        int dogHits{};
        auto dogHit = gateDog->OnAttackHit().Subscribe([&](const auto&)
        {
            ++dogHits;
        });
        chooseTravel(0);
        for (int i = 0; i < 20; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "Duel" && enemies().size() == 1);
        CHECK(app.GetAudioSystem()->GetStats().scene.file == "ActBoss.ogg");
        const auto boss = enemies().front();
        auto* lord = dynamic_cast<Character*>(boss.Resolve());
        CHECK(lord && lord->DefinitionId() == "Rasetsumaru");
        for (int i = 0; i < 160 && dogHits == 0; ++i)
        {
            step();
        }
        std::cout << "First duel dog z=" << gateDog->GetPosition().z << " hits=" << dogHits << std::endl;
        CHECK(gateDog->GetPosition().z < 14.f && dogHits > 0);
        dogHit.reset();
        // 門の横の壁に向かって歩き続けても、押し戻し後の位置は安定する。
        const auto origin = lord->GetPosition();
        lord->SetPosition(Vector3(8, origin.y, 6));
        float stopped{};
        for (int frame = 0; frame < 120; ++frame)
        {
            lord->GetAgentMove()->Move(Vector3(0, 0, 2), .05f);
            app.GetPhysWorld()->Step();
            const float z = lord->GetPosition().z;
            if (frame == 99)
            {
                stopped = z;
                CHECK(z > 6 && z < 14);
            }
            if (frame >= 100)
            {
                CHECK(std::abs(z - stopped) < .001f);
            }
        }
        lord->SetPosition(origin);
        flow.EmitSignal("OniTaiji.StartDuel");
        step();
        CHECK(enemies().size() == 1 && enemies().front().InstanceId() == boss.InstanceId());
        for (int attempt = 0; attempt < 4; ++attempt)
        {
            const auto current = enemies().front();
            if (attempt == 0)
            {
                const auto party = island->PartyMembers();
                flow.GetEventBus().EmitSignal(Events::Character::Died, {{"role", std::string("Enemy")}},
                                               {"Rasetsumaru", party.back().InstanceId()});
                party.back().Resolve()->ReceiveHit({{"damage", 10000}});
                CHECK(party.back().Resolve()->IsDefeated());
                step();
                CHECK(island->Phases().Current() == "Duel");
            }
            auto* enemy = dynamic_cast<Character*>(current.Resolve());
            auto waitForOpening = [&]
            {
                for (int i = 0; i < 100 && enemy->IsAttacking(); ++i)
                {
                    step();
                }
                CHECK(!enemy->IsAttacking());
            };
            waitForOpening();
            // 直前の物理ステップで仲間が与えたダメージの通知を HUD に届ける。
            flow.Update(0.f);
            auto* gauge = island->Hud().Gauge("BossHP");
            // 犬丸の突進が先に届くので、表示と実際の残量を照合する。
            island->Hud().UpdateValues();
            CHECK(gauge && gauge->Ratio() > 0.f);
            const float beforeHit = gauge->Ratio();
            const auto status = enemy->GetStatus();
            CHECK(std::abs(beforeHit - static_cast<float>(status->hp) / status->maxHp) < .001f);
            current.Resolve()->ReceiveHit({{"damage", 30}});
            for (int i = 0; i < 18; ++i)
            {
                step();
            }
            CHECK(gauge->Ratio() > 0.f && gauge->Ratio() < beforeHit);
            if (attempt == 1 || attempt == 2)
            {
                // 同じ隊形から、仲間だけの場合と桃太郎が魔法で参加する場合を比較する。
                const auto party = island->PartyMembers();
                const auto center = enemy->GetPosition();
                const Vector3 offsets[] = {Vector3(0, 0, 5), Vector3(-4, 0, 5), Vector3(2, 0, 8), Vector3(4, 0, 4)};
                for (size_t i = 0; i < party.size(); ++i)
                {
                    party[i].Resolve()->SetPosition(center + offsets[i]);
                }
                // 描画ループを通らない試験でも、ロックオン候補を同じ視点で投影する。
                const auto view = app.GetRenderer()->GetViewMatrix();
                const auto projection = app.GetRenderer()->GetProjectionMatrix();
                app.GetRenderer()->SetProjectionMatrix(Matrix4::CreatePerspectiveFOV(Math::ToRadians(60.f), 1280, 720, .1f, 100.f));
                const auto duelView = Matrix4::CreateLookAt(center + Vector3(0, 7, 15), center, Vector3::UnitY);
                auto* caster = dynamic_cast<Character*>(party.front().Resolve());
                CHECK(caster);
                int casts{};
                auto casting = caster->OnAttackActive().Subscribe([&](const auto& event)
                {
                    if (event.clipIndex == 15)
                    {
                        ++casts;
                    }
                });
                int strikes{}, hits[4]{};
                auto active = enemy->OnAttackActive().Subscribe([&](const auto&) { ++strikes; });
                auto damage = enemy->OnDamaged().Subscribe([&](const auto& event)
                {
                    for (size_t i = 0; i < party.size(); ++i)
                    {
                        if (event.attacker.InstanceId() == party[i].InstanceId())
                        {
                            ++hits[i];
                        }
                    }
                });
                const int hp = enemy->GetStatus()->hp;
                int feathers{};
                auto* bird = dynamic_cast<Character*>(party[2].Resolve());
                CHECK(bird && bird->DefinitionId() == "HisuiCompanion");
                auto firing = bird->OnAttackActive().Subscribe([&](const auto& event)
                {
                    if (event.clipIndex == 7)
                    {
                        CHECK(bird->Gravity()->AtAltitude() && !bird->IsAttackColliderActive());
                        ++feathers;
                    }
                });
                for (int i = 0; i < 240 && !enemy->IsDefeated() && !party.front().Resolve()->IsDefeated(); ++i)
                {
                    app.GetRenderer()->SetViewMatrix(duelView);
                    if (attempt == 2 && i % 60 == 5)
                    {
                        CHECK(app.GetRenderer()->WorldToScreen(enemy->GetBodyCollider()->GetCenterPosition()).visible);
                        step(toy::InputState::FromPressed({toy::Button::L2, toy::Button::North}));
                    }
                    else
                    {
                        step();
                    }
                }
                app.GetRenderer()->SetViewMatrix(view);
                app.GetRenderer()->SetProjectionMatrix(projection);
                std::cout << "Duel " << attempt << " damage=" << hp - enemy->GetStatus()->hp
                          << " hits=" << hits[0] << "/" << hits[1] << "/" << hits[2] << "/" << hits[3]
                          << " casts=" << casts << " feathers=" << feathers << " strikes=" << strikes << std::endl;
                CHECK(strikes > 0 && feathers > 0);
                // 羅刹丸の体に阻まれて犬丸だけ攻撃を開始できない退行を検出する。
                CHECK(hits[1] > 0);
                CHECK(hits[2] > 0 && hits[3] > 0);
                CHECK((attempt == 1) == (casts == 0));
                CHECK((attempt == 1) == (hits[0] == 0));
                CHECK(!enemy->IsDefeated() && !party.front().Resolve()->IsDefeated());
            }
            if (attempt != 0)
            {
                waitForOpening();
                current.Resolve()->ReceiveHit({{"damage", 10000}});
                CHECK(current.Resolve()->IsDefeated());
            }
            if (attempt == 3)
            {
                break;
            }
            island->PartyMembers().front().Resolve()->ReceiveHit({{"damage", 10000}});
            for (int i = 0; i < 12; ++i)
            {
                step();
            }
            auto* result = dynamic_cast<toy::ChoiceListActor*>(ui->GetTop());
            CHECK(result && result->GetItemCount() == 2);
            const auto previousParty = island->PartyMembers();
            result->SetSelectedIndex(0);
            confirm();
            ready();
            island = dynamic_cast<onitaiji::FieldScene*>(flow.CurrentScene());
            CHECK(island && island->Phases().Current() == "GateReady");
            checkParty({"Momotaro", "InumaruCompanion", "HisuiCompanion", "SarukichiCompanion"});
            for (const auto& previous : previousParty)
            {
                CHECK(!previous.Resolve());
            }
            CHECK(app.Items().Count("Peach") == 3);
            for (int i = 0; i < 15; ++i)
            {
                step();
            }
            for (const auto member : island->PartyMembers())
            {
                auto* body = dynamic_cast<Character*>(member.Resolve());
                CHECK(body && !body->IsDefeated() && body->GetStatus()->hp == body->GetStatus()->maxHp);
                CHECK((body->GetPosition() - master(island)->GetPosition()).Length() < 9.f);
            }
            chooseTravel(0);
            for (int i = 0; i < 10; ++i)
            {
                step();
            }
            CHECK(enemies().size() == 1 && enemies().front().InstanceId() != current.InstanceId());
        }
        for (int i = 0; i < 60; ++i)
        {
            step();
        }
        CHECK(island->Phases().Current() == "Victory");
        CHECK(!island->Hud().Gauge("BossHP")->IsVisible());
        const int remainingPeaches = app.Items().Count("Peach");
        CHECK(dynamic_cast<toy::MessageBoxActor*>(ui->GetTop()));
        for (int i = 0; i < 50 && flow.IsSceneReady(); ++i)
        {
            confirm();
        }
        ready();
        CHECK(app.Items().Count("Peach") == remainingPeaches);
        for (const auto& guardian : onitaiji::kGuardians)
        {
            CHECK(app.Recruits().Has(guardian.id));
        }
        checkEnding();
        CHECK(app.Items().Count("Peach") == 0);
        for (const auto& guardian : onitaiji::kGuardians)
        {
            CHECK(!app.Recruits().Has(guardian.id));
        }
        openTitle(toy::Button::Start, 0);
        ready();
        CHECK(flow.CurrentRegisteredID() == "Prologue");
        CHECK(app.GetAudioSystem()->GetStats().scene.file == "MainTheme.ogg");
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Onigashima duel passed" << std::endl;
        return 0;
    }
    CHECK(snow->GetPauseMenuItems().empty());
    revisitForTest("OniTaiji.GoField");
    CHECK(goField == 1);
    CHECK(flow.CurrentRegisteredID() == "Field");
    CHECK(app.Items().Count("Peach") == snowPeaches);
    checkParty({"Momotaro"});
    CHECK(app.Recruits().Has(onitaiji::Guardian::Hisui));
    CHECK(flow.CurrentScene()->Phases().Current() == "MasterEvent");
    CHECK(flow.CurrentScene()->DropPlacements().empty() && enemies().empty());
    CHECK(flow.CurrentScene()->GetPauseMenuItems().empty());
    revisitForTest("OniTaiji.GoSnow");
    CHECK(flow.CurrentRegisteredID() == "Snow");
    checkParty({"Momotaro", "InumaruCompanion"});
    if (mode == "--recruit")
    {
        // 雪原を再攻略しても翡翠は二重加入せず、師匠は行き先から尋ねる。
        const auto returnToMountain = [&](int expectedPeaches)
        {
            auto* again = dynamic_cast<onitaiji::FieldScene*>(flow.CurrentScene());
            CHECK(again);
            for (int i = 0; i < 1000 && again->Phases().Current() != "MasterEvent"; ++i)
            {
                for (const auto& enemy : enemies())
                {
                    enemy.Resolve()->ReceiveHit({{"damage", 10000}});
                }
                step();
            }
            CHECK(again->Phases().Current() == "MasterEvent" && master(again));
            CHECK(!again->PlacedPrefab("StagePeach").Resolve());
            CHECK(app.Items().Count("Peach") == expectedPeaches);
            checkParty({"Momotaro", "InumaruCompanion"});
            again->PartyMembers().front().Resolve()->SetPosition(master(again)->GetPosition());
            for (int i = 0; i < 15; ++i)
            {
                step();
            }
            CHECK(chooseTravel(0) < firstSnow);
            ready();
            CHECK(flow.CurrentRegisteredID() == "Mountain");
            checkParty({"Momotaro", "InumaruCompanion", "HisuiCompanion"});
        };
        returnToMountain(snowPeaches);
        fightSarukichi();
        CHECK(app.Items().Count("Peach") == 3);
        chooseTravel(1);
        CHECK(flow.CurrentScene()->GetPauseMenuItems().empty());
        revisitForTest("OniTaiji.GoSnow");
        CHECK(flow.CurrentRegisteredID() == "Snow");
        returnToMountain(3);
        for (const auto* id : {"LowerFire", "MiddleFire", "UpperFire"})
        {
            flow.EmitSignal("Interaction.Activated", {{"placementId", id}});
            step();
        }
        step();
        CHECK(!flow.CurrentScene()->PlacedPrefab("StagePeach").Resolve());
        CHECK(flow.CurrentScene()->Phases().Current() == "SummitReady");
        CHECK(app.Items().Count("Peach") == 3);
        app.Shutdown();
        fs::remove_all(temp);
        std::cout << "Recruitment replay passed" << std::endl;
        return 0;
    }
    auto* returned = flow.CurrentScene();
    auto* binding = returned->FindPreviewTarget(returned->GetSceneLayoutDesc()->player->position);
    CHECK(binding);
    auto* body = dynamic_cast<Character*>(binding->prefab.Resolve());
    CHECK(body && body->GetStatus()->hp == 100);
    checkInventory(snowPeaches);
    std::vector<std::string> itemTargets;
    std::vector<int> counts;
    auto used = flow.GetEventBus().ConnectSlot(Events::Item::Used, [&](const Event& e) {
        CHECK(std::get<std::string>(e.payload.at("itemId")) == "Peach");
        CHECK(e.payload.size() == 2);
        itemTargets.push_back(std::get<std::string>(e.payload.at("targetId")));
    });
    auto changed = flow.GetEventBus().ConnectSlot(Events::Inventory::Changed, [&](const Event& e) {
        counts.push_back(int(std::get<std::int64_t>(e.payload.at("count"))));
    });
    const auto party = returned->PartyMembers();
    CHECK(party.size() == 2 && party.front().Resolve() == body);
    auto* ally = dynamic_cast<Character*>(party.back().Resolve());
    CHECK(ally && ally->DefinitionId() == "InumaruCompanion");
    ally->SetInt("hp", 70);
    returned->Hud().UpdateValues();
    CHECK(returned->Hud().Gauge("InumaruHP")->Ratio() == .7f);
    pressMenu(toy::Button::North);
    pressMenu(toy::Button::Confirm);
    auto* list = dynamic_cast<DetailListActor*>(ui->GetTop());
    CHECK(list && list->Entries().size() == 1 && !list->Entries().front().enabled);
    auto targets = [&] {
        pressMenu(toy::Button::Confirm);
        auto* page = dynamic_cast<DetailListActor*>(ui->GetTop());
        CHECK(page && returned->IsMenuOpen("PartyTarget") && page->Entries().size() == 2);
        CHECK(page->Entries()[0].label == "桃太郎" && page->Entries()[1].label == "犬丸");
        return page;
    };
    auto recoveryCount = [&]
    {
        int count{};
        for (auto handle : actors->ActorsWith<toy::AgentMoveComponent>())
        {
            auto* actor = handle.Resolve();
            if (actor && !actor->GetComponent<toy::ColliderComponent>() &&
                dynamic_cast<Projectile*>(Probe::FromActor(actor)))
            {
                ++count;
            }
        }
        return count;
    };
    CHECK(list->Entries().front().disabledReason == "今は使えません。");
    pressMenu(toy::Button::Confirm);
    CHECK(ui->GetTop() == list && !returned->IsMenuOpen("PartyTarget"));
    pressMenu(toy::Button::Cancel);
    pressMenu(toy::Button::Cancel);
    CHECK(!ui->IsGamePaused() && recoveryCount() == 0);
    CHECK(app.Items().Count("Peach") == snowPeaches && ally->GetStatus()->hp == 70);
    CHECK(itemTargets.empty() && counts.empty());
    ally->SetInt("hp", 100);
    returned->Hud().UpdateValues();
    int spells = 0;
    auto magicUsed = flow.GetEventBus().ConnectSlot(Events::Skill::Used, [&](const Event& event) {
        CHECK(std::get<std::string>(event.payload.at("skillId")) == "OniTaiji.Momotaro.Heal");
        CHECK(event.payload.size() == 2);
        CHECK(std::get<std::string>(event.payload.at("targetId")) == std::to_string(party.back().InstanceId()));
        ++spells;
    });
    auto openMagic = [&] {
        pressMenu(toy::Button::North);
        pressMenu(toy::Button::DPadDown);
        pressMenu(toy::Button::Confirm);
        auto* magic = dynamic_cast<DetailListActor*>(ui->GetTop());
        CHECK(magic && returned->IsMenuOpen("Magic") && magic->Entries().size() == 2);
        CHECK(magic->Entries()[0].label == "回復" && magic->Entries()[1].label == "火球");
        return magic;
    };
    auto* magic = openMagic();
    CHECK(!magic->Entries()[0].enabled && !magic->Entries()[0].disabledReason.empty());
    pressMenu(toy::Button::Confirm);
    CHECK(ui->GetTop() == magic);
    pressMenu(toy::Button::Cancel);
    pressMenu(toy::Button::Cancel);
    ally->SetInt("hp", 45);
    magic = openMagic();
    CHECK(magic->Entries()[0].enabled && magic->Entries()[0].value == "MP 25");
    CHECK(magic->Status() == "MP 100 / 100");
    pressMenu(toy::Button::DPadDown);
    CHECK(!magic->Entries()[1].enabled && !magic->Entries()[1].disabledReason.empty());
    pressMenu(toy::Button::Confirm);
    CHECK(ui->GetTop() == magic && magic->SelectedIndex() == 1);
    pressMenu(toy::Button::DPadUp);
    auto* choice = targets();
    CHECK(!choice->Entries()[0].enabled && choice->Entries()[1].enabled);
    pressMenu(toy::Button::DPadDown);
    pressMenu(toy::Button::Confirm);
    CHECK(dynamic_cast<toy::ConfirmDialogActor*>(ui->GetTop()));
    pressMenu(toy::Button::Cancel);
    CHECK(ui->GetTop() == choice && ally->GetStatus()->hp == 45 && magic->Status() == "MP 100 / 100");
    pressMenu(toy::Button::Confirm);
    pressMenu(toy::Button::Confirm);
    CHECK(ui->GetTop() == magic && ui->IsGamePaused() && ally->GetStatus()->hp == 75 && body->GetStatus()->hp == 100);
    CHECK(magic->Status() == "MP 75 / 100" && magic->SelectedIndex() == 0 && !magic->Feedback().empty());
    CHECK(!magic->Entries()[0].enabled && magic->Entries()[0].disabledReason.find("再使用") != std::string::npos);
    for (int i = 0; i < 100; ++i) step();
    pressMenu(toy::Button::Confirm);
    CHECK(ui->GetTop() == magic && returned->Hud().Gauge("PlayerHP")->Ratio() == 1.f);
    CHECK(returned->Hud().Gauge("PlayerMP")->Ratio() == .75f);
    CHECK(returned->Hud().Gauge("MagicCooldown")->Ratio() == 0.f);
    pressMenu(toy::Button::Cancel);
    pressMenu(toy::Button::Cancel);
    CHECK(recoveryCount() == 1 && ally->GetStatus()->hp == 75);
    CHECK(spells == 1 && !ui->IsGamePaused() && app.Items().Count("Peach") == snowPeaches);
    step(toy::InputState::FromPressed({toy::Button::L2, toy::Button::South}));
    CHECK(!body->IsAttacking() && returned->Hud().Gauge("MagicCooldown")->Ratio() > 0.f);
    for (int i = 0; i < 82; ++i) step();
    CHECK(recoveryCount() == 0 && body->GetStatus()->hp == 100);
    const auto beforeCast = body->Resource("MP").lock()->pool.Value();
    step(toy::InputState::FromPressed({toy::Button::L2, toy::Button::South}));
    CHECK(!body->IsAttacking() && body->Resource("MP").lock()->pool.Value() >= beforeCast);
    CHECK(returned->Hud().Gauge("MagicCooldown")->Ratio() == 1.f && recoveryCount() == 0);
    magic = openMagic();
    CHECK(magic->Entries()[0].enabled);
    pressMenu(toy::Button::Cancel);
    pressMenu(toy::Button::Cancel);
    body->ReceiveHit({{"damage", 10000}});
    retryStage();
    CHECK(app.Items().Count("Peach") == snowPeaches);
    checkParty({"Momotaro", "InumaruCompanion"});
    CHECK(app.Recruits().Has(onitaiji::Guardian::Hisui));
    flow.EmitSignal("OniTaiji.PlayerSpawnFailed");
    step();
    ready();
    CHECK(flow.CurrentRegisteredID() == "Title");
    CHECK(app.Items().Items().empty());
    CHECK(!app.Progress().HasPeach(onitaiji::Guardian::Inumaru));
    CHECK(!app.Recruits().Has(onitaiji::Guardian::Inumaru) && !app.Recruits().Has(onitaiji::Guardian::Hisui));
    app.Shutdown();
    fs::remove_all(temp);
    std::cout << "OniTaiji: Title -> Prologue -> Field, " << peachCount << " peaches, MidBoss, MasterTalk -> Snow, 2 camps -> Hisui -> Field -> Snow passed\n";
}
