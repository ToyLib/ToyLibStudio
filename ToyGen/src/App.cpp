#include "ToyGen/ToyGen.h"

#include "Asset/AssetManager.h"
#include "Asset/Material/Texture.h"
#include "Camera/CameraManager.h"
#include "Camera/FixedCameraComponent.h"
#include "Input/InputSystem.h"
#include "Graphics/Billboard/TextBillboardComponent.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Mesh/UnlitMeshComponent.h"
#include "Graphics/Mesh/WireframeComponent.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "Render/IRenderer.h"
#include "Render/RenderBackendState.h"
#include "Render/LightingManager.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace toygen {

namespace {

// ピクセル画像の描画に必要なリソースの寿命を管理する。
class PixelArtOwner final : public toy::Actor
{
public:
    PixelArtOwner(toy::Application* app, const std::shared_ptr<toy::Texture>& texture)
        : Actor(app), mTexture(texture) {}

private:
    std::shared_ptr<toy::Texture> mTexture;
};

} // namespace

void PixelArt::ApplyTo(toy::SpriteComponent& sprite) const
{
    sprite.SetTexture(mTexture.lock());
}

PixelArt App::MakePixelArt(std::initializer_list<std::string_view> rows,
                          std::span<const PixelColor> palette)
{
    constexpr std::size_t maxColors = std::numeric_limits<std::uint8_t>::max() + 1;
    if (rows.size() == 0 || rows.begin()->empty() || palette.empty() || palette.size() > maxColors)
    {
        return {};
    }
    const auto width = rows.begin()->size();
    constexpr auto maxPixels = std::numeric_limits<int>::max() / 4;
    if (rows.size() > maxPixels / width)
    {
        return {};
    }

    std::vector<toy::Rgba8> colors;
    colors.reserve(palette.size());
    for (const auto& entry : palette)
    {
        colors.push_back(entry.rgba);
    }

    std::vector<std::uint8_t> indices;
    indices.reserve(width * rows.size());
    for (const auto row : rows)
    {
        if (row.size() != width)
        {
            return {};
        }
        for (const char symbol : row)
        {
            const auto entry = std::ranges::find(palette, symbol, &PixelColor::symbol);
            if (entry == palette.end())
            {
                return {};
            }
            indices.push_back(static_cast<std::uint8_t>(entry - palette.begin()));
        }
    }

    auto texture = std::make_shared<toy::Texture>();
    if (!texture->LoadIndexedPixels(static_cast<int>(width), static_cast<int>(rows.size()),
                                    indices, colors))
    {
        return {};
    }
    GetActorManager()->Create<PixelArtOwner>(texture);
    return PixelArt(texture);
}

void OrbitCamera::Navigate(const toy::InputState& input)
{
    if (input.Mouse.Down(toy::MouseButton::Left))
    {
        const auto delta = input.Mouse.Delta();
        mView.yaw -= delta.x * 0.006f;
        mView.pitch += delta.y * 0.006f;
    }
    mView.distance *= std::exp(-0.13f * input.Mouse.Wheel().y);
    SetView(mView);
}

void OrbitCamera::SetView(OrbitView view)
{
    view.yaw = std::remainder(view.yaw, 2.0f * std::numbers::pi_v<float>);
    view.pitch = std::clamp(view.pitch, -1.48f, 1.48f);
    view.minDistance = std::max(0.01f, view.minDistance);
    view.maxDistance = std::max(view.minDistance, view.maxDistance);
    view.distance = std::clamp(view.distance, view.minDistance, view.maxDistance);
    mView = view;
}

void OrbitCamera::Aim(const Vector3& target)
{
    const Vector3 horizontal{std::sin(mView.yaw), 0.0f, std::cos(mView.yaw)};
    const Vector3 direction = horizontal * std::cos(mView.pitch) + Vector3::UnitY * std::sin(mView.pitch);
    mCamera->LookAt(target + direction * mView.distance, target);
}

void Label::Place(const Vector3& position, bool visible)
{
    mText->GetOwner()->SetPosition(position);
    mText->SetVisible(visible);
}

void HudText::SetText(const std::string& text)
{
    mText->SetText(text);
}

void Lines::SetEndpoints(std::span<const Vector3> endpoints)
{
    mLines->SetLines(endpoints);
}

void Lines::SetPolyline(std::span<const Vector3> points, bool closed)
{
    mLines->SetPolyline(points, closed);
}

