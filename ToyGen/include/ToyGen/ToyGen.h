#pragma once

#include "Input/InputSystem.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "ToyGen/Gradient.h"
#include "Graphics/Effect/PointComputeComponent.h"
#include "Graphics/Effect/ComputeProgramComponent.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace toy {
class FixedCameraComponent;
class Material;
class SpriteComponent;
class Texture;
class TextBillboardComponent;
class TextSpriteComponent;
class UnlitMeshComponent;
class WireframeComponent;
class VertexArray;
class VisualComponent;
}

namespace toygen {

// フレームの経過秒に再生倍率と一時停止を適用し、作品内の時刻を積算する。
class Clock
{
public:
    void Advance(double seconds);
    void Reset() { *this = {}; }
    void TogglePause() { mPaused = !mPaused; }
    void SetRate(double rate);
    double Time() const { return mTime; }
    double Rate() const { return mRate; }
    bool IsPaused() const { return mPaused; }

private:
    double mTime = 0.0;
    double mRate = 1.0;
    bool mPaused = false;
};

struct Substeps
{
    unsigned count = 0;
    float secondsPerStep = 0.0f;
};

// Excess frame time beyond the step budget is dropped.
Substeps PlanSubsteps(float seconds, float maxStepSeconds, unsigned maxSteps);

// 経過時間を固定幅の更新回数に変換し、次のフレームには一歩未満の端数だけを持ち越す。
class FixedStepper
{
public:
    FixedStepper(double stepSeconds, unsigned maxSteps)
        : mStepSeconds(stepSeconds), mMaxSteps(maxSteps) {}

    // Returns whole steps to run now, carrying only the fractional step forward.
    unsigned Advance(double seconds);
    void Reset() { mFraction = 0.0; }

private:
    double mStepSeconds;
    unsigned mMaxSteps;
    double mFraction = 0.0;
};

struct PlatformTop
{
    Vector3 center;
    float halfWidth = 0.0f;
    float halfDepth = 0.0f;

    bool ContainsXZ(const Vector3& point) const;
};

struct Landing
{
    std::size_t platformIndex;
    Vector3 position;
};

// Find the first top crossed by a descending point, including its edges.
std::optional<Landing> FindLanding(const Vector3& from, const Vector3& to,
                                   std::span<const PlatformTop> platforms);
bool SpheresOverlap(const Vector3& a, float radiusA, const Vector3& b, float radiusB);
// First contact during two linear motions, as a fraction in [0, 1].
std::optional<double> SweepSpheres(const Vector3& aStart, const Vector3& aEnd, float radiusA,
                                   const Vector3& bStart, const Vector3& bEnd, float radiusB);

std::shared_ptr<toy::VertexArray> MakeSphere();
std::shared_ptr<toy::VertexArray> MakeRing(float innerRadius, float outerRadius);

// Supply triangles in the order that produces the desired outward normals.
std::shared_ptr<toy::VertexArray> MakeFlatMesh(std::span<const Vector3> triangles);
// Full dimensions, centered at the local origin.
std::shared_ptr<toy::VertexArray> MakeBox(const Vector3& size);

struct Appearance
{
    Vector3 color{1.0f, 1.0f, 1.0f};
    std::string texturePath;
    std::string modelPath;
    bool lit = true;

    struct UnlitStyle
    {
        float opacity = 1.0f;
        bool depthWrite = true;
        bool cullBackFaces = false;
    };
    UnlitStyle unlitStyle;
};

enum class VisualSource { None, Procedural, Texture, Model };

// A non-owning handle valid for the lifetime of the attached visual.
class ObjectVisual
{
public:
    ObjectVisual() = default;

    VisualSource Source() const { return mSource; }
    void SetPosition(const Vector3& position) const;
    void SetRotation(const Quaternion& rotation) const;
    void SetVisible(bool visible) const;
    // Uniform scale of the whole Actor. Geometry sized for scale 1 grows or shrinks about its origin.
    void SetScale(float scale) const;
    // Procedural visuals only; models and textured visuals ignore it. Both lit and unlit visuals accept a color.
    void SetColor(const Vector3& color) const;
    // Unlit procedural visuals only (0 to 1). Lit visuals stay opaque.
    // Copies of a handle keep their own color and opacity, so change them through one handle.
    void SetOpacity(float opacity) const;

private:
    friend ObjectVisual AttachObjectVisual(toy::Actor&, std::shared_ptr<toy::VertexArray>,
                                           const Appearance&);
    ObjectVisual(toy::VisualComponent& visual, VisualSource source)
        : mVisual(&visual), mSource(source) {}

