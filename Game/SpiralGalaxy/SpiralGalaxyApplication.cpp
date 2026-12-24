#include "SpiralGalaxyApplication.h"

#include "Asset/AssetManager.h"
#include "Asset/Geometry/VertexArray.h"
#include "Camera/CameraManager.h"
#include "Camera/FixedCameraComponent.h"
#include "Input/InputSystem.h"
#include "Graphics/Mesh/UnlitMeshComponent.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "Render/IRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <random>
#include <vector>

namespace spiralgalaxy {
namespace {

constexpr int GridSide = 101;
constexpr int Count = GridSide * GridSide;
constexpr float GalaxyRadius = 30.0f;
constexpr float RingSpacing = GalaxyRadius / (GridSide / 2);
constexpr int MorphSteps = 80;
constexpr float Top = 1.569f;
constexpr float Pi = std::numbers::pi_v<float>;
constexpr float Tau = 2.0f * Pi;
const Vector3 PrimeColor{1.0f, 0.83f, 0.55f};
const Vector3 TrackingColor{0.32f, 0.93f, 1.0f};

float Ease(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

struct Star
{
    Vector3 square;
    Vector3 round;
    bool prime = false;

    bool IsDiagonalPrime() const { return prime && square.x == -square.z; }
};

struct Mesh
{
    std::vector<float> vertices;
    std::vector<unsigned> indices;

    void AddStar(const Vector3& point, float radius)
    {
        const unsigned base = static_cast<unsigned>(vertices.size() / 8);
        const Vector3 offsets[] = {
            Vector3{radius, -radius, -radius}, Vector3{-radius, -radius, -radius},
            Vector3{0.0f, -radius, radius}, Vector3{0.0f, radius, 0.0f}
        };
        for (const auto& offset : offsets)
        {
            const auto p = point + offset;
            vertices.insert(vertices.end(), {p.x, p.y, p.z, 0, 1, 0, 0, 0});
        }
        indices.insert(indices.end(), {base, base+1, base+2, base, base+2, base+3,
                                       base+2, base+1, base+3, base+1, base, base+3});
    }

    std::shared_ptr<toy::VertexArray> Upload() const
    {
        return std::make_shared<toy::VertexArray>(vertices.data(),
            static_cast<unsigned>(vertices.size() / 8), indices.data(),
            static_cast<unsigned>(indices.size()));
    }
};

} // namespace

class StarField final : public toy::VisualComponent
{
public:
    explicit StarField(toy::Actor* owner)
        : VisualComponent(owner, 100, toy::VisualLayer::Object3D)
    {
        std::array<bool, Count + 1> prime;
        prime.fill(true);
        prime[0] = prime[1] = false;
        for (int p = 2; p * p <= Count; ++p)
        {
            if (prime[p])
            {
                for (int n = p * p; n <= Count; n += p)
                {
                    prime[n] = false;
                }
            }
        }

        int x = 0, z = 0, dx = 1, dz = 0;
        int length = 1, remaining = 1, turns = 0;
        for (int n = 1; n <= Count; ++n)
        {
            const int ring = std::max(std::abs(x), std::abs(z));
            const float direction = std::atan2(static_cast<float>(z), static_cast<float>(x));
            const float phase = std::fmod(direction + Pi / 4.0f + Tau, Tau);
            // 最後の角は各周回の終端に置き、次の周回まで角度を連続させる。
            const float theta = n == 1 ? 0.0f : (ring - 1) * Tau
                + (x == ring && z == -ring ? Tau : phase);
            const float radius = theta / Tau * RingSpacing;
            const float squareRadius = std::hypot(static_cast<float>(x), static_cast<float>(z));
            mStars[n - 1] = {Vector3{RingSpacing * x, (0.29f / 1.2f) * RingSpacing * squareRadius,
                                     RingSpacing * z},
                             Vector3{radius * std::cos(direction), 0.25f * radius,
                              radius * std::sin(direction)}, prime[n]};

            x += dx;
            z += dz;
            if (--remaining == 0)
            {
                const int previousDx = dx;
                dx = -dz;
                dz = previousDx;
                if (++turns % 2 == 0)
                {
                    ++length;
                }
                remaining = length;
            }
        }

        Mesh dust;
        std::mt19937 random{613};
        std::uniform_real_distribution<float> unit{0.0f, 1.0f};
        for (int i = 0; i < 3600; ++i)
        {
            const float radius = 6.0f + 81.0f * std::sqrt(unit(random));
            const float angle = Tau * unit(random);
            const float height = -23.0f + 19.0f * unit(random);
            dust.AddStar(Vector3{radius * std::cos(angle), height, radius * std::sin(angle)},
                         0.025f + 0.085f * unit(random));
        }
        mDust = dust.Upload();

        Mesh beacon;
        beacon.AddStar(Vector3::Zero, 0.24f);
        mBeacon = beacon.Upload();

        constexpr int size = 32;
        std::array<std::uint8_t, size * size * 4> pixels{};
        for (int y = 0; y < size; ++y)
        {
            for (int x = 0; x < size; ++x)
            {
                const float u = (2.0f * x + 1.0f) / size - 1.0f;
                const float v = (2.0f * y + 1.0f) / size - 1.0f;
                const float falloff = std::max(0.0f, 1.0f - u * u - v * v);
                std::fill_n(pixels.data() + (y * size + x) * 4, 4,
                            static_cast<std::uint8_t>(255.0f * falloff * falloff * falloff));
            }
        }
        auto halo = std::make_shared<toy::Texture>();
        if (halo->CreateFromPixels(pixels.data(), size, size, true))
        {
            mHalo = halo;
        }
    }