void Lines::SetPosition(const Vector3& position)
{
    mLines->GetOwner()->SetPosition(position);
}

void Lines::SetVisible(bool visible)
{
    mLines->SetVisible(visible);
}

void Trail::SetPoints(std::span<const Vector3> points)
{
    std::size_t remaining = points.empty() ? 0 : points.size() - 1;
    // Adjacent bands share the point where their segments meet.
    for (auto& band : mBands)
    {
        const std::size_t count = std::min(remaining, mSegmentsPerBand);
        band.SetPolyline(points.subspan(remaining - count, count + 1));
        remaining -= count;
    }
}

void Trail::SetVisible(bool visible)
{
    for (auto& band : mBands)
    {
        band.SetVisible(visible);
    }
}

std::filesystem::path App::ComputeShaderPath(const std::filesystem::path& name) const
{
    if (name.has_root_path() || name.extension() != ".comp" ||
        std::find(name.begin(), name.end(), "..") != name.end())
    {
        throw std::invalid_argument("Expected a project-relative .comp shader name");
    }

    auto path = GetAssetManager()->ResolvePath(toy::Mount::Shaders, name);
    path += ".spv";
    return path;
}

void App::SetSceneStyle(const SceneStyle& style)
{
    auto* renderer = GetRenderer();
    renderer->SetClearColor(style.background);
    renderer->GetLightingManager()->SetAmbientColor(style.ambient);
    if (style.bloom > 0.0f)
    {
        renderer->SetPostEffect({.stage0 = {toy::PostEffectType::Bloom, style.bloom}});
    }
    else
    {
        renderer->SetPostEffect({});
    }
}

void App::SetAssetRoot(const std::string& directory)
{
    const auto separator = directory.empty() || directory.back() == '/' || directory.back() == '\\' ? "" : "/";
    InitAssetManager(directory + separator);
}

toy::Actor& App::AddObject(const Vector3& position, float scale)
{
    auto* actor = GetActorManager()->Create<toy::Actor>();
    actor->SetPosition(position);
    actor->SetScale(scale);
    return *actor;
}

toy::Actor& App::AddSphere(const Vector3& position, float radius, const Appearance& appearance)
{
    auto& actor = AddObject(position, radius);
    AttachVisual(actor, MakeSphere(), appearance);
    return actor;
}

ObjectVisual App::AddVisualObject(const Vector3& position, float scale,
                                  std::shared_ptr<toy::VertexArray> geometry, const Appearance& appearance)
{
    auto& actor = AddObject(position, scale);
    auto visual = AttachObjectVisual(actor, std::move(geometry), appearance);
    if (visual.Source() == VisualSource::None)
    {
        GetActorManager()->Destroy(&actor);
    }
    return visual;
}

void App::AddPointLight(const Vector3& position, const PointLight& config)
{
    auto* light = AddObject(position).CreateComponent<toy::PointLightComponent>();
    light->SetColor(config.color);
    light->SetIntensity(config.intensity);
    light->SetConstant(1.0f);
    light->SetLinear(config.linearFalloff);
    light->SetQuadratic(0.0f);
    light->SetRadius(config.radius);
}

std::optional<ComputeProgram> App::AddComputeProgram(const std::filesystem::path& shader,
                                                      uint32_t bindings, uint32_t constantBytes)
{
    if (!toy::RenderBackendState::Get().IsVK())
    {
        return std::nullopt;
    }
    auto path = ComputeShaderPath(shader);
    return ComputeProgram(*AddObject().CreateComponent<toy::ComputeProgramComponent>(
        path, bindings, constantBytes));
}

std::optional<PointCompute> App::AddPointCompute(const std::filesystem::path& shader,
                                                 std::span<const Point> initial)
{
    if (!toy::RenderBackendState::Get().IsVK())
    {
        return std::nullopt;
    }
    auto path = ComputeShaderPath(shader);
    return PointCompute(*AddObject().CreateComponent<toy::PointComputeComponent>(path, initial));
}

PointCloud App::AddPointCloud(std::size_t maxPoints)
{
    return PointCloud(*AddObject().CreateComponent<toy::PointCloudComponent>(maxPoints));
}

Lines App::AddLines(std::span<const Vector3> endpoints, const Vector3& color, float opacity)
{
    auto* lines = AddObject().CreateComponent<toy::WireframeComponent>(20);
    lines->SetLines(endpoints);
    lines->SetColor(color);
    lines->SetAlphaMultiplier(opacity);
    lines->SetDepthWrite(false);
    return Lines(*lines);
}

