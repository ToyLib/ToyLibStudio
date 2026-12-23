#include "CharacterValidation.h"
#include "KitCore/ProjectPaths.h"
#include "KitCharacter/CharacterRegistry.h"
#include "KitCharacter/StateMachinePresets.h"
#include "KitCharacter/Control/PlayerControls.h"
#include "KitStudio/GearPaths.h"
#include "Utils/JsonHelper.h"
#include <algorithm>
#include <fstream>
#include <sstream>
#include "KitGameplay/MovementUtil.h"
#include "Input/InputSystem.h"
#include "../CharacterProfile.h"

namespace toy::kit::runtime {
namespace {
using Json = nlohmann::json;
struct ProjectModules
{
    void (*load)() = nullptr;
    bool loading = false;
    std::vector<CharacterRegistry::Module> modules;
};

auto& Projects()
{
    static std::map<std::string, ProjectModules> projects;
    return projects;
}

bool InstallModules(const std::string& game, CharacterRegistry& registry)
{
    const auto it = Projects().find(game);
    if (it == Projects().end())
    {
        return false;
    }
    auto& project = it->second;
    if (project.loading)
    {
        throw std::logic_error("Recursive character registration: " + game);
    }
    if (project.modules.empty() && project.load)
    {
        // Designer がゲームより先に開く場合。失敗したコンストラクタの途中結果は残さない。
        project.loading = true;
        try
        {
            project.load();
        }
        catch (...)
        {
            project.modules.clear();
            project.loading = false;
            throw;
        }
        project.loading = false;
        project.load = nullptr;
    }
    // モジュールのないゲームは標準機能と生成済み一覧だけで編集できる。
    if (project.modules.empty())
    {
        return false;
    }
    for (auto install : project.modules)
    {
        install(registry);
    }
    return true;
}

void ReadFields(const Json& json, CharacterRegistry::BehaviorSpec& spec)
{
    spec.description = json.value("description", "");
    if (!json.contains("fields"))
    {
        return;
    }
    for (const auto& [key, item] : json.at("fields").items())
    {
        CharacterRegistry::Field field{item.at("label"), item.value("unit", ""),
                                       item.at("min"), item.at("max"), item.at("step")};
        if (!spec.defaults.contains(key) || !std::isfinite(field.min) || !std::isfinite(field.max) ||
            !std::isfinite(field.step) || field.step <= 0 || field.min < 0 ||
            !(field.min <= spec.defaults.at(key) && spec.defaults.at(key) <= field.max))
        {
            throw std::invalid_argument("Invalid parameter range: " + key);
        }
        spec.fields.emplace(key, std::move(field));
    }
}

}

void CharacterRegistry::RegisterAction(ActionSpec spec)
{
    const auto id = spec.id;
    if (id.find('.') == std::string::npos || id.starts_with('.') || id.ends_with('.') ||
        spec.description.empty() || (!spec.Executable() && !spec.catalogOngoing && spec.service.empty()) ||
        (spec.Ongoing() && (spec.handler || !spec.service.empty())) ||
        spec.policy.channels.contains("") || !std::isfinite(spec.policy.duration) || spec.policy.duration < 0 ||
        !actions.emplace(id, std::move(spec)).second)
    {
        throw std::invalid_argument("Invalid or duplicate Action " + id);
    }
}

// 役割に応じて標準のアクションと遷移条件を登録し、グラフから ID で参照できるようにする。
void CharacterRegistry::Standard(const CharacterDesc& data)
{
    if (standardInstalled)
    {
        return;
    }
    standardInstalled = true;
    if (data.role == CharacterRole::Enemy || data.role == CharacterRole::Companion)
    {
        CombatActions(data);
    }
    if (data.role == CharacterRole::Player)
    {
        conditions.emplace("ToyKit.TargetLocked", PlayerStateMachine::TargetLocked);
        conditions.emplace("ToyKit.TargetReleased", PlayerStateMachine::TargetReleased);
        RegisterAction({"ToyKit.SelectTarget", "L2 でロック、L1 / R1 で切替、B で解除",
            [](Character& body, const ActionRequest& request) {
                if (!request.input)
                {
                    return false;
                }
                const auto& input = *request.input;
                if (input.Pressed(Button::B))
                {
                    body.ReleaseTarget();
                }
                else if (input.Pressed(Button::L2))
                {
                    body.TryLockOnTarget();
                }
                else
                {
                    character::SelectPlayerTarget(body, input);
                }
                return true;
            }, true, true});
        // プレイヤーの入力を移動やジャンプなどの標準アクション要求に変換する。
        struct PlayerControl final : Behavior
        {
            void Input(BehaviorContext& ctx, const InputState& input) override
            {
                ctx.Request("ToyKit.Move", &input);
                if (input.Pressed(Button::A))
                {
                    ctx.Request("ToyKit.Jump");
                }
                if (input.Pressed(Button::L1) || input.Pressed(Button::R1) ||
                    input.Pressed(Button::L2) || input.Pressed(Button::B))
                {
                    ctx.Request("ToyKit.SelectTarget", &input);
                }
            }
        };
        BehaviorSpec control{{"ToyKit.Move", "ToyKit.Jump", "ToyKit.SelectTarget"},
                             [](const auto&) { return std::make_unique<PlayerControl>(); }};
        control.preset = true;
        behaviors.emplace("ToyKit.PlayerControl", std::move(control));
        const auto motions = data.ResolvePlayerMotions();
        RegisterAction({"ToyKit.Move", "入力で移動する",
            [motions](Character& actor, const ActionRequest& request) {
                if (!request.input || actor.IsPlayingAnimationOnce())
                {
                    return false;
                }
                actor.ApplyMovementInput(*request.input);
                actor.PlayAnimation(actor.GetVerticalVelocity() != 0.f ? motions.jump :
                                actor.IsMoving() ? (actor.IsTargetLocked() ? motions.lockOnMove : motions.run) : motions.idle);
                return true;
            }, true, true, {}, false, {{"Movement"}}});
        RegisterAction({"ToyKit.Jump", "ジャンプする",
            [motions](Character& actor, const ActionRequest&) {
                if (!actor.IsGrounded() || actor.GetVerticalVelocity() != 0.f || actor.IsPlayingAnimationOnce())
                {
                    return false;
                }
                actor.Jump();
                actor.PlayAnimation(motions.jump);
                return true;
            }, true, false, {}, false, {{"Movement"}}});
    }
    conditions.emplace("ToyKit.Defeated", [](const Observation& o) { return o.body.IsDefeated(); });
    conditions.emplace("ToyKit.Dialogue", [](const Observation& o) { return o.dialogue; });
    conditions.emplace("ToyKit.DialogueEnded", [](const Observation& o) { return !o.dialogue; });
    behaviors.emplace("ToyKit.Inactive", BehaviorSpec{{}, [](const auto&) { return std::make_unique<Behavior>(); }});
    conditions.emplace("ToyKit.AfterDelay", [](const Observation& info) { return info.elapsed >= info.delay; });
    const int idle = data.role == CharacterRole::Player ? data.ResolvePlayerMotions().idle : data.motions.idle;
    RegisterAction({"ToyKit.Idle", "待機モーションを再生する",
        [idle](Character& actor, const ActionRequest&) {
            actor.PlayAnimation(idle);
            return true;
        }});
    ActionSpec setLight{"ToyKit.SetLight", "指定したキャラクターライトを点灯・消灯する",
        [](Character& actor, const ActionRequest& r) {
            return r.light && actor.SetLightEnabled(r.light->name, r.light->enabled);
        }};
    setLight.allowWhileBusy = true;
    setLight.allowDuringHitStop = true;
    RegisterAction(std::move(setLight));
    RegisterAction({"ToyKit.FaceTarget", "対象の方向を向く。Agent は movement.turnSpeed に従って旋回を続ける",
        [](Character& actor, const ActionRequest& request) {
            if (!request.target || !request.target->IsActive())
            {
                return false;
            }
            FaceTowardPointXZ(actor, request.target->GetPosition());
            return true;
        }});
    RegisterAction({"ToyKit.Patrol", "配置した経路を巡回する", {}, false, false, "Patrol"});
    RegisterAction({"ToyKit.Flee", "対象に背を向けて逃げる。Agent は逃走方向との角度差が60度以内で走り出す", [clip = data.motions.flee]
        (Character& actor, const ActionRequest& r) {
            if (!r.target || r.dt <= 0)
            {
                return false;
            }
            const auto direction = DirectionAwayFromPointXZ(actor, r.target->GetPosition());
            FaceDirectionXZ(actor, direction);
            // 旋回中に後ろ向きに滑らないよう、逃走方向とのずれが60度以内で走り出す。
            // 即時に向くキャラクターは従来どおり同じフレームから移動する。
            if (Vector3::Dot(actor.GetForward(), direction) < .5f)
            {
                return true;
            }
            MoveInDirectionXZ(actor, direction, r.State().fleeSpeed, r.dt);
            actor.PlayAnimation(clip);
            return true;
        }, false, false, {}, false, {{"Movement"}}});
    const int walk = data.role == CharacterRole::Player ? data.ResolvePlayerMotions().run : data.motions.wander;
    // NPC も遊びや観察で回り込めるようにする。戦闘用クリップがない役割では歩行を使う。
    const int strafe = data.role == CharacterRole::Enemy || data.role == CharacterRole::Companion
        ? data.motions.strafe : walk;
    RegisterAction({"ToyKit.Strafe", "対象の周りを横移動する (x の符号が左右)",
        [strafe](Character& body, const ActionRequest& r) {
            if (!r.target || !r.target->IsActive() || r.target->IsDefeated() || r.dt <= 0)
            {
                return false;
            }
            const auto center = r.target->GetPosition();
            const auto v = body.GetPosition() - center;
            const float radius = GetDistanceXZ(body, center);
            if (radius < .1f)
            {
                return false;
            }
            const float angle = (r.offset.x < 0 ? -1 : 1) * r.State().combat.strafeSpeed * r.dt / radius;
            const float c = std::cos(angle), s = std::sin(angle);
            const auto destination = center + Vector3(v.x * c - v.z * s, v.y, v.x * s + v.z * c);
            MoveByXZ(body, destination - body.GetPosition());
            FaceTowardPointXZ(body, center);
            body.PlayAnimation(strafe);
            return true;
        }, false, false, {}, true, {{"Movement"}}});

    // 戦闘の射程とは独立に、対象を向いたまま指定した間合いまで前進・後退する。
    RegisterAction({"ToyKit.AdjustDistance", "対象との距離を stopDistance まで調整する (speed 指定可)",
        [walk, idle](Character& actor, const ActionRequest& r) {
            const float speed = r.offset.speed;
            const float stop = r.offset.stopDistance == -1 ? 2.f : r.offset.stopDistance;
            if (!r.target || !r.target->IsActive() || r.target->IsDefeated() || !(r.dt > 0) ||
                !std::isfinite(speed) || speed <= 0 || !std::isfinite(stop) || stop < 0)
            {
                return false;
            }
            const auto& goal = r.target->GetPosition();
            const float gap = stop - GetDistanceXZ(actor, goal);
            const float step = speed * r.dt;
            const auto away = DirectionAwayFromPointXZ(actor, goal);
            MoveByXZ(actor, away * std::clamp(gap, -step, step));
            FaceTowardPointXZ(actor, goal);
            actor.PlayAnimation(std::abs(gap) <= step ? idle : walk);
            return true;
        }, false, false, {}, false, {{"Movement"}}});
    RegisterAction({"ToyKit.WalkToOffset", "配置位置からの相対座標へ歩く (Tick)",
        [walk, idle](Character& actor, const ActionRequest& r) {
            const auto& p = r.offset;
            if (!(r.dt > 0 && p.speed > 0) || !std::isfinite(p.x) || !std::isfinite(p.z) ||
                !std::isfinite(p.speed) || actor.IsPlayingAnimationOnce())
            {
                return false;
            }
            const bool arrived = actor.WalkToward(r.home + Vector3(p.x, 0, p.z), p.speed, r.dt);
            actor.PlayAnimation(arrived ? idle : walk);
            return true;
        }, false, false, {}, true, {{"Movement"}}});
    // 待機状態への入場時と、中断していた待機状態への復帰時に Idle を要求する。
    struct IdleBehavior final : Behavior
    {
        void Lifecycle(BehaviorContext& ctx, Phase phase) override
        {
            if (phase == Phase::Enter || phase == Phase::Resume)
            {
                ctx.Request("ToyKit.Idle");
            }
        }
    };
    behaviors.emplace("ToyKit.Idle", CharacterRegistry::BehaviorSpec{{"ToyKit.Idle"}, [](const auto&) {
        return std::make_unique<IdleBehavior>();
    }, {}, {{"delay", 3.f}}});
    // 巡回経路のある個体だけを歩かせ、未設定の個体は待機させる。
    struct Patrol final : Behavior
    {
        void Tick(BehaviorContext& ctx, float) override
        {
            ctx.Request(ctx.Trait("hasPatrol").value() ? "ToyKit.Patrol" : "ToyKit.Idle");
        }
    };
    behaviors.emplace("ToyKit.Patrol", BehaviorSpec{{"ToyKit.Idle", "ToyKit.Patrol"},
        [](const auto&) { return std::make_unique<Patrol>(); }});
    for (const auto* id : {"ToyKit.Idle", "ToyKit.Inactive", "ToyKit.Patrol"})
    {
        behaviors.at(id).preset = true;
    }
}

bool CharacterRegistry::Link(const std::string& game, void (*load)())
{
    auto& project = Projects()[game];
    if (project.load && project.load != load)
    {
        throw std::logic_error("Duplicate project: " + game);
    }
    project.load = load;
    return true;
}

void CharacterRegistry::AddModule(const std::string& game, Module module)
{
    auto& modules = Projects()[game].modules;
    if (std::find(modules.begin(), modules.end(), module) != modules.end())
    {
        return;
    }
    modules.push_back(module);
}

static bool RegisterProject(CharacterRegistry& registry, const std::filesystem::path& game,
                            const CharacterDesc& data, std::shared_ptr<CharacterDefinitions> definitions)
{
    registry.definitions = std::move(definitions);
    const bool linked = InstallModules(game.filename().string(), registry);
    registry.Standard(data);
    return linked;
}

CharacterRegistry CharacterRegistry::ForRuntime(const AssetManager& assets, const CharacterDesc& data,
                                                  std::shared_ptr<CharacterDefinitions> definitions)
{
    CharacterRegistry registry;
    const auto game = ProjectPaths::Base(assets);
    RegisterProject(registry, game, data, std::move(definitions));
    registry.LoadScripts(game, GearPaths::IsManaged(assets));
    return registry;
}

CharacterRegistry CharacterRegistry::ForProject(const std::filesystem::path& game, const CharacterDesc& data,
                                                  std::shared_ptr<CharacterDefinitions> definitions)
{
    CharacterRegistry registry;
    const bool linked = RegisterProject(registry, game, data, std::move(definitions));
    const auto file = std::filesystem::absolute(game / "KitGear/Generated/CharacterAPI.json");
    const auto name = game.filename().string();
    const bool verified = linked && registry.definitions && registry.definitions->verified.contains(file);
    if (!verified && std::filesystem::exists(file))
    {
        TOY_PROFILE_SCOPE(catalog);
        try
        {
            std::ifstream input(file);
            const auto json = Json::parse(input);
            if (json.at("version") != 1 || json.at("game") != name)
            {
                throw std::invalid_argument("API version or game mismatch");
            }
            if (linked)
            {
                if (json != Json::parse(Catalog(name).Metadata(name)))
                {
                    registry.catalogStatus = "API 一覧が古いためリンク済みの登録を使用します";
                }
                else if (registry.definitions)
                {
                    registry.definitions->verified.insert(file);
                }
            }
            else
            {
                auto copy = registry;
                copy.offline = true;
                if (json.contains("stateGraphs"))
                {
                    for (const auto& [id, graph] : json.at("stateGraphs").items())
                    {
                        copy.nativeGraphs.emplace(id, ParseDefinition(graph.dump(), id));
                    }
                }
                if (json.contains("assignments"))
                {
                    json.at("assignments").get_to(copy.assignments);
                    for (const auto& [actor, id] : copy.assignments)
                    {
                        if (!character::ValidId(actor) || !copy.nativeGraphs.contains(id))
                        {
                            throw std::invalid_argument("Invalid StateMachine assignment: " + actor);
                        }
                    }
                }
                for (const auto& a : json.at("actions"))
                {
                    std::string id = a.at("id");
                    if (id.starts_with("ToyKit."))
                    {
                        continue;
                    }
                    ActionSpec spec{id, a.at("description"), {}, a.at("playerOnly"), a.at("requiresInput"),
                                    a.at("service"), a.value("walkOffset", false)};
                    spec.catalogOngoing = a.value("ongoing", false);
                    if (a.contains("channels"))
                    {
                        spec.policy = {a.at("channels").get<std::set<std::string>>(), a.at("priority"),
                                       a.at("interruptible"), a.at("resumeOnPop"), a.at("cancelOnDamage"), a.at("duration")};
                    }
                    copy.actions.emplace(id, std::move(spec));
                }
                for (const auto& b : json.at("behaviors"))
                {
                    std::string id = b.at("id");
                    if (!id.starts_with("ToyKit."))
                    {
                        BehaviorSpec spec{b.at("requiredActions"), {}, b.value("script", ""),
                                          b.at("defaults"), !b.value("luaOnly", false)};
                        if ((!spec.catalogOnly || b.contains("script")) &&
                            character::BehaviorScriptPath(game, spec.script).empty())
                        {
                            throw std::invalid_argument("Invalid Behavior script: " + id);
                        }
                        ReadFields(b, spec);
                        copy.behaviors.emplace(id, std::move(spec));
                    }
                }
                for (const auto& id : json.at("conditions"))
                {
                    copy.conditions.emplace(id.get<std::string>(), Condition{});
                }
                copy.catalogStatus = "生成済み API を参照中。ゲーム固有の C++ 実装は未リンクです。";
                registry = std::move(copy);
            }
        }
        catch (const std::exception& e)
        {
            registry.catalogStatus = e.what();
        }
    }
    else if (!linked)
    {
        registry.catalogStatus = "Kit 標準のみ。ゲーム API 未検証";
    }
    registry.LoadScripts(game, true);
    return registry;
}

std::filesystem::path CharacterRegistry::ScriptPath(const BehaviorSpec& spec) const
{
    if (spec.preset)
    {
        return ProjectPaths::StandardRoot(gameRoot) / "Behaviors" / spec.script;
    }
    return character::BehaviorScriptPath(gameRoot, spec.script);
}

// プロジェクトで定義されたスクリプトを読み込み、振る舞いの識別子から参照できるようにする。
CharacterDefinitions::Scripts CharacterDefinitions::ReadScripts(const std::filesystem::path& root, bool studio)
{
    TOY_PROFILE_SCOPE(declarations);
    Scripts result;
    namespace fs = std::filesystem;
    const auto standard = ProjectPaths::StandardRoot(root);
    const auto presets = standard / "Behaviors";
    if (fs::is_directory(presets))
    {
        if (fs::canonical(presets).parent_path() != fs::canonical(standard))
        {
            throw std::invalid_argument("Invalid preset directory");
        }
        for (const auto& file : fs::directory_iterator(presets))
        {
            if (file.path().extension() != ".json")
            {
                continue;
            }
            const auto name = file.path().stem().string();
            const auto id = "ToyKit.Preset." + name;
            CharacterRegistry::BehaviorSpec spec;
            spec.preset = true;
            spec.parameterSchema = id;
            spec.script = name + ".lua";
            const auto lua = presets / spec.script;
            if (!GearPaths::ValidId(name) || file.is_symlink() || !file.is_regular_file() ||
                fs::is_symlink(lua) || !fs::is_regular_file(lua) || result.contains(id))
            {
                throw std::invalid_argument("Invalid or duplicate preset " + id);
            }
            std::ifstream in(file.path());
            const auto json = Json::parse(in);
            if (json.at("version") != 1 || json.at("id") != id || json.contains("script"))
            {
                throw std::invalid_argument("Invalid preset " + id);
            }
            json.at("requiredActions").get_to(spec.requiredActions);
            spec.defaults = json.value("defaults", character::BehaviorArgs{});
            spec.library.displayName = json.value("displayName", "");
            spec.library.category = json.value("category", "");
            spec.library.requirements = json.value("requirements", "");
            spec.library.tags = json.value("tags", std::vector<std::string>{});
            ReadFields(json, spec);
            if (spec.fields.size() != spec.defaults.size())
            {
                throw std::invalid_argument("Missing preset fields " + id);
            }
            result.emplace(id, Declaration{std::move(spec)});
        }
    }
    if (!studio)
    {
        return result;
    }
    const auto dir = root / character::BehaviorDirectory;
    if (!fs::is_directory(dir))
    {
        return result;
    }
    for (const auto& file : fs::directory_iterator(dir))
    {
        if (file.path().extension() != ".json")
        {
            continue;
        }
        const auto script = file.path().stem().string() + ".lua";
        const auto lua = character::BehaviorScriptPath(root, script);
        if (file.is_symlink() || !file.is_regular_file() || lua.empty() || !fs::is_regular_file(lua))
        {
            throw std::invalid_argument("Invalid Lua behavior pair " + file.path().string());
        }
        std::ifstream input(file.path());
        auto json = Json::parse(input);
        auto id = json.at("id").get<std::string>();
        if (id.starts_with("ToyKit.Preset.") || json.at("version") != 1 || id.empty() || json.contains("script"))
        {
            throw std::invalid_argument("Invalid Lua behavior " + file.path().string());
        }
        auto [it, fresh] = result.try_emplace(id);
        if (!fresh)
        {
            throw std::invalid_argument("Duplicate behavior spec " + id);
        }
        auto& spec = it->second.spec;
        it->second.inherits = !json.contains("requiredActions");
        if (it->second.inherits && json.contains("defaults"))
        {
            throw std::invalid_argument("Missing Behavior spec " + id);
        }
        if (!it->second.inherits)
        {
            json.at("requiredActions").get_to(spec.requiredActions);
            spec.defaults = json.value("defaults", character::BehaviorArgs{});
            ReadFields(json, spec);
            spec.parameterSchema = json.value("parameterSchema", "");
            for (auto& [key, value] : spec.defaults)
            {
                if (key.empty() || !std::isfinite(value) || value < 0)
                {
                    throw std::invalid_argument("Invalid default " + id + "." + key);
                }
            }
        }
        spec.script = script;
    }
    return result;
}

void CharacterRegistry::LoadScripts(const std::filesystem::path& root, bool studio)
{
    gameRoot = root.filename().empty() ? root.parent_path() : root;
    CharacterDefinitions local;
    auto& cache = definitions ? definitions->scripts : local.scripts;
    const auto key = std::pair{std::filesystem::absolute(gameRoot), studio};
    auto found = cache.find(key);
    if (found == cache.end())
    {
        found = cache.emplace(key, CharacterDefinitions::ReadScripts(gameRoot, studio)).first;
    }
    for (const auto& [id, declaration] : found->second)
    {
        if (!declaration.inherits)
        {
            if (!behaviors.emplace(id, declaration.spec).second)
            {
                throw std::invalid_argument("Duplicate behavior spec " + id);
            }
            continue;
        }
        auto it = behaviors.find(id);
        if (it == behaviors.end())
        {
            if (!catalogStatus.empty() && !offline)
            {
                continue;
            }
            throw std::invalid_argument("Missing Behavior spec " + id);
        }
        if (it->second.preset || !it->second.script.empty())
        {
            throw std::invalid_argument("Duplicate behavior spec " + id);
        }
        it->second.script = declaration.spec.script;
    }
}

const StateGraph& CharacterDefinitions::Graph(const std::filesystem::path& file,
                                              const StateGraph* native)
{
    const auto key = std::filesystem::absolute(file);
    if (auto it = graphs.find(key); it != graphs.end())
    {
        return it->second;
    }
    return graphs.emplace(key, native ? ApplyOverrides(*native, file) : ReadDefinition(file)).first->second;
}

std::string CharacterRegistry::GraphId(const CharacterDesc& data) const
{
    if (const auto it = assignments.find(data.id); it != assignments.end())
    {
        return it->second;
    }
    if (!character::ValidId(data.stateGraph))
    {
        throw std::invalid_argument(data.id + ": State Machine が未設定です。C++ の AssignTo と Character の設定を確認してください。");
    }
    return data.stateGraph;
}

std::unique_ptr<Behavior> CharacterRegistry::Create(const character::StateDefinition& row, const std::string& actor) const
{
    const auto& spec = behaviors.at(row.behavior);
    if (row.implementation == "Lua")
    {
        auto lua = MakeLuaStateBehavior(ScriptPath(spec), actor + "/" + row.id, spec.draftSource,
                                        ProjectPaths::StandardRoot(gameRoot));
        lua->CaptureConsole(console);
        return lua;
    }
    return spec.create(ResolveParameters(row));
}

const std::map<std::string, CharacterRegistry::BehaviorSpec>& CharacterRegistry::StandardSchemas()
{
    static const auto schemas = [] {
        std::map<std::string, BehaviorSpec> result;
        auto& battle = result["ToyKit.Battle"];
        battle.parameterSchema = "ToyKit.Battle";
        const character::CombatPersonality style;
        for (const auto& p : character::CombatParameters)
        {
            battle.defaults[p.key] = style.*p.member;
            battle.fields[p.key] = {p.label, "", p.min, p.max, .01f};
        }
        battle.defaults["disengageDistance"] = character::StateTuning{}.disengageDistance;
        battle.fields["disengageDistance"] = {"戦闘終了距離", "m", 1, 100, .1f};
        battle.defaults["approachOnAttack"] = style.approachOnAttack;
        battle.fields["approachOnAttack"] = {"攻撃時に踏み込む", "", 0, 1, 1};
        battle.defaults["maxApproach"] = style.maxApproach;
        battle.fields["maxApproach"] = {"最大踏み込み距離", "m", 0, 20, .1f};
        auto& flee = result["ToyKit.Flee"];
        flee.parameterSchema = "ToyKit.Flee";
        const auto defaults = character::MakeDefaultFleeDesc();
        for (const auto& p : character::FleeParameters)
        {
            flee.defaults[p.key] = defaults.*p.member;
            flee.fields[p.key] = {p.label, "", p.min, p.max, .01f};
        }
        return result;
    }();
    return schemas;
}

const CharacterRegistry::BehaviorSpec& CharacterRegistry::StateParameters(const character::StateDefinition& row) const
{
    if (row.parameterSchema.empty())
    {
        return behaviors.at(row.behavior);
    }
    if (auto it = StandardSchemas().find(row.parameterSchema); it != StandardSchemas().end())
    {
        return it->second;
    }
    const auto it = behaviors.find(row.parameterSchema);
    if (it == behaviors.end() || !it->second.preset || it->second.defaults.empty())
    {
        throw std::invalid_argument(row.id + "：不明なステートパラメーター定義 " + row.parameterSchema);
    }
    return it->second;
}

character::BehaviorArgs CharacterRegistry::ResolveParameters(const character::StateDefinition& row) const
{
    const auto& schema = StateParameters(row);
    auto args = schema.Resolve(row.parameters);
    // Behavior-specific fallbacks must not overwrite the state's values.
    if (row.behavior != row.parameterSchema && !row.parameterSchema.empty())
    {
        const auto& defaults = behaviors.at(row.behavior).defaults;
        args.insert(defaults.begin(), defaults.end());
    }
    return args;
}

character::BehaviorArgs CharacterRegistry::BehaviorSpec::Resolve(const character::BehaviorArgs& overrides) const
{
    auto args = defaults;
    for (const auto& [key, value] : overrides)
    {
        args[key] = value;
    }
    return args;
}

std::optional<CharacterRegistry::BehaviorSpec::Issue>
CharacterRegistry::BehaviorSpec::ParameterIssue(const character::BehaviorArgs& overrides) const
{
    for (const auto& [key, value] : overrides)
    {
        if (!defaults.contains(key))
        {
            return Issue{key, "未定義のパラメーター " + key};
        }
        if (!std::isfinite(value) || value < 0)
        {
            return Issue{key, key + " は 0 以上の数値にしてください。"};
        }
        if (auto it = fields.find(key); it != fields.end())
        {
            const auto& f = it->second;
            if (value < f.min || value > f.max)
            {
                std::ostringstream text;
                text << f.label << " は " << f.min << "〜" << f.max << " " << f.unit << " の範囲で設定してください。";
                return Issue{key, text.str()};
            }
        }
    }
    if (parameterSchema == "ToyKit.Flee")
    {
        const auto args = Resolve(overrides);
        if (args.at("fleeDurationMin") > args.at("fleeDurationMax"))
        {
            return Issue{"fleeDurationMin", "逃走時間の下限は上限以下にしてください。"};
        }
        if (args.at("observeDurationMin") > args.at("observeDurationMax"))
        {
            return Issue{"observeDurationMin", "観察時間の下限は上限以下にしてください。"};
        }
    }
    if (parameterSchema == "ToyKit.Battle" && overrides.contains("approachOnAttack") &&
        overrides.at("approachOnAttack") != 0 && overrides.at("approachOnAttack") != 1)
    {
        return Issue{"approachOnAttack", "踏み込みは 0 または 1 を指定してください。"};
    }
    // プリセットをゲーム側へ複製した後も、State の上書きと既定値を合わせて判定する。
    const auto checkDistances = [&](const char* nearKey, const char* farKey) -> std::optional<Issue>
    {
        const auto args = Resolve(overrides);
        if (!args.contains(nearKey) || !args.contains(farKey))
        {
            return Issue{nearKey, "距離パラメーターが不足しています。"};
        }
        if (args.at(nearKey) >= args.at(farKey))
        {
            return Issue{nearKey, std::string(nearKey) + " は " + farKey + " より小さくしてください。"};
        }
        return {};
    };
    if (parameterSchema == "ToyKit.Preset.Friendly")
    {
        return checkDistances("greetDistance", "noticeDistance");
    }
    if (parameterSchema == "ToyKit.Preset.Timid")
    {
        return checkDistances("noticeDistance", "safeDistance");
    }
    if (parameterSchema == "ToyKit.Preset.Territorial")
    {
        return checkDistances("stopDistance", "guardRadius");
    }
    if (parameterSchema == "ToyKit.Preset.Flee")
    {
        return checkDistances("escapeDistance", "safeDistance");
    }
    if (parameterSchema == "ToyKit.Preset.Shy")
    {
        return checkDistances("escapeDistance", "followDistance");
    }
    if (parameterSchema == "ToyKit.Preset.Curious")
    {
        return checkDistances("stopDistance", "noticeDistance");
    }
    if (parameterSchema == "ToyKit.Preset.KeepDistance")
    {
        return checkDistances("minDistance", "maxDistance");
    }
    if (parameterSchema == "ToyKit.Preset.FollowLeader")
    {
        const auto args = Resolve(overrides);
        for (const auto* key : {"followSpeed", "followDistance", "stopDistance", "returnDistance", "maxLeaderDistance"})
        {
            if (!args.contains(key))
            {
                return Issue{key, std::string("追従パラメーターがありません。") + key};
            }
        }
        if (args.at("stopDistance") >= args.at("followDistance"))
        {
            return Issue{"stopDistance", "停止距離を追従開始距離より小さくしてください。"};
        }
        if (args.at("followDistance") > args.at("returnDistance"))
        {
            std::ostringstream text;
            text << "合流距離を追従開始距離（" << args.at("followDistance") << " m）以上にしてください。";
            return Issue{"returnDistance", text.str()};
        }
        if (args.at("returnDistance") >= args.at("maxLeaderDistance") || args.at("maxLeaderDistance") > 100.f)
        {
            return Issue{"maxLeaderDistance", "離脱距離を合流距離より大きく、100 m 以下にしてください。"};
        }
    }
    if (parameterSchema == "ToyKit.Preset.Wander")
    {
        const auto args = Resolve(overrides);
        for (const auto* key : {"waitMin", "waitMax", "walkMin", "walkMax"})
        {
            if (!args.contains(key))
            {
                return Issue{key, std::string("徘徊パラメーターがありません。") + key};
            }
        }
        if (args.at("waitMin") > args.at("waitMax"))
        {
            return Issue{"waitMax", "待機の最長時間を最短時間以上にしてください。"};
        }
        if (args.at("walkMin") > args.at("walkMax"))
        {
            return Issue{"walkMax", "歩行の最長時間を最短時間以上にしてください。"};
        }
    }
    return {};
}

CharacterRegistry::ActionUsers CharacterRegistry::CollectActionUsers(const StateGraph& d) const
{
    ActionUsers result;
    for (const auto& row : d.states)
    {
        const auto it = behaviors.find(row.behavior);
        if (it == behaviors.end())
        {
            continue; // Incomplete drafts are diagnosed by Validate.
        }
        for (const auto& id : it->second.requiredActions)
        {
            auto& users = result[id];
            if (users.empty() || users.back() != row.id)
            {
                users.push_back(row.id);
            }
        }
    }
    return result;
}

std::string CharacterRegistry::UnlinkedDependency(const StateGraph& d) const
{
    if (!offline)
    {
        return {};
    }
    const auto reason = [](const std::string& item) {
        return "プレビュー不可  " + item + " の C++ 実装が未リンクです。ゲームをリンクしたビルドで確認してください。";
    };
    for (const auto& row : d.states)
    {
        auto it = behaviors.find(row.behavior);
        if (row.implementation == "C++" && it != behaviors.end() && it->second.catalogOnly)
        {
            return reason(row.id + " / Behavior " + row.behavior);
        }
    }
    for (const auto& rule : d.transitions)
    {
        auto it = conditions.find(rule.condition);
        if (it != conditions.end() && !it->second)
        {
            return reason(rule.from + " / Condition " + rule.condition);
        }
    }
    // Every equipped action is bound when constructing the runtime, even if its state is inactive.
    for (const auto& [id, users] : CollectActionUsers(d))
    {
        if (!id.starts_with("ToyKit.") && actions.contains(id) && !actions.at(id).Executable())
        {
            return reason("Action " + id);
        }
    }
    return {};
}

// Sensing runs during Battle too. All FollowLeader states share the regroup thresholds.
character::CompanionDesc CharacterRegistry::CompanionDistances(const StateGraph& graph) const
{
    std::optional<character::CompanionDesc> resolved;
    for (const auto& row : graph.states)
    {
        const auto& spec = StateParameters(row);
        if (spec.parameterSchema != "ToyKit.Preset.FollowLeader")
        {
            continue;
        }
        const auto args = spec.Resolve(row.parameters);
        character::CompanionDesc f;
        f.followDistance = args.at("followDistance");
        f.stopDistance = args.at("stopDistance");
        f.returnDistance = args.at("returnDistance");
        f.maxLeaderDistance = args.at("maxLeaderDistance");
        if (resolved && (resolved->returnDistance != f.returnDistance || resolved->maxLeaderDistance != f.maxLeaderDistance))
        {
            throw std::invalid_argument(row.id + "：すべての追従ステートで合流・離脱距離を揃えてください。");
        }
        if (!resolved || row.id == graph.initial)
        {
            resolved = f;
        }
    }
    return resolved.value_or(character::CompanionDesc{});
}

// 状態グラフから参照する振る舞い、条件、アクションが登録内容と整合するかを検証する。
void CharacterRegistry::Validate(const CharacterDesc& data, const StateGraph& d) const
{
    ValidateStructure(d);
    toy::kit::detail::ValidateCharacterBody(data);
    if (const auto expected = GraphId(data); d.id != expected)
    {
        throw std::invalid_argument("Expected behavior " + expected);
    }
    for (const auto& row : d.states)
    {
        if (!behaviors.contains(row.behavior))
        {
            throw std::invalid_argument(row.id + ": unknown behavior " + row.behavior);
        }
        const auto& spec = behaviors.at(row.behavior);
        if ((row.implementation == "Lua" && spec.script.empty()) ||
            (row.implementation == "C++" && !spec.create && !spec.catalogOnly) ||
            (row.implementation != "Lua" && row.implementation != "C++"))
        {
            throw std::invalid_argument(row.id + ": missing implementation " + row.implementation);
        }
        const auto& schema = StateParameters(row);
        if ((schema.parameterSchema == "ToyKit.Preset.FollowLeader" || spec.parameterSchema == "ToyKit.Preset.FollowLeader")
            && data.role != CharacterRole::Companion)
        {
            throw std::invalid_argument(row.id + "：FollowLeader は Companion 専用です。");
        }
        auto stateValues = row.parameters;
        if (StandardSchemas().contains(row.parameterSchema))
        {
            std::erase_if(stateValues, [&](const auto& item) {
                return !schema.defaults.contains(item.first) && spec.defaults.contains(item.first);
            });
        }
        if (auto issue = schema.ParameterIssue(stateValues))
        {
            throw std::invalid_argument(row.id + "：" + issue->message);
        }
        if (&schema != &spec)
        {
            auto shared = schema.Resolve(row.parameters);
            std::erase_if(shared, [&](const auto& pair) { return !spec.defaults.contains(pair.first); });
            if (auto issue = spec.ParameterIssue(shared))
            {
                throw std::invalid_argument(row.id + "：" + issue->message);
            }
        }
        for (const auto& action : spec.requiredActions)
        {
            const auto it = actions.find(action);
            if (it == actions.end())
            {
                throw std::invalid_argument(row.id + ": missing action " + action);
            }
            if (it->second.playerOnly && data.role != CharacterRole::Player)
            {
                throw std::invalid_argument(row.id + ": player-only action " + action);
            }
        }
    }
    if (data.role == CharacterRole::Companion)
    {
        CompanionDistances(d);
    }
    for (const auto& r : d.transitions)
    {
        if (r.condition.starts_with(EventPrefix))
        {
            if (!ValidEvent(r.condition.substr(EventPrefix.size())))
            {
                throw std::invalid_argument(r.from + ": invalid Behavior event " + r.condition);
            }
        }
        else if (!conditions.contains(r.condition))
        {
            throw std::invalid_argument(r.from + ": unknown condition " + r.condition);
        }
    }
}

CharacterRegistry CharacterRegistry::Catalog(const std::string& game)
{
    auto catalog = TryCatalog(game);
    if (!catalog)
    {
        throw std::invalid_argument("No character modules: " + game);
    }
    return std::move(*catalog);
}

std::optional<CharacterRegistry> CharacterRegistry::TryCatalog(const std::string& game)
{
    if (!Projects().contains(game))
    {
        throw std::invalid_argument("Unknown game: " + game);
    }
    CharacterRegistry catalog;
    if (!InstallModules(game, catalog))
    {
        return std::nullopt;
    }
    CharacterDesc player;
    player.role = CharacterRole::Player;
    catalog.Standard(player);
    player.role = CharacterRole::Companion;
    catalog.CombatActions(player);
    return catalog;
}

std::string CharacterRegistry::Metadata(const std::string& game) const
{
    Json out{{"version", 1}, {"game", game}, {"actions", Json::array()}, {"behaviors", Json::array()},
             {"conditions", Json::array()}, {"hooks", {"onEnter","onSuspend","onResume","onExit","onInput","onTick"}}};
    if (!assignments.empty())
    {
        out["assignments"] = assignments;
    }
    for (const auto& [id, graph] : nativeGraphs)
    {
        out["stateGraphs"][id] = Json::parse(DefinitionJson(graph));
    }
    for (const auto& [id, spec] : actions)
    {
        out["actions"].push_back({{"id", id}, {"description", spec.description}, {"playerOnly", spec.playerOnly},
            {"requiresInput", spec.requiresInput}, {"walkOffset", spec.walkOffset}, {"service", spec.service},
            {"provider", id.substr(0, id.find('.'))}, {"ongoing", spec.Ongoing()}, {"channels", spec.policy.channels},
            {"priority", spec.policy.priority}, {"interruptible", spec.policy.interruptible},
            {"resumeOnPop", spec.policy.resumeOnPop}, {"cancelOnDamage", spec.policy.cancelOnDamage},
            {"duration", spec.policy.duration}});
    }
    for (const auto& [id, spec] : behaviors)
    {
        if (spec.preset && !spec.create)
        {
            continue;
        }
        Json entry{{"id", id}, {"requiredActions", spec.requiredActions}, {"defaults", spec.defaults}};
        if (!spec.preset && !spec.script.empty())
        {
            entry["script"] = spec.script;
            if (!spec.create && !spec.catalogOnly)
            {
                entry["luaOnly"] = true;
            }
        }
        if (spec.preset)
        {
            entry["preset"] = true;
        }
        if (!spec.description.empty())
        {
            entry["description"] = spec.description;
        }
        for (const auto& [key, field] : spec.fields)
        {
            entry["fields"][key] = {{"label", field.label}, {"unit", field.unit}, {"min", field.min},
                                     {"max", field.max}, {"step", field.step}};
        }
        out["behaviors"].push_back(std::move(entry));
    }
    for (const auto& [id, condition] : conditions)
    {
        out["conditions"].push_back(id);
    }
    return out.dump(2) + "\n";
}

std::string CharacterRegistry::LuaAnnotations() const
{
    std::string text = "---@meta\n--- Generated by CharacterAPI\n---@alias ActionId\n";
    for (const auto& [id, spec] : actions)
    {
        text += "---| " + Json(id).dump() + " # " + spec.description + "\n";
    }
    return text + R"(---@alias ActionResult 'Started'|'Unavailable'|'Rejected'
---@class InputState
local Input = {}
---@param button string
---@return boolean
function Input:pressed(button) end
---True on the initial press and while held.
---@param button string
---@return boolean
function Input:down(button) end

---@class BehaviorContext
local Context = {}
---@param id ActionId
---@param input? InputState|{x?:number,z?:number,speed?:number,stopDistance?:number}|{name:string,enabled:boolean}
---@return ActionResult
---@return integer? handle
function Context:request(id, input) end
---Notify this Agent, the scene, the current target or all Agents in the scene.
---@param name string
---@param target? 'Self'|'Scene'|'Target'|'Broadcast'
function Context:emit(name, target) end
---@param handle integer
---@return 'Running'|'Suspended'|'Completed'|'Cancelled'|'Failed'|'Unknown' status
---@return number elapsed
---@return string reason
function Context:status(handle) end
---@param handle integer
---@return boolean
function Context:cancel(handle) end
---@return number
function Context:elapsed() end
---@param key string
---@return number
function Context:param(key) end
---@param key string
---@return integer?
function Context:getInt(key) end
---@param key string
---@param value integer
function Context:setInt(key, value) end
---@param key string
---@return number? # healthRatio is nil without HP
function Context:trait(key) end
---@return number? distanceXZ
function Context:distance() end
---@return number? targetDistanceFromHomeXZ
function Context:targetHomeDistance() end
---@param x? number
---@param z? number
---@return number distanceFromHomeOffset
function Context:offsetDistance(x, z) end
---@return boolean
function Context:hasTarget() end
---@return boolean
function Context:canSee() end
---@return ActionId[]
function Context:actions() end
---@param id ActionId
---@return {description:string,requiresInput:boolean,ongoing:boolean,channels:string[],priority:integer}?
function Context:describe(id) end

---@class StateBehavior
---@field onEnter? fun(self:table,ctx:BehaviorContext)
---@field onExit? fun(self:table,ctx:BehaviorContext)
---@field onSuspend? fun(self:table,ctx:BehaviorContext)
---@field onResume? fun(self:table,ctx:BehaviorContext)
---@field onInput? fun(self:table,ctx:BehaviorContext,input:InputState)
---@field onTick? fun(self:table,ctx:BehaviorContext,dt:number)
)";
}
} // namespace toy::kit::runtime