    toy::VisualComponent* mVisual = nullptr;
    VisualSource mSource = VisualSource::None;
    toy::UnlitMeshComponent* mUnlit = nullptr;
    std::shared_ptr<toy::Material> mMaterial;
    mutable Appearance::UnlitStyle mStyle;
    mutable Vector3 mColor{1.0f, 1.0f, 1.0f};
};

ObjectVisual AttachObjectVisual(toy::Actor& actor, std::shared_ptr<toy::VertexArray> geometry,
                                const Appearance& appearance);

// Attach once during scene setup. A model takes priority over procedural geometry.
VisualSource AttachVisual(toy::Actor& actor, std::shared_ptr<toy::VertexArray> geometry,
                  const Appearance& appearance);

struct SceneStyle
{
    Vector3 background{0.01f, 0.01f, 0.02f};
    Vector3 ambient{0.30f, 0.30f, 0.30f};
    float bloom = 0.0f;
};

struct PointLight
{
    Vector3 color{1.0f, 1.0f, 1.0f};
    float intensity = 1.0f;
    float radius = 100.0f;
    float linearFalloff = 0.0f;
};

struct OrbitView
{
    float yaw = 0.0f;
    float pitch = 0.45f;
    float distance = 10.0f;
    float minDistance = 2.0f;
    float maxDistance = 150.0f;
};

class App;

// 注視点を中心に視点を回転させ、距離と角度からカメラの姿勢を決める。
class OrbitCamera
{
public:
    void Navigate(const toy::InputState& input);
    void SetView(OrbitView view);
    OrbitView View() const { return mView; }
    void Aim(const Vector3& target);

private:
    friend class App;
    OrbitCamera(toy::FixedCameraComponent& camera, OrbitView view)
        : mCamera(&camera) { SetView(view); }

    toy::FixedCameraComponent* mCamera;
    OrbitView mView;
};

// ワールド内の位置に文字を表示するためのビルボード操作窓口。
class Label
{
public:
    void Place(const Vector3& position, bool visible = true);
private:
    friend class App;
    explicit Label(toy::TextBillboardComponent& text) : mText(&text) {}
    toy::TextBillboardComponent* mText;
};

// 画面上に固定した文字を、カメラの動きから独立して更新する。
class HudText
{
public:
    void SetText(const std::string& text);
private:
    friend class App;
    explicit HudText(toy::TextSpriteComponent& text) : mText(&text) {}
    toy::TextSpriteComponent* mText;
};

using Point = toy::CloudPoint;

// 点群の更新を GPU で実行し、出力を PointCloud の描画元として渡す。
class PointCompute
{
public:
    void Dispatch(float deltaTime) { mCompute->Dispatch(deltaTime); }
    void Reset(std::span<const Point> initial) { mCompute->Reset(initial); }
private:
    friend class App;
    friend class PointCloud;
    explicit PointCompute(toy::PointComputeComponent& compute) : mCompute(&compute) {}
    toy::PointComputeComponent* mCompute;
};

using ComputeStorage = toy::ComputeStorage;

// 計算シェーダーのバッファを binding 番号で指定し、転送と実行を制御する。
class ComputeProgram
{
public:
    void Reset(std::initializer_list<ComputeStorage> bindings)
    {
        mProgram->Reset({bindings.begin(), bindings.size()});
    }
    template<class Params>
    void Dispatch(uint32_t groups, const Params& params)
    {
        static_assert(std::is_trivially_copyable_v<Params>);
        mProgram->Dispatch(groups, std::as_bytes(std::span{&params, 1}));
    }
    void Update(unsigned binding, std::span<const std::byte> bytes)
    {
        mProgram->Update(binding, bytes);
    }
    void CopyRGBA8(unsigned binding, const std::shared_ptr<toy::Texture>& target)
    {
        mProgram->CopyRGBA8(binding, target);
    }
    void SampleCounter(unsigned binding, size_t offset, std::weak_ptr<uint32_t> result)
    {
        mProgram->SampleCounter(binding, offset, result);
    }
    void Download(std::initializer_list<std::span<std::byte>> destinations)
    {
        mProgram->Download({destinations.begin(), destinations.size()});
    }
private:
    friend class App;
    friend class PointCloud;
    explicit ComputeProgram(toy::ComputeProgramComponent& program) : mProgram(&program) {}
    toy::ComputeProgramComponent* mProgram;
};

// CPU から渡した点列または GPU の計算出力を点群として表示する。
class PointCloud
{
public:
    void SetSource(const ComputeProgram& program, unsigned binding)
    {
        mCloud->SetSource(program.mProgram->Output(binding));
    }
    void SetSource(const PointCompute& compute) { mCloud->SetSource(compute.mCompute->Output()); }
    void SetPoints(std::span<const Point> points) { mCloud->SetPoints(points); }
    void SetVisible(bool visible) { mCloud->SetVisible(visible); }
    std::size_t Count() const { return mCloud->Count(); }
private:
    friend class App;
    explicit PointCloud(toy::PointCloudComponent& cloud) : mCloud(&cloud) {}
    toy::PointCloudComponent* mCloud;
};

// 端点の組または連続する頂点列から、位置と表示状態を共有する線を描く。
class Lines
{
public:
    void SetEndpoints(std::span<const Vector3> endpoints);
    void SetPolyline(std::span<const Vector3> points, bool closed = false);
    void SetPosition(const Vector3& position);
    void SetVisible(bool visible);
private:
    friend class App;
    explicit Lines(toy::WireframeComponent& lines) : mLines(&lines) {}
    toy::WireframeComponent* mLines;
};

// A polyline whose color and opacity change along its length. The newest point is the head.
class Trail
{
public:
    // Oldest point first. Points beyond the size given to AddTrail are ignored from the old end;
    // fewer points fill from the head, leaving the tail bands empty.
    void SetPoints(std::span<const Vector3> points);
    void SetVisible(bool visible);
private:
    friend class App;
    Trail(std::vector<Lines> bands, std::size_t segmentsPerBand)
        : mBands(std::move(bands)), mSegmentsPerBand(segmentsPerBand) {}