    ~StarField() override { GetOwner()->GetApp()->GetRenderer()->WaitIdle(); }

    void SetMorph(float morph)
    {
        const int step = static_cast<int>(std::lround(morph * MorphSteps));
        if (step != mStep)
        {
            mTrailStep = std::clamp(step + (step > mStep ? -3 : 3), 0, MorphSteps);
        }
        mStep = step;
    }

    void SetTrail(float opacity) { mTrail = opacity; }

    void SelectPrime(const Vector2& point)
    {
        auto* renderer = GetOwner()->GetApp()->GetRenderer();
        const float blend = static_cast<float>(mStep) / MorphSteps;
        float nearest = 12.0f * 12.0f;
        for (int i = 0; i < Count; ++i)
        {
            if (!mStars[i].prime)
            {
                continue;
            }
            const auto screen = renderer->WorldToScreen(Position(mStars[i], blend));
            const float dx = screen.virtualScreen.x - point.x;
            const float dy = screen.virtualScreen.y - point.y;
            const float distance = dx * dx + dy * dy;
            if (screen.visible && distance < nearest)
            {
                nearest = distance;
                mSelected = i + 1;
            }
        }
    }

    int Selected() const { return mSelected; }

    void GatherRenderItems(toy::RenderQueue& queue) override
    {
        using toy::UnlitMeshComponent;
        UnlitMeshComponent::QueueMesh(queue, *this, *mDust,
            {.color = Vector3{0.22f, 0.31f, 0.52f}}, 90);
        const auto& frame = GetFrame(mStep);
        UnlitMeshComponent::QueueMesh(queue, *this, *frame.ordinary,
            {.color = Vector3{0.27f, 0.43f, 0.64f}}, 100);
        UnlitMeshComponent::QueueMesh(queue, *this, *frame.prime, {.color = PrimeColor}, 101);
        if (mTrail > 0.01f && mTrailStep != mStep)
        {
            UnlitMeshComponent::QueueMesh(queue, *this, *GetFrame(mTrailStep).prime,
                {.color = Vector3{0.38f, 0.52f, 0.85f}, .opacity = mTrail, .depthWrite = false}, 102);
        }
        UnlitMeshComponent::QueueMesh(queue, *this, *frame.diagonal,
            {.color = Vector3{0.79f, 0.91f, 1.0f}}, 103);

        auto* renderer = GetOwner()->GetApp()->GetRenderer();
        toy::RenderItem marker{};
        marker.type = toy::RenderItemType::UnlitQuad;
        marker.texture = renderer->ToHandle(GetOwner()->GetApp()->GetAssetManager()->GetWhite1x1Texture());
        marker.layer = GetLayer();
        marker.drawOrder = 104;
        marker.viewProj = renderer->GetViewProjMatrix();
        const float blend = static_cast<float>(mStep) / MorphSteps;
        const auto selected = Position(mStars[mSelected - 1], blend);
        marker.world = Matrix4::CreateTranslation(selected);
        marker.cull = toy::CullMode::None;
        marker.geometry.ptr = mBeacon.get();
        marker.indexCount = static_cast<int>(mBeacon->GetNumIndices());
        marker.payloadIndex = queue.PushUnlitQuad({true, TrackingColor, 1.0f, false});
        marker.pipeline = renderer->GetDrawPipeline(marker);
        queue.Push(marker);

        if (mHalo)
        {
            const auto& view = renderer->GetInvViewMatrix();
            const auto facing = Matrix4::CreateFromAxes(view.GetXAxis(), view.GetYAxis(), view.GetZAxis());
            auto glow = marker;
            glow.texture = renderer->ToHandle(mHalo);
            glow.geometry = renderer->GetSurfaceQuadHandle();
            glow.indexCount = 6;
            glow.blend = toy::BlendMode::Additive;
            glow.depthWrite = false;
            glow.drawOrder = 105;
            glow.pipeline = renderer->GetDrawPipeline(glow);
            for (int n = 1; n <= Count; ++n)
            {
                const auto& star = mStars[n - 1];
                const bool tracked = n == mSelected;
                if (!tracked && !star.IsDiagonalPrime())
                {
                    continue;
                }
                const auto position = Position(star, blend);
                glow.world = Matrix4::CreateScale(tracked ? 2.4f : 1.6f) * facing
                    * Matrix4::CreateTranslation(position - view.GetZAxis() * 0.25f);
                glow.payloadIndex = queue.PushUnlitQuad(
                    {true, tracked ? TrackingColor * 0.65f : PrimeColor * 0.24f, 1.0f, false});
                queue.Push(glow);
            }
        }
    }

private:
    struct Frame
    {
        std::shared_ptr<toy::VertexArray> ordinary, prime, diagonal;
    };