Trail App::AddTrail(const Gradient& color, float tailOpacity, float headOpacity,
                    std::size_t maxPoints, int bands)
{
    const auto count = static_cast<std::size_t>(std::max(1, bands));
    const std::size_t segments = std::max<std::size_t>(1, maxPoints > 0 ? maxPoints - 1 : 0);
    std::vector<Lines> lines;
    lines.reserve(count);
    // Bands are ordered head first, matching how SetPoints fills them.
    for (std::size_t i = 0; i < count; ++i)
    {
        const float along = 1.0f - (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
        lines.push_back(AddLines({}, color.At(along),
                                 std::lerp(tailOpacity, headOpacity, along)));
    }
    return Trail(std::move(lines), (segments + count - 1) / count);
}

void App::AddTriangles(std::span<const Vector3> vertices, const Vector3& color,
                       int drawOrder, bool depthWrite)
{
    auto* visual = AddObject().CreateComponent<toy::UnlitMeshComponent>(drawOrder);
    visual->SetTriangles(vertices);
    visual->SetStyle({.color = color, .depthWrite = depthWrite});
}

OrbitCamera App::AddOrbitCamera(OrbitView view)
{
    auto* camera = AddObject().CreateComponent<toy::FixedCameraComponent>();
    GetCameraManager()->Activate(camera->Handle());
    OrbitCamera orbit(*camera, view);
    orbit.Aim(Vector3::Zero);
    return orbit;
}

Label App::AddLabel(const Vector3& position, const std::string& text, const Vector3& color,
                    float worldUnitsPerPixel)
{
    auto* label = AddObject(position).CreateComponent<toy::TextBillboardComponent>();
    label->SetScale(worldUnitsPerPixel);
    label->SetFont(GetAssetManager()->GetFont(toy::Mount::ToyKit, "Font/Hermit-Bold.otf", 16));
    label->SetColor(color);
    label->SetText(text);
    return Label(*label);
}

HudText App::AddHudText(const Vector2& position, const std::string& text, const Vector3& color, int fontSize)
{
    auto* sprite = AddObject().CreateComponent<toy::TextSpriteComponent>();
    sprite->SetFont(GetAssetManager()->GetFont(toy::Mount::ToyKit, "Font/Hermit-Bold.otf", fontSize));
    sprite->SetColor(color);
    sprite->SetIsTopLeft(true);
    sprite->SetOffset(Vector3{position.x, position.y, 0.0f});
    sprite->SetText(text);
    return HudText(*sprite);
}

std::optional<Vector2> App::Project(const Vector3& position) const
{
    const auto* renderer = GetRenderer();
    const auto screen = renderer->WorldToScreen(position);
    return screen.visible ? renderer->GetUIScaleInfo().PixelsToUI(screen.screen) : std::nullopt;
}

std::optional<Vector2> App::Pointer(const toy::InputState& input) const
{
    int width = 0;
    int height = 0;
    if (!SDL_GetWindowSize(GetSDLWindow(), &width, &height))
    {
        return std::nullopt;
    }
    const auto ui = GetRenderer()->GetUIScaleInfo();
    const Vector2 windowSize{static_cast<float>(width), static_cast<float>(height)};
    const auto pixels = ui.WindowToPixels(input.Mouse.Position(), windowSize);
    return pixels ? ui.PixelsToUI(*pixels) : std::nullopt;
}

bool App::Pressed(const toy::InputState& input, toy::Key key)
{
    return input.Keyboard.Pressed(key);
}

bool App::KeyDown(const toy::InputState& input, toy::Key key)
{
    return input.Keyboard.Down(key);
}

Vector2 App::ReadMove2D(const toy::InputState& input)
{
    const auto down = [&](toy::Key arrow, toy::Key letter) {
        return static_cast<float>(KeyDown(input, arrow) || KeyDown(input, letter));
    };
    const float x = down(toy::Key::Right, toy::Key::D) - down(toy::Key::Left, toy::Key::A);
    const float y = down(toy::Key::Up, toy::Key::W) - down(toy::Key::Down, toy::Key::S);
    const float length = std::max(1.0f, std::hypot(x, y));
    return Vector2{x / length, y / length};
}

bool App::MousePressed(const toy::InputState& input, toy::MouseButton button)
{
    return input.Mouse.Pressed(button);
}

} // namespace toygen
