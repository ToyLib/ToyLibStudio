#include "KitCharacter/CharacterFactory.h"
#include "KitGameplay/TargetSelector.h"
#include <optional>
#include <type_traits>
#include "KitCharacter/Character.h"
#include "TestSupport.h"
#include "TestBody.h"
#include "KitCharacter/Combat/LockOnController.h"

namespace tests {
namespace {
using namespace toy::kit;

using Direction = LockOnController::Direction;
using Mode = LockOnController::Mode;
static_assert(std::is_same_v<decltype(std::declval<Character&>().GetLockOnController()), const LockOnController*>);

std::optional<bool> Selection(const LockOnController& lock, const Prefab& target)
{
    std::optional<bool> result;
    lock.VisitCandidates([&](Prefab& body, bool locked)
    {
        if (&body == &target)
        {
            result = locked;
        }
    });
    return result;
}

float ProjectX(const toy::ColliderComponent& col)
{
    return col.GetBoundingVolume()->GetOBB()->pos.x;
}

void LockSelection()
{
    toy::Application app;
    Body eye(app), right(app), left(app), middle(app);
    eye.SetupSensor(90, 20, character::EnemyBodyFilter(), false, 4);
    auto* r = right.AddTarget(2, 3);
    auto* l = left.AddTarget(-2, 1);
    auto* m = middle.AddTarget(1, 2);
    middle.AddCollider(1.5f, toy::C_ENEMY_TEAM | toy::C_BODY);
    eye.Scan();

    CharacterCreateInfo desc;
    LockOnController lock(eye, desc, ProjectX);
    const auto& observer = lock;
    std::optional<bool> selected;
    auto subscription = observer.SubscribeSelectionChanged([&](const LockOnController& state)
    {
        selected = Selection(state, middle);
    });
    CHECK(!lock.TryLock(true));
    CHECK(lock.TryLock(false) && lock.LockedCollider() == m);
    CHECK(selected == true);
    subscription.reset();
    lock.Select(Direction::Right, true);
    CHECK(lock.LockedCollider() == m);
    lock.Select(Direction::Right, false);
    CHECK(lock.LockedCollider() == r && Selection(lock, middle) == false && Selection(lock, right) == true);
    lock.Select(Direction::Right, false);
    CHECK(lock.LockedCollider() == r);
    lock.Select(Direction::Left, false);
    CHECK(lock.LockedCollider() == m);
    lock.Release();
    CHECK(lock.GetMode() == Mode::Free && !lock.LockedCollider());
    CHECK(Selection(lock, middle) == false);
    CHECK(selected == true);

    desc.preferNearestLockOnTarget = true;
    LockOnController nearest(eye, desc, ProjectX);
    CHECK(nearest.TryLock(false) && nearest.LockedCollider() == l);
    nearest.Select(Direction::Left, false);
    CHECK(nearest.LockedCollider() == l);
}

void LockSwitchDistance()
{
    for (auto direction : {Direction::Left, Direction::Right})
    {
        toy::Application app;
        Body eye(app), current(app), far(app), edge(app);
        eye.SetupSensor(90, 40, character::EnemyBodyFilter(), false, 4);
        const float side = direction == Direction::Left ? -1.f : 1.f;
        auto* nearTarget = current.AddTarget(0, 3);
        far.AddTarget(side, 38);
        CharacterCreateInfo desc;
        desc.lockBreakDist = 35;
        LockOnController lock(eye, desc, ProjectX);
        eye.Scan();
        CHECK(eye.CanSee(far));
        CHECK(lock.TryLock(false) && lock.LockedCollider() == nearTarget);
        lock.Select(direction, false);
        CHECK(lock.LockedCollider() == nearTarget);
        lock.Update(.016f, false, true);
        CHECK(lock.LockedCollider() == nearTarget);

        // 画面上で隣にいる範囲外の敵を飛ばし、限界距離ちょうどの敵を選べる。
        auto* atLimit = edge.AddTarget(side * 2, 35);
        eye.Scan();
        lock.Select(direction, false);
        CHECK(lock.LockedCollider() == atLimit);
        lock.Update(.016f, false, true);
        CHECK(lock.LockedCollider() == atLimit);
    }
}

void LockGraceAndDistance()
{
    toy::Application app;
    Body eye(app), enemy(app);
    eye.SetupSensor(90, 20, character::EnemyBodyFilter(), false, 4);
    auto* col = enemy.AddTarget(1, 3);
    CharacterCreateInfo desc;
    desc.lockLostGraceSec = 0.5f;
    desc.lockBreakDist = 5;
    bool onScreen = false;
    LockOnController lock(eye, desc, [&](const toy::ColliderComponent& c) -> std::optional<float> {
        if (!onScreen)
        {
            return {};
        }
        return ProjectX(c);
    });
    eye.Scan();
    CHECK(eye.CanSee(enemy) && !lock.TryLock(false));
    onScreen = true;
    CHECK(lock.TryLock(false));
    onScreen = false;
    lock.Update(0.4f, false, true);
    CHECK(lock.LockedCollider() == col && Selection(lock, enemy) == std::nullopt);
    onScreen = true;
    lock.Update(0, false, true);
    auto box = col->GetBoundingVolume()->GetOBB();
    box->pos.x = 8;
    eye.Scan();
    lock.Update(0.4f, false, true);
    lock.Update(1, true, false);
    CHECK(lock.LockedCollider() == col);
    box->pos.x = 1;
    eye.Scan();
    lock.Update(0, false, true);
    CHECK(Selection(lock, enemy) == true);
    box->pos.x = 8;
    eye.Scan();
    lock.Update(0.4f, false, true);
    CHECK(lock.LockedCollider() == col);
    lock.Update(0.2f, false, true);
    CHECK(lock.GetMode() == Mode::Free && Selection(lock, enemy) == std::nullopt);
    box->pos.x = 1;
    eye.Scan();
    CHECK(lock.TryLock(false));
    int notifications{};
    auto subscription = lock.SubscribeSelectionChanged([&](const LockOnController& state)
    {
        ++notifications;
        CHECK(state.GetMode() == Mode::Free && !state.LockedCollider());
    });
    enemy.SetPosition(Vector3(0, 0, 6));
    lock.Update(0, true, false);
    CHECK(notifications == 1);
    subscription.reset();
    CHECK(lock.GetMode() == Mode::Free && !lock.TryLock(false));
}

void SelectionNotifications()
{
    toy::Application app;
    Body eye(app), first(app), second(app);
    eye.SetupSensor(90, 20, character::EnemyBodyFilter(), false, 4);
    auto* left = first.AddTarget(-1, 2);
    auto* right = second.AddTarget(1, 3);
    eye.Scan();
    CharacterCreateInfo desc;
    desc.preferNearestLockOnTarget = true;
    desc.autoRetargetOnDefeat = true;
    int count{};
    Mode mode{};
    const toy::ColliderComponent* target{};
    std::shared_ptr<void> subscription;
    {
        LockOnController lock(eye, desc, ProjectX);
        subscription = lock.SubscribeSelectionChanged([&](const LockOnController& state)
        {
            ++count;
            mode = state.GetMode();
            target = state.LockedCollider();
        });
        CHECK(lock.TryLock(false));
        CHECK(count == 1 && mode == Mode::Locked && target == left);
        lock.Select(Direction::Right, false);
        CHECK(count == 2 && mode == Mode::Locked && target == right);
        second.defeated = true;
        lock.Update(0, true, false);
        CHECK(count == 3 && mode == Mode::Retargeting && !target);
        lock.Update(0, true, false);
        CHECK(count == 3);
        lock.Update(0, false, true);
        CHECK(count == 4 && mode == Mode::Locked && target == left);
        first.defeated = true;
        second.defeated = false;
        lock.Update(0, false, true);
        CHECK(count == 5 && mode == Mode::Locked && target == right);
        second.defeated = true;
        lock.ValidateTarget();
        CHECK(count == 6 && mode == Mode::Retargeting && !target);
        lock.Release();
        lock.Release();
        CHECK(count == 7 && mode == Mode::Free);
        lock.Reset();
        lock.Reset();
        CHECK(count == 8);
        first.defeated = false;
        CHECK(lock.TryLock(false));
        CHECK(count == 9 && target == left);
    }
    // 購読者より先に Controller を破棄するときも、最後に一度だけ解除を伝える。
    CHECK(count == 10 && mode == Mode::Free && !target);
}

void LockLifetime()
{
    toy::Application app;
    Body eye(app), other(app);
    eye.SetupSensor(90, 20, character::EnemyBodyFilter(), false, 4);
    auto* fallback = other.AddTarget(2, 3);
    std::optional<Body> slot;
    auto* first = slot.emplace(app).AddTarget(1, 1);
    CharacterCreateInfo desc;
    desc.autoRetargetOnDefeat = true;
    desc.preferNearestLockOnTarget = true;
    LockOnController lock(eye, desc, ProjectX);
    eye.Scan();
    CHECK(lock.TryLock(false) && lock.LockedCollider() == first);
    const auto launchId = Prefab::TargetId(first);
    slot.reset();
    auto* replacement = slot.emplace(app).AddTarget(1, 1);
    CHECK(launchId && Prefab::TargetId(replacement) != launchId);
    lock.Select(Direction::Right, false);
    CHECK(!lock.LockedCollider() && !lock.TryLock(false));
    eye.Scan();
    lock.Update(0, false, true);
    CHECK(lock.GetMode() == Mode::Free);
    CHECK(lock.TryLock(false) && lock.LockedCollider() == replacement);
    slot->defeated = true;
    lock.ValidateTarget();
    CHECK(lock.GetMode() == Mode::Retargeting && !lock.LockedCollider());
    CHECK(Selection(lock, *slot) == std::nullopt);
    lock.Select(Direction::Right, false);
    lock.Update(1, true, false);
    CHECK(lock.GetMode() == Mode::Retargeting);
    lock.Update(0, false, true);
    CHECK(lock.LockedCollider() == fallback);
    slot->defeated = false;
    other.Despawn();
    CHECK(Selection(lock, other) == std::nullopt);
    lock.Update(0, false, true);
    CHECK(lock.GetMode() == Mode::Free && !lock.LockedCollider());
}

void IndependentObservers()
{
    toy::Application app;
    Body player(app), ally(app), enemy(app);
    const auto flags = toy::C_ENEMY_TEAM | toy::C_BODY;
    auto* collider = enemy.AddTarget(1, 1);
    ally.SetupSensor(90, 10, character::EnemyBodyFilter(), false, 3);
    player.SetupSensor(90, 10, character::MakePlayerCreateInfo({.role = CharacterRole::Player}).visionFilter, false, 3);
    ally.Scan();
    CHECK(ally.CanSee(enemy));
    enemy.AddCollider(1, flags | toy::C_HITBOX);
    player.Scan();
    CHECK(player.GetSensorHits().size() == 1);
    LockOnController lock(player, CharacterCreateInfo{}, ProjectX);
    lock.Update(0, false, true);
    CHECK(Selection(lock, enemy) == false);
    CHECK(lock.TryLock(false));
    collider->SetEnabled(false);
    ally.Scan();
    CHECK(!ally.CanSee(enemy) && lock.GetMode() == Mode::Locked);
    CHECK(!Selection(lock, enemy).has_value());
    collider->SetEnabled(true);
    ally.Scan();
    CHECK(ally.CanSee(enemy) && Selection(lock, enemy) == true);
}

void ObserverLifetime()
{
    toy::Application app;
    Body first(app), second(app), enemy(app);
    enemy.AddTarget(1, 1);
    first.SetupSensor(90, 10, character::EnemyBodyFilter(), false, 3);
    second.SetupSensor(90, 10, character::EnemyBodyFilter(), false, 3);
    first.Scan();
    second.Scan();

    // 操作キャラ交代時、古い Controller の解除・破棄が新しいロック表示を消さない。
    std::optional<LockOnController> old;
    old.emplace(first, CharacterCreateInfo{}, ProjectX);
    CHECK(old->TryLock(false));
    {
        LockOnController current(second, CharacterCreateInfo{}, ProjectX);
        CHECK(current.TryLock(false));
        old->Release();
        old.reset();
        CHECK(Selection(current, enemy) == true);
    }

    LockOnController lock(first, CharacterCreateInfo{}, ProjectX);
    lock.Update(0, false, true);
    CHECK(Selection(lock, enemy) == false);
    first.Despawn();
    lock.Update(0, false, false);
    CHECK(Selection(lock, enemy) == std::nullopt && !lock.TryLock(false));
}
void ColliderLifetime()
{
    toy::Application app;
    Body eye(app), enemy(app);
    eye.SetupSensor(90, 10, character::EnemyBodyFilter(), false, 3);
    auto* col = enemy.AddTarget(1, 1);
    auto* world = app.GetPhysWorld();
    TargetSelector selector;
    LockOnController lock(eye, CharacterCreateInfo{}, ProjectX);
    eye.Scan();
    CHECK(eye.GetSensorHits().size() == 1);
    const auto old = eye.GetSensorHits().front();
    CHECK(world->ResolveViewHit(old) == col);
    CHECK(lock.TryLock(false));

    // 同じアドレス、同じ Actor でも、再登録した Collider は次の検知まで選ばない。
    world->RemoveCollider(col);
    CHECK(!enemy.GetBodyCollider());
    lock.Update(0, false, true);
    CHECK(!eye.HasSensorHit() && !eye.CanSee(enemy) && !lock.LockedCollider());
    world->AddCollider(col);
    CHECK(enemy.GetBodyCollider() == col);
    CHECK(!world->ResolveViewHit(old) && !selector.Select(eye).Resolve());
    CHECK(!lock.TryLock(false));
    eye.Scan();
    CHECK(eye.CanSee(enemy) && lock.TryLock(false));
    CHECK(!world->ResolveViewHit(old));

    // 入力直前に Component 自体が回収された場合も、古い検知結果を参照しない。
    enemy.GetActor()->RemoveComponent(col);
    lock.Select(Direction::Right, false);
    lock.Update(0, false, true);
    CHECK(!eye.HasSensorHit() && !eye.CanSee(enemy));
    CHECK(!selector.Select(eye).Resolve() && !lock.LockedCollider());
    CHECK(Selection(lock, enemy) == std::nullopt);
}
} // namespace

void RunLockOnTests()
{
    LockSelection();
    LockSwitchDistance();
    LockGraceAndDistance();
    SelectionNotifications();
    LockLifetime();
    IndependentObservers();
    ObserverLifetime();
    ColliderLifetime();
}
} // namespace tests
