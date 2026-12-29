#include "TestSupport.h"
#include "ToyLib.h"
#include "Physics/SphereQueries.h"

namespace tests {
namespace {
using namespace toy;

ColliderComponent* Box(Actor& actor, uint32_t flags, float x)
{
    actor.SetPosition(Vector3(x, 0, 0));
    auto* c = actor.CreateComponent<ColliderComponent>();
    c->SetFlags(flags);
    auto* bounds = c->GetBoundingVolume();
    bounds->ComputeBoundingVolume(Vector3(-1,-1,-1), Vector3(1,1,1));
    actor.ComputeWorldTransform();
    return c;
}

void MovingBox()
{
    Application app;
    Actor owner(&app), target(&app);
    auto* body = Box(owner, C_BODY, 0);
    auto* weapon = Box(owner, C_HITBOX, 0);
    auto* hurt = Box(target, C_HURTBOX, 6);
    CollisionRules rules;
    rules.Add(C_HITBOX, C_HURTBOX, Response::Overlap);
    auto& world = *app.GetPhysWorld();
    world.SetCollisionRules(rules);
    Matrix4 pose = Matrix4::Identity;
    bool available = true;
    weapon->SetBoxWorldProvider([&](Matrix4& out)
    {
        out = pose;
        return available;
    });
    world.Step();
    CHECK(hurt->Contacts().empty());
    pose = Matrix4::CreateScale(2, 1, 1) * Matrix4::CreateRotationZ(Math::PiOver2)
         * Matrix4::CreateTranslation(Vector3(6, 0, 0));
    world.Step();
    CHECK(hurt->Contacts().size() == 1 && hurt->Contacts().front().Resolve() == weapon);
    CHECK(body->Contacts().empty() && body->GetCenterPosition() == Vector3::Zero);
    CHECK((weapon->GetBoundingVolume()->GetWorldAABB().max - Vector3(7, 2, 1)).LengthSq() < 1.e-6f);
    available = false;
    world.Step();
    CHECK(hurt->Contacts().empty() && !weapon->GetEnabled());
    available = true;
    world.Step();
    CHECK(hurt->Contacts().size() == 1);
    weapon->SetBoxWorldProvider({});
    world.Step();
    CHECK(hurt->Contacts().empty() && weapon->GetCenterPosition() == Vector3::Zero);
}

void WallSlide()
{
    // 継ぎ目の浅い斜面は、主壁の押し戻しだけで離れる。接線方向に押してはいけない。
    for (bool reverse : {false, true})
    {
        Application app;
        auto& world = *app.GetPhysWorld();
        world.SetCollisionRules(CollisionRules::Defaults());
        Actor player(&app), wall(&app), seam(&app);
        Box(player, C_PLAYER_TEAM | C_BODY, 0);
        Box(reverse ? wall : seam, C_WALL, 0);
        Box(reverse ? seam : wall, C_WALL, 0);
        wall.SetPosition(Vector3(2, 0, 0));
        const auto rotation = Quaternion(Vector3::UnitY, -Math::Pi / 6.f);
        seam.SetRotation(rotation);
        seam.SetPosition(Vector3::Transform(Vector3::UnitX, rotation) * 2.48f);
        wall.ComputeWorldTransform();
        seam.ComputeWorldTransform();
        player.SetPosition(Vector3(.2f, 0, .05f));
        world.ResolveAfterMovement();
        CHECK(std::abs(player.GetPosition().x) < .001f);
        CHECK(std::abs(player.GetPosition().z - .05f) < .001f);

        // 両面に接する原点から斜めに押した場合も、原点を越えて跳ね返さない。
        const auto normal = Vector3::Transform(Vector3::UnitX, rotation);
        seam.SetPosition(normal * (1.f + normal.x + normal.z));
        seam.ComputeWorldTransform();
        player.SetPosition(Vector3::Zero);
        for (int frame = 0; frame < 60; ++frame)
        {
            player.SetPosition(player.GetPosition() + Vector3(.2f, 0, .05f));
            world.ResolveAfterMovement();
            CHECK(player.GetPosition().LengthSq() < 1.e-6f);
        }
    }
}

void WallStability()
{
    for (int hz : {20, 60, 120})
    {
        Application app;
        auto& world = *app.GetPhysWorld();
        world.SetCollisionRules(CollisionRules::Defaults());
        Actor agent(&app), side(&app), front(&app);
        auto* body = Box(agent, C_ENEMY_TEAM | C_BODY, 0);
        auto* move = agent.CreateComponent<AgentMoveComponent>();
        Box(side, C_WALL, 2);
        Box(front, C_WALL, 0);
        front.SetPosition(Vector3(0, 0, 2));
        front.ComputeWorldTransform();
        // AI の移動から描画用の更新を挟まず、角に毎フレーム進み続ける。
        for (int frame = 0; frame < hz; ++frame)
        {
            move->Move(Vector3(2, 0, 2), 1.f / hz);
            world.Step();
            const auto pos = agent.GetPosition();
            CHECK(std::abs(pos.x) < .001f && std::abs(pos.z) < .001f);
            CHECK((body->GetCenterPosition() - pos).LengthSq() < 1.e-8f);
            agent.ComputeWorldTransform();
        }
        // 一方の壁に沿って離れる移動は残す。
        move->MoveBy(Vector3(.1f, 0, -.5f));
        world.Step();
        CHECK(std::abs(agent.GetPosition().x) < .001f);
        CHECK(std::abs(agent.GetPosition().z + .5f) < .001f);
    }
}

void Contacts()
{
    Application app;
    auto& world = *app.GetPhysWorld();
    Actor player(&app), obstacle(&app);
    auto* body = Box(player, C_PLAYER_TEAM, 0);
    auto* wall = Box(obstacle, C_WALL, 1.5f);
    CHECK(world.GetColliderCount() == 2);
    PhysWorld unrelated;
    unrelated.AddCollider(wall);
    CHECK(unrelated.GetColliderCount() == 0);
    CollisionRules custom;
    custom.Add(C_PLAYER_TEAM | C_BODY, C_WALL, Response::Overlap);
    world.SetCollisionRules(custom);
    world.Step();
    CHECK(body->Contacts().empty());
    body->AddFlag(C_BODY);
    world.Step();
    CHECK(body->Contacts().size() == 1 && player.GetPosition() == Vector3::Zero);
    world.SetCollisionRules(CollisionRules::Defaults());
    wall->SetIsTrigger(true);
    world.Step();
    CHECK(body->Contacts().size() == 1);
    CHECK(player.GetPosition() == Vector3::Zero);
    wall->SetEnabled(false);
    world.Step();
    CHECK(body->Contacts().empty());
    wall->SetEnabled(true);
    wall->SetIsTrigger(false);
    world.BeginFrame();
    world.Step();
    CHECK(player.GetPosition().x < -0.49f);
    CHECK(world.Stats().candidates == 1 && world.Stats().narrowTests == 1);
    CHECK(world.Stats().contacts == 1 && world.Stats().pushbacks == 1);
    const auto snapshot = world.InspectColliders();
    CHECK(snapshot.size() == 2 && snapshot[0].contacts.size() == 1);
    CHECK(snapshot[0].contacts.front() == snapshot[1].id);
    auto contact = body->Contacts().front();
    CHECK(contact.Resolve() == wall);
    obstacle.RemoveComponent(wall);
    CHECK(!contact.Resolve());
    CHECK(world.InspectColliders()[0].contacts.empty());
    world.BeginFrame();
    CHECK(world.Stats().contacts == 0 && world.Stats().pushbacks == 0);
    auto* replacement = Box(obstacle, C_WALL, 1);
    auto handle = replacement->GetHandle();
    CHECK(!contact.Resolve() && handle.Resolve() == replacement);
    obstacle.DestroyActor();
    CHECK(!handle.Resolve());
    obstacle.RemoveComponent(replacement);
    CHECK(world.GetColliderCount() == 1);
}

void GroundCandidates()
{
    Application app;
    auto& world = *app.GetPhysWorld();
    Actor player(&app), first(&app), second(&app);
    auto* foot = Box(player, C_BODY, 0);
    auto* a = Box(first, C_WALL, 0);
    auto* b = Box(second, C_GROUND, 0);
    auto check = [&](ColliderComponent* expected, ColliderComponent* ray) {
        GroundHit hit;
        CHECK(world.Ground().SampleFoot(foot, {.allOf = C_GROUND}, hit) == (expected != nullptr));
        CHECK(hit.collider.Resolve() == expected);
        CHECK(world.Ground().RayDown(Vector3(0,3,0), 4, {.allOf = C_GROUND}, hit) == (ray != nullptr));
        CHECK(hit.collider.Resolve() == ray);
    };
    check(b, b);
    a->AddFlag(C_GROUND);
    check(a, b); // At equal height SampleFoot keeps the first and RayDown the last.
    a->SetEnabled(false);
    check(b, b);
    a->SetEnabled(true);
    check(a, b);
    first.SetPosition(Vector3(24, 0, -8));
    first.ComputeWorldTransform();
    check(b, b);
    first.SetPosition(Vector3::Zero);
    first.ComputeWorldTransform();
    check(a, b);
    // The global bucket and local cells must also preserve equal-height ties.
    first.SetScale(50);
    first.SetPosition(Vector3(0, -49, 0));
    first.ComputeWorldTransform();
    check(a, b);
    first.SetScale(1);
    first.SetPosition(Vector3::Zero);
    first.ComputeWorldTransform();
    a->RemoveFlag(C_GROUND);
    check(b, b);
    b->SetFlags(C_WALL);
    check(nullptr, nullptr);
    a->SetFlags(C_GROUND);
    check(a, a);
    world.RemoveCollider(a);
    check(nullptr, nullptr);
    world.AddCollider(a);
    check(a, a);
}

void TerrainCellBoundaries()
{
    TerrainCollision terrain;
    // 50 単位間隔のセルをまたぐ下段と、原点のセル角から始まる上段。
    const Polygon a{Vector3(-100, -2, -100), Vector3(-100, -2, 100), Vector3(100, -2, -100)};
    const Polygon b{Vector3(100, -2, 100), Vector3(100, -2, -100), Vector3(-100, -2, 100)};
    const Polygon slope{Vector3(0, 3, 0), Vector3(0, 3, 1), Vector3(1, 4, 0)};
    terrain.SetPolygons({a, b, slope});
    Vector3 point;
    CHECK(terrain.CastSegment(Vector3(.25f, 6, .25f), Vector3(.25f, -4, .25f), point));
    CHECK(std::abs(point.y - 3.25f) < .001f);
    CHECK(!terrain.CastSegment(Vector3(-10, 1, .25f), Vector3(10, 1, .25f), point));
    CHECK(!terrain.CastSegment(Vector3::Zero, Vector3::Zero, point));
    CHECK(terrain.CastSegment(Vector3(-10, 3.25f, .25f), Vector3(10, 3.25f, .25f), point));
    CHECK(std::abs(point.x - .25f) < .001f);
    CHECK(terrain.Columns() == 4 && terrain.Rows() == 4);
    GroundHit hit;
    for (float x : {-100.f, -50.f, 0.f, 50.f, 100.f})
    {
        for (float z : {-100.f, -50.f, 0.f, 50.f, 100.f})
        {
            CHECK(terrain.Below(Vector3(x, 0, z), 0, hit) && hit.y == -2);
        }
    }
    // 辺の外積の許容範囲内。負側の隣接セルと斜めのセルからも拾える。
    for (float x : {-.00005f, 0.f, .00005f})
    {
        for (float z : {-.00005f, 0.f, .00005f})
        {
            CHECK(terrain.HighestAt(Vector3(x, 0, z), hit));
            CHECK(std::abs(hit.y - (3 + x)) < .000001f && hit.normal.y > .7f);
            CHECK(terrain.Below(Vector3(x, 0, z), 2, hit) && hit.y == -2);
            CHECK(!terrain.Below(Vector3(x, 0, z), -3, hit) && !hit.hit);
        }
    }
    CHECK(terrain.HighestAt(Vector3(-.001f, 0, 0), hit) && hit.y == -2);
    CHECK(!terrain.HighestAt(Vector3(100.1f, 0, 0), hit));
    CHECK(!terrain.HighestAt(Vector3(0, 0, -100.1f), hit));

    // 短い辺では同じ外積の許容値がより長い距離に対応する。頂点順は逆。
    const Polygon thin{Vector3(-.002f, 5, 0), Vector3(-.002f, 5, .01f), Vector3(-1, 5, 0)};
    terrain.SetPolygons({a, b, thin});
    CHECK(terrain.HighestAt(Vector3(.002f, 0, .005f), hit) && hit.y == 5);
    CHECK(terrain.HighestAt(Vector3(.02f, 0, .005f), hit) && hit.y == -2);
    terrain.SetPolygons({});
    CHECK(!terrain.HighestAt(Vector3::Zero, hit));
}

void GroundGrid()
{
    Application app;
    auto& ground = app.GetPhysWorld()->Ground();
    auto check = [&](float x, float z, ColliderComponent* expected) {
        GroundHit hit;
        const Vector3 origin(x, 100, z);
        CHECK(ground.HighestAt(origin, hit) == (expected != nullptr));
        CHECK(hit.collider.Resolve() == expected);
        CHECK(ground.RayDown(origin, 200, {}, hit) == (expected != nullptr));
        CHECK(hit.collider.Resolve() == expected);
        CHECK(ground.SweepDown(100, -100, x, z, {}, hit, nullptr) == (expected != nullptr));
        CHECK(hit.collider.Resolve() == expected);
    };
    {
        Actor floor(&app);
        auto* c = Box(floor, C_GROUND, -1.005f);
        check(0, 0, c); // Edge tolerance crosses the zero cell boundary.
        check(.02f, 0, nullptr);
        c->SetEnabled(false);
        floor.SetPosition(Vector3(-12, 0, -16));
        floor.ComputeWorldTransform();
        c->SetEnabled(true);
        check(0, 0, nullptr);
        check(-12, -16, c);
        floor.SetScale(50);
        floor.ComputeWorldTransform();
        check(32, 25, c);
        floor.SetScale(1);
        floor.SetPosition(Vector3(2.8f, 0, 0));
        floor.SetRotation(Quaternion::FromEulerDegrees(Vector3(0, 45, 0)));
        floor.ComputeWorldTransform();
        check(32, 25, nullptr);
        check(4.1f, 0, c);
        floor.SetRotation(Quaternion::FromEulerDegrees(Vector3(0, 0, 40)));
        floor.ComputeWorldTransform();
        const auto box = c->GetBoundingVolume()->GetOBB();
        // The accepted XZ projection extends past the tilted box's top edge.
        const float shift = box->axisY.x;
        floor.SetPosition(Vector3(2.8f - shift, 0, 0));
        floor.ComputeWorldTransform();
        check(4.05f, 0, c);
    }
    check(4.05f, 0, nullptr);
}

void AltitudeControl(int hz)
{
    Application app;
    Actor actor(&app);
    Box(actor, C_FOOT, 0);
    auto* gravity = actor.CreateComponent<GravityComponent>();
    auto& terrain = app.GetPhysWorld()->Terrain();
    terrain.SetPolygons({{Vector3(-5, 0, -5), Vector3(0, 0, 5), Vector3(5, 0, -5)}});
    actor.SetPosition(Vector3(0, 1, 0));
    actor.ComputeWorldTransform();
    const auto advance = [&]
    {
        for (int i = 0; i < hz; ++i)
        {
            gravity->OnUpdate(1.f / hz);
        }
    };
    advance();
    for (int n = 0; n < 3; ++n)
    {
        CHECK(gravity->IsGrounded());
        CHECK(gravity->BeginAltitudeControl(2.5f, 5, 5));
        gravity->Jump();
        CHECK(!gravity->IsGrounded() && gravity->GetVelocityY() == 0);
        advance();
        CHECK(gravity->AtAltitude());
        CHECK(std::abs(actor.GetPosition().y - 3.5f) < .001f);
        CHECK(GravityComponent::LimitTerrainMove(actor, Vector3(10, 3.5f, 0)).x < 5);
        gravity->BeginLanding();
        advance();
        CHECK(!gravity->IsAltitudeControlled() && gravity->IsGrounded());
    }
    // 橋の上面を地表として拾わず、下面に触れたら着地へ移る。
    Actor bridge(&app);
    auto* ceiling = Box(bridge, C_CEILING | C_GROUND, 0);
    bridge.SetPosition(Vector3(0, 4, 0));
    bridge.ComputeWorldTransform();
    CHECK(gravity->BeginAltitudeControl(2.5f, 5, 5));
    for (int frame = 0; frame < hz; ++frame)
    {
        gravity->OnUpdate(1.f / hz);
        CHECK(actor.GetPosition().y < 2.01f);
    }
    CHECK(gravity->IsGrounded());
    ceiling->SetEnabled(false);
    CHECK(gravity->BeginAltitudeControl(2, 5, 5));
    advance();
    // 45度の坂を往復し、目標高度への追従は速度上限を守る。
    terrain.SetPolygons({{Vector3(-5, -5, -5), Vector3(0, 0, 5), Vector3(5, 5, -5)}});
    for (float x : {1.f, 0.f})
    {
        const float before = actor.GetPosition().y;
        actor.SetPosition(GravityComponent::LimitTerrainMove(actor, Vector3(x, before, 0)));
        actor.ComputeWorldTransform();
        gravity->OnUpdate(1.f / hz);
        CHECK(std::abs(actor.GetPosition().y - before) <= 5.f / hz + .001f);
        advance();
        CHECK(gravity->AtAltitude() && std::abs(actor.GetPosition().y - 3.f - x) < .001f);
    }
    terrain.SetPolygons({});
    advance();
    CHECK(!gravity->IsAltitudeControlled() && actor.GetPosition().y < 0);
}

void OverlappingGround(int hz)
{
    Application app;
    Actor actor(&app), other(&app);
    Box(actor, C_FOOT | C_BODY, 0);
    auto* gravity = actor.CreateComponent<GravityComponent>();
    auto& terrain = app.GetPhysWorld()->Terrain();
    terrain.SetPolygons({{Vector3(-10, 0, -10), Vector3(0, 0, 10), Vector3(10, 0, -10)}});
    // 体が重なった瞬間に、登れない高さの頭頂が直下の地形を隠してはならない。
    Box(other, C_GROUND | C_BODY | C_FOOT, 0);
    other.SetPosition(Vector3(0, .5f, 0));
    other.ComputeWorldTransform();
    actor.SetPosition(Vector3(0, 1, 0));
    actor.ComputeWorldTransform();
    for (int i = 0; i < hz; ++i)
    {
        gravity->OnUpdate(1.f / hz);
        CHECK(actor.GetPosition().y >= 1.f);
        CHECK(gravity->IsGrounded());
    }
    // 移動直後の最初の判定でも、上層ではなく移動先の足元を使う。
    terrain.SetPolygons({
        {Vector3(-10, 0, -10), Vector3(0, 0, 10), Vector3(10, 0, -10)},
        {Vector3(1, .2f, -3), Vector3(3, .2f, 3), Vector3(5, .2f, -3)},
        {Vector3(1, 1.8f, -3), Vector3(3, 1.8f, 3), Vector3(5, 1.8f, -3)}
    });
    actor.SetPosition(Vector3(3, 1, 0));
    actor.ComputeWorldTransform();
    gravity->OnUpdate(1.f / 120.f);
    CHECK(gravity->IsGrounded() && std::abs(gravity->GetGroundY() - .2f) < .01f);

    // 上から降りた場合は、従来どおり上面に着地できる。
    actor.SetPosition(Vector3(0, 4, 0));
    actor.ComputeWorldTransform();
    for (int i = 0; i < hz; ++i)
    {
        gravity->OnUpdate(1.f / hz);
    }
    CHECK(gravity->IsGrounded() && std::abs(actor.GetPosition().y - 2.5f) < .01f);
}

void SteepPush(int hz)
{
    Application app;
    Actor actor(&app), ally(&app);
    Box(actor, C_PLAYER_TEAM | C_FOOT, 0);
    Box(ally, C_WALL, -.75f);
    actor.SetPosition(Vector3(0, 1, 0));
    ally.SetPosition(Vector3(-.75f, 1, 0));
    actor.ComputeWorldTransform();
    ally.ComputeWorldTransform();
    auto* gravity = actor.CreateComponent<GravityComponent>();
    auto& world = *app.GetPhysWorld();
    world.SetCollisionRules(CollisionRules::Defaults());
    // 斜面の下端で味方と重なり、上り方向に押し出される。
    world.Terrain().SetPolygons({
        {Vector3(-5, 0, -5), Vector3(-5, 0, 5), Vector3(.3f, 0, -5)},
        {Vector3(.3f, 0, 5), Vector3(.3f, 0, -5), Vector3(-5, 0, 5)},
        {Vector3(.3f, 0, -5), Vector3(.3f, 0, 5), Vector3(5, 9.4f, -5)},
        {Vector3(5, 9.4f, 5), Vector3(5, 9.4f, -5), Vector3(.3f, 0, 5)}
    });
    gravity->OnUpdate(1.f / hz);
    for (int i = 0; i < hz; ++i)
    {
        world.Step();
        world.ResolveAfterMovement();
        gravity->OnUpdate(1.f / hz);
    }
    CHECK(actor.GetPosition().y >= .99f);
    CHECK(actor.GetPosition().x > 0.f && actor.GetPosition().x <= .301f);
}

void SteepOverhang(int hz)
{
    Application app;
    Actor actor(&app), floor(&app);
    Box(actor, C_FOOT, 0);
    Box(floor, C_GROUND, 0);
    floor.SetPosition(Vector3(0, -1, 0));
    floor.ComputeWorldTransform();
    actor.SetPosition(Vector3(0, 1, 0));
    actor.ComputeWorldTransform();
    auto* gravity = actor.CreateComponent<GravityComponent>();
    // 急斜面が中心と前後の支持点を隠しても、下の床に留まる。
    app.GetPhysWorld()->Terrain().SetPolygons({
        {Vector3(-.2f, 1, -4), Vector3(-.2f, 1, 4), Vector3(.2f, 1.8f, -4)},
        {Vector3(.2f, 1.8f, 4), Vector3(.2f, 1.8f, -4), Vector3(-.2f, 1, 4)}
    });
    for (int i = 0; i < hz; ++i)
    {
        gravity->OnUpdate(1.f / hz);
        CHECK(gravity->IsGrounded());
        CHECK(std::abs(actor.GetPosition().y - 1.f) < .01f);
    }
}

void TerrainSlopeMotion()
{
    Application app;
    auto& world = *app.GetPhysWorld();
    Actor actor(&app);
    Box(actor, C_FOOT, 0);
    auto* gravity = actor.CreateComponent<GravityComponent>();
    auto* move = actor.CreateComponent<AgentMoveComponent>();
    const auto place = [&](float x, float bottom)
    {
        actor.SetPosition(Vector3(x, bottom + 1.f, 0));
        actor.ComputeWorldTransform();
    };
    const auto slope = [&](float rise)
    {
        world.Terrain().SetPolygons({
            {Vector3(0, 0, -5), Vector3(0, 0, 5), Vector3(5, rise, -5)},
            {Vector3(5, rise, 5), Vector3(5, rise, -5), Vector3(0, 0, 5)}
        });
    };
    // 45度は登れるが、急斜面は着地点が向こう側でも通り抜けない。
    slope(5.f);
    place(1.f, 1.f);
    move->MoveBy(Vector3(.25f, 0, 0));
    CHECK(actor.GetPosition().x > 1.24f);
    slope(10.f);
    place(-.2f, 0);
    move->MoveBy(Vector3(6.f, 0, 0));
    CHECK(actor.GetPosition().x <= .001f);
    place(1.f, 2.f);
    move->MoveBy(Vector3(-.25f, 0, 0));
    CHECK(actor.GetPosition().x < .76f);
    place(1.f, 4.f);
    move->MoveBy(Vector3(.25f, 0, 0));
    CHECK(actor.GetPosition().x > 1.24f);
    // 上から落ちた場合は斜面に着地せず、地表より下に落ちない。
    place(2.f, 4.5f);
    for (int i = 0; i < 30; ++i)
    {
        gravity->OnUpdate(1.f / 60.f);
        const auto pos = actor.GetPosition();
        CHECK(pos.y - 1.f >= 2.f * pos.x - .002f);
        CHECK(!gravity->IsGrounded());
    }
    CHECK(actor.GetPosition().x < 1.9f);

    // 中央しか支えられない尾根は貫通を防ぐが、ジャンプの足場にはしない。
    world.Terrain().SetPolygons({{Vector3(-.2f, 0, -.2f), Vector3(.2f, 0, -.2f), Vector3(0, 0, .2f)}});
    place(0, .1f);
    for (int i = 0; i < 30; ++i)
    {
        gravity->OnUpdate(1.f / 60.f);
    }
    CHECK(actor.GetPosition().y >= 1.f);
    CHECK(!gravity->IsGrounded());
    gravity->Jump();
    CHECK(gravity->GetVelocityY() <= 0.f);
}

void FootSupport()
{
    Application app;
    auto& ground = app.GetPhysWorld()->Ground();
    Actor player(&app), left(&app), right(&app), front(&app), center(&app);
    auto* foot = Box(player, C_FOOT | C_GROUND, 0);
    auto pad = [](Actor& actor, const Vector3& pos) {
        auto* c = Box(actor, C_GROUND, 0);
        actor.SetScale(.2f);
        actor.SetPosition(pos);
        actor.ComputeWorldTransform();
        return c;
    };
    GroundHit hit;
    const auto sample = [&] { return ground.SampleFoot(foot, {.allOf = C_GROUND}, hit); };
    pad(left, Vector3(-1, -.4f, 0));
    auto* middle = pad(right, Vector3(1, 0, 0));
    CHECK(!sample()); // Only two supports, and the foot cannot support itself.
    pad(front, Vector3(0, .4f, 1));
    CHECK(sample() && hit.collider.Resolve() == middle);
    auto* base = pad(center, Vector3(0, -.6f, 0));
    CHECK(sample() && hit.collider.Resolve() == base);
    center.SetPosition(Vector3(5, 0, 0));
    center.ComputeWorldTransform();
    CHECK(sample() && hit.collider.Resolve() == middle);

    Polygon floor;
    floor.a = Vector3(-4, .9f, -4);
    floor.b = Vector3(0, .9f, 4);
    floor.c = Vector3(4, .9f, -4);
    app.GetPhysWorld()->Terrain().SetPolygons({floor});
    CHECK(sample() && hit.source == GroundSource::Terrain && std::abs(hit.y - .9f) < .001f);
}

void Queries()
{
    Application app;
    auto& world = *app.GetPhysWorld();
    Actor obstacle(&app);
    Box(obstacle, C_WALL, 4);
    RaycastHit hit;
    CHECK(world.Queries().Raycast(Vector3::Zero, Vector3::UnitX, 10, {.anyOf = C_WALL}, hit));
    CHECK(hit.collider.Resolve()->GetOwner() == &obstacle);
    CHECK(world.Queries().OverlapSphere(Vector3::Zero, 3, {.allOf = C_WALL}).size() == 1);
    CHECK(world.Queries().OverlapSphere(Vector3::Zero, 2.9f).empty());
    CHECK(world.Queries().OverlapSphere(Vector3::Zero, 4, {.noneOf = C_WALL}).empty());
    CHECK(!world.Queries().Raycast(Vector3::Zero, Vector3::UnitX, 1, {.anyOf = C_WALL}, hit));
    CHECK(physics::SpheresOverlap(Vector3::Zero, 1, Vector3::UnitX, 1));
    CHECK(!physics::SpheresOverlap(Vector3::Zero, 1, Vector3(3,0,0), 1));

    Polygon floor;
    floor.a = Vector3(-4,0,-4);
    floor.b = Vector3(0,0,4);
    floor.c = Vector3(4,0,-4);
    world.Terrain().SetPolygons({floor});
    GroundHit ground;
    CHECK(world.Terrain().HighestAt(Vector3(0,2,0), ground));
    CHECK(ground.source == GroundSource::Terrain && ground.y == 0);
    CHECK(!world.Terrain().HighestAt(Vector3(9,2,9), ground));
    floor.b.y = 2;
    world.Terrain().SetPolygons({floor});
    CHECK(world.Ground().RayDown(Vector3(0,3,0), 4, {.allOf = C_GROUND}, ground));
    CHECK(std::abs(ground.y - 1.f) < 0.001f);
    CHECK(world.Stats().rays == 2 && world.Stats().spheres == 3 && world.Stats().ground == 1);
    CHECK(ground.normal.y > 0.9f && ground.normal.y < 1.f);
}
} // namespace

void RunPhysicsTests()
{
    MovingBox();
    WallSlide();
    WallStability();
    Contacts();
    GroundCandidates();
    TerrainCellBoundaries();
    GroundGrid();
    FootSupport();
    AltitudeControl(20);
    AltitudeControl(60);
    TerrainSlopeMotion();
    OverlappingGround(20);
    OverlappingGround(60);
    SteepPush(20);
    SteepPush(60);
    SteepOverhang(20);
    SteepOverhang(60);
    Queries();
}
} // namespace tests