    static Vector3 Position(const Star& star, float t)
    {
        return star.square * (1.0f - t) + star.round * t;
    }

    const Frame& GetFrame(int step)
    {
        auto& frame = mFrames[step];
        if (!frame.prime)
        {
            Mesh ordinary, prime, diagonal;
            const float t = static_cast<float>(step) / MorphSteps;
            for (const auto& star : mStars)
            {
                const auto position = Position(star, t);
                if (star.IsDiagonalPrime())
                {
                    diagonal.AddStar(position, 0.17f);
                }
                else if (star.prime)
                {
                    prime.AddStar(position, 0.105f);
                }
                else
                {
                    ordinary.AddStar(position, 0.040f);
                }
            }
            frame = {ordinary.Upload(), prime.Upload(), diagonal.Upload()};
        }
        return frame;
    }

    std::array<Star, Count> mStars{};
    // 各段階のバッファを保持し、GPU が使っているジオメトリの差し替えを避ける。
    std::array<Frame, MorphSteps + 1> mFrames{};
    std::shared_ptr<toy::VertexArray> mDust, mBeacon;
    std::shared_ptr<toy::Texture> mHalo;
    int mSelected = 17;
    int mStep = 0;
    int mTrailStep = 0;
    float mTrail = 0.0f;
};

void SpiralGalaxyApplication::InitGame()
{
    auto* renderer = GetRenderer();
    renderer->SetClearColor(Vector3{0.012f, 0.017f, 0.045f});
    renderer->SetPostEffect({.stage0 = {toy::PostEffectType::Bloom, 0.38f}});

    mField = GetActorManager()->Create<toy::Actor>()->CreateComponent<StarField>();
    mCamera = GetActorManager()->Create<toy::Actor>()->CreateComponent<toy::FixedCameraComponent>();
    GetCameraManager()->Activate(mCamera->Handle());

    auto* hud = GetActorManager()->Create<toy::Actor>();
    const auto small = GetAssetManager()->GetFont(toy::Mount::ToyKit, "Font/Hermit-Bold.otf", 15);
    for (auto*& text : mHUD)
    {
        text = hud->CreateComponent<toy::TextSpriteComponent>();
        text->SetIsTopLeft(true);
        text->SetFont(small);
        text->SetColor(Vector3{0.72f, 0.81f, 0.96f});
    }
    mHUD[0]->SetFont(GetAssetManager()->GetFont(toy::Mount::ToyKit, "Font/Hermit-Bold.otf", 28));
    mHUD[0]->SetText("SPIRAL GALAXY");
    mHUD[0]->SetOffset(Vector3{24.0f, 24.0f, 0.0f});
    mHUD[1]->SetOffset(Vector3{24.0f, 60.0f, 0.0f});
    mHUD[2]->SetText("Tab Replay   Space Pause   1 Ulam   2 Archimedes   Left/Right Morph\n"
                     "Drag Orbit   Wheel Zoom   T Top View   Right Click Track Prime   H Hide HUD");
    const auto height = mHUD[2]->GetTexture() ? mHUD[2]->GetTexture()->GetHeight() : 44;
    mHUD[2]->SetOffset(Vector3{24.0f, renderer->GetVirtualHeight() - height - 24.0f, 0.0f});
    StartFilm();
    AimCamera();
}

void SpiralGalaxyApplication::StartFilm()
{
    mFilm = true;
    mPaused = false;
    mTime = mMorph = mTarget = mYaw = 0.0f;
    mPitch = Top;
    mDistance = 87.0f;
}

void SpiralGalaxyApplication::ProcessInput(const toy::InputState& input)
{
    if (Pressed(input, toy::Key::H))
    {
        const bool visible = !mHUD[0]->IsVisible();
        for (auto* text : mHUD)
        {
            text->SetVisible(visible);
        }
    }
    if (Pressed(input, toy::Key::Tab))
    {
        StartFilm();
    }
    if (Pressed(input, toy::Key::Space))
    {
        mPaused = !mPaused;
    }

    const bool drag = input.Mouse.State(toy::MouseButton::Left) == toy::ButtonState::Held;
    const float wheel = input.Mouse.Wheel().y;
    const bool top = Pressed(input, toy::Key::T);
    const bool ulam = Pressed(input, toy::Key::Num1);
    const bool archimedes = Pressed(input, toy::Key::Num2);
    const bool left = KeyDown(input, toy::Key::Left);
    const bool right = KeyDown(input, toy::Key::Right);
    if (drag || wheel != 0.0f || top || ulam || archimedes || left || right)
    {
        if (mFilm)
        {
            mTarget = mMorph;
            mFilm = false;
        }
        mPaused = false;
    }
    if (drag)
    {
        const auto& delta = input.Mouse.Delta();
        mYaw = std::remainder(mYaw - delta.x * 0.006f, Tau);
        mPitch = std::clamp(mPitch + delta.y * 0.006f, -1.45f, Top);
    }
    if (top)
    {
        mYaw = 0.0f;
        mPitch = Top;
    }
    mDistance = std::clamp(mDistance * std::exp(-0.13f * wheel), 15.0f, 150.0f);
    if (ulam || archimedes)
    {
        mTarget = archimedes ? 1.0f : 0.0f;
    }
    mMorphDirection = static_cast<int>(right) - static_cast<int>(left);
    if (mMorphDirection != 0)
    {
        mTarget = mMorph;
    }
    if (input.Mouse.Pressed(toy::MouseButton::Right))
    {
        int width = 0, height = 0;
        if (SDL_GetWindowSize(GetSDLWindow(), &width, &height) && width > 0 && height > 0)
        {
            const auto* renderer = GetRenderer();
            const auto& position = input.Mouse.Position();
            const float scale = renderer->GetUIScaleInfo().scale;
            mField->SelectPrime(Vector2{position.x * renderer->GetScreenWidth() / (width * scale),
                                       position.y * renderer->GetScreenHeight() / (height * scale)});
        }
    }
}

void SpiralGalaxyApplication::UpdateGame(float deltaTime)
{
    const float previous = mMorph;
    if (!mPaused && mFilm)
    {
        mTime += deltaTime;
        const float orbit = Ease((mTime - 1.5f) / 4.0f);
        mPitch = std::lerp(Top, 0.52f, orbit);
        mYaw = -0.76f * orbit + 0.50f * Ease((mTime - 5.5f) / 8.0f);
        mDistance = std::lerp(87.0f, 70.0f, orbit);
        mMorph = Ease((mTime - 5.5f) / 6.0f);
        if (mTime >= 15.0f)
        {
            mFilm = false;
            mTarget = mMorph;
        }
    }
    else if (!mPaused)
    {
        const float move = 0.34f * deltaTime;
        if (mMorphDirection != 0)
        {
            mMorph = mTarget = std::clamp(mMorph + mMorphDirection * move, 0.0f, 1.0f);
        }
        else
        {
            mMorph += std::clamp(mTarget - mMorph, -move, move);
        }
    }
    mField->SetMorph(mMorph);
    mField->SetTrail((mFilm && mTime > 5.5f && mTime < 11.5f) ||
                     std::abs(previous - mMorph) > 0.0001f ? 0.24f : 0.0f);
    AimCamera();
    RefreshHUD();
}

void SpiralGalaxyApplication::RefreshHUD()
{
    const auto* shape = mMorph == 0.0f ? "ULAM" : mMorph == 1.0f ? "ARCHIMEDES" : "MORPH";
    const auto* mode = mPaused ? "PAUSED" : mFilm ? "FILM" : "EXPLORE";
    mHUD[1]->SetFormat("{}   {} {}%   PRIME {}", mode, shape,
                       static_cast<int>(std::lround(100.0f * mMorph)), mField->Selected());
}

void SpiralGalaxyApplication::AimCamera()
{
    const Vector3 target{0.0f, 3.0f, 0.0f};
    const float sine = std::sin(mPitch);
    const float cosine = std::cos(mPitch);
    const Vector3 horizontal{std::sin(mYaw), 0.0f, -std::cos(mYaw)};
    // 真上でも連続した上方向を与え、カメラが傾き始めるときのロールを防ぐ。
    mCamera->SetUpVector(Vector3::UnitY * cosine - horizontal * sine);
    mCamera->LookAt(target + (horizontal * cosine + Vector3::UnitY * sine) * mDistance, target);
}

} // namespace spiralgalaxy