    std::vector<Lines> mBands;
    std::size_t mSegmentsPerBand;
};

struct PixelColor
{
    char symbol;
    std::array<std::uint8_t, 4> rgba;
};

// Copyable reference to a texture owned by the scene.
class PixelArt
{
public:
    PixelArt() = default;
    void ApplyTo(toy::SpriteComponent& sprite) const;

private:
    friend class App;
    explicit PixelArt(const std::shared_ptr<toy::Texture>& texture) : mTexture(texture) {}
    std::weak_ptr<toy::Texture> mTexture;
};

// 作品側からカメラ、照明、描画物を作成するための ToyGen 共通のアプリケーション基底。
class App : public toy::Application
{
protected:
    std::filesystem::path ComputeShaderPath(const std::filesystem::path& name) const;
    void SetSceneStyle(const SceneStyle& style);
    void SetAssetRoot(const std::string& directory);
    toy::Actor& AddObject(const Vector3& position = Vector3::Zero, float scale = 1.0f);
    toy::Actor& AddSphere(const Vector3& position, float radius, const Appearance& appearance = {});
    ObjectVisual AddVisualObject(const Vector3& position, float scale,
                                 std::shared_ptr<toy::VertexArray> geometry,
                                 const Appearance& appearance = {});
    void AddPointLight(const Vector3& position, const PointLight& light = {});
    std::optional<ComputeProgram> AddComputeProgram(const std::filesystem::path& shader,
                                                    uint32_t bindings, uint32_t constantBytes);
    std::optional<PointCompute> AddPointCompute(const std::filesystem::path& shader,
                                                std::span<const Point> initial);
    PointCloud AddPointCloud(std::size_t maxPoints);
    Lines AddLines(std::span<const Vector3> endpoints, const Vector3& color, float opacity = 1.0f);
    // maxPoints is the longest polyline SetPoints will draw in full. The line is drawn in bands
    // (at least 1); each band takes the gradient color and the tail-to-head opacity at its middle.
    Trail AddTrail(const Gradient& color, float tailOpacity, float headOpacity,
                   std::size_t maxPoints, int bands = 6);
    void AddTriangles(std::span<const Vector3> vertices, const Vector3& color,
                      int drawOrder = 100, bool depthWrite = true);
    OrbitCamera AddOrbitCamera(OrbitView view = {});
    Label AddLabel(const Vector3& position, const std::string& text, const Vector3& color,
                   float worldUnitsPerPixel = 0.065f);
    HudText AddHudText(const Vector2& position, const std::string& text, const Vector3& color,
                       int fontSize = 16);
    PixelArt MakePixelArt(std::initializer_list<std::string_view> rows,
                          std::span<const PixelColor> palette);
    std::optional<Vector2> Project(const Vector3& position) const;
    std::optional<Vector2> Pointer(const toy::InputState& input) const;

    static bool Pressed(const toy::InputState& input, toy::Key key);
    static bool KeyDown(const toy::InputState& input, toy::Key key);
    static Vector2 ReadMove2D(const toy::InputState& input);
    static bool MousePressed(const toy::InputState& input, toy::MouseButton button);
};

} // namespace toygen
