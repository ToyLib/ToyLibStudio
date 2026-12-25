#pragma once
#include "KitScene/PrimitiveDesc.h"
#include "Graphics/Billboard/NameBoardDistance.h"
#include "KitScene/ScenePostEffect.h"

#include "Environment/OceanShoreSettings.h"
#include "KitSpawn/Spawner.h"
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <vector>

namespace toy::kit {

// 座標はワールド座標。回転は Quaternion、未指定のスケールは生成側の既定値を使う。
struct PlacementDesc
{
    bool operator==(const PlacementDesc&) const = default;
    std::string type;
    Vector3 position    { Vector3::Zero };
    Quaternion rotation { Quaternion::Identity };
    std::optional<float> scale;
    bool onTop { false };
    std::string patrolGroup; // 自動生成 NPC の巡回先
    float patrolSpeed { 2.f };
    std::string targetId; // 他の配置から参照する名前
    std::string captureTarget = "Player";
    std::optional<bool> worldSurface;
    std::string captureId; // HUD で参照する配置名。空ならワールド専用。
};

// 始点マーカーから終点までの往復。周期は秒、開始位相は度。
struct MarkerRoute
{
    bool operator==(const MarkerRoute&) const = default;
    std::string to;
    float period { 6.f };
    float phase { 0.f };
};

// ワールド座標上の名前付き地点。用途は参照側が決める。
struct MarkerDesc
{
    bool operator==(const MarkerDesc&) const = default;
    std::string id;
    Vector3 position { Vector3::Zero };
    float yaw { 0.f }; // Y 軸周りの角度（度）
    std::string group;
    std::optional<MarkerRoute> route;
    float wait { 0.f }; // NPC の到着後の待機秒数
};

// 解決済みの経路は値で保持する。移動方法は利用側で決める。
struct ResolvedMarkerRoute
{
    Vector3 start, end;
    float period, phase; // 秒、度
};

// Layout のマーカーを読み取る。Group の列挙と Find の参照は元の配列の寿命内で使用する。
class MarkerView
{
public:
    static constexpr size_t MinPatrolPoints = 2;
    explicit MarkerView(std::span<const MarkerDesc> markers = {}) : mMarkers(markers) {}

    const MarkerDesc* Find(std::string_view id) const;
    // 同じグループを Layout の記載順に列挙する。空文字列を渡した場合は 0 件。
    auto Group(std::string name) const
    {
        return std::views::filter(mMarkers, [name = std::move(name)](const MarkerDesc& marker) {
            return !name.empty() && marker.group == name;
        });
    }
    // 終点はグループをまたいで ID で検索する。経路なし、自己参照、該当なしの場合は nullptr。
    const MarkerDesc* Destination(const MarkerDesc& start) const;
    // 指定グループを始点とし、終点を解決できた経路だけを返す。位置と周期は呼び出し時のコピー。
    std::vector<ResolvedMarkerRoute> Routes(const std::string& group) const;

private:
    std::span<const MarkerDesc> mMarkers;
};

// ID を持たないシーンや不正な ID では空文字列を返す。
std::string SceneDirectory(const std::string& id, const std::string& assets = {});

// ワールド座標の XZ 矩形。移動制限と境界表示で共有し、Y は使わない。
struct PlayArea
{
    bool operator==(const PlayArea&) const = default;
    Vector3 min;
    Vector3 max;
    bool Valid() const
    {
        const auto size = max - min;
        return std::isfinite(size.x) && std::isfinite(size.z) && size.x > 0 && size.z > 0;
    }
};

struct OceanSettings
{
    bool operator==(const OceanSettings&) const = default;
    Vector3 shallowColor { .035f, .48f, .52f };
    float waveStrength { .22f };
    float waveSpeed { 1.f };
    float waveScale { 1.f };
    float windAngle { 0.f }; // 度。+X から +Z へ
    float reflectionStrength { .75f };
    float sunGlitterStrength { 1.f };
    OceanShoreSettings shore;

    Vector2 WindDirection() const
    {
        const float radians = Math::ToRadians(windAngle);
        return Vector2(std::cos(radians), std::sin(radians));
    }
};

// 地形 1 件の配置設定。移動範囲の自動計算に含める地形だけ autoPlayArea を true にする。
struct GroundDesc
{
    bool operator==(const GroundDesc&) const = default;
    std::string model;
    Vector3 position    { Vector3::Zero };
    Quaternion rotation { Quaternion::Identity };
    float scale         { 1.0f };
    Vector3 axisScale   { 1, 1, 1 };
    // 当たり判定は未指定なら地形種別に追従する。実行とプレビューでは Resolve 系の値を使う。
    std::optional<bool> collision;
    std::optional<bool> autoPlayArea;
    std::optional<float> planeSize; // model の代わりに固定の水平面を生成
    OceanSettings oceanSettings;
    bool ocean { false };
    std::optional<Vector3> planeColor;
    std::string terrain; // Terrain Designer asset, exclusive with model and planeSize

    std::optional<bool> cameraFloor;
    bool ResolveCameraFloor() const { return cameraFloor.value_or(ocean); }
    bool ResolveCollision() const { return collision.value_or(!ocean); }
    bool ResolveAutoPlayArea() const { return autoPlayArea.value_or(false); }
    Vector3 ResolvePlaneColor() const
    {
        return planeColor.value_or(ocean ? Vector3(.015f, .12f, .26f) : Vector3(1, 1, 1));
    }
};

enum class BackgroundFit { Cover, Contain, Stretch };
inline constexpr const char* BackgroundFitNames[] = {"Cover", "Contain", "Stretch"};

struct Background2DDesc
{
    bool enabled = false;
    std::string texture;
    BackgroundFit fit = BackgroundFit::Cover;
    bool operator==(const Background2DDesc&) const = default;
};

struct FixedCameraMarkers
{
    bool operator==(const FixedCameraMarkers&) const = default;
    std::string eye, target;
};

struct DialogueStaging
{
    bool operator==(const DialogueStaging&) const = default;
    std::string first, second; // NPC 配置の targetId を台本の役名に使う。
    std::string eye, target;
    float duration = 1.f;
    bool Contains(std::string_view id) const { return !id.empty() && (id == first || id == second); }
};

//=============================================================================
// SceneLayoutDesc
//  地形、配置物、キャラクター、敵の出現地点をまとめたシーンの初期配置。
//=============================================================================
struct DialogueStyle
{
    bool operator==(const DialogueStyle&) const = default;
    int fontSize = 24;
    float choiceWidth = 250;
};

struct SceneLayoutDesc
{
    bool operator==(const SceneLayoutDesc&) const = default;
    std::vector<MarkerDesc> markers;
    MarkerView Markers() const { return MarkerView(markers); }
    const MarkerDesc* FindMarker(std::string_view id) const { return Markers().Find(id); }
    NameBoardDistance nameBoard;
    Background2DDesc background2D;
    ScenePostEffectSettings postEffect{};
    std::vector<GroundDesc> grounds;
    std::optional<PlayArea> playArea; // 省略時は ground の Auto から計算
    std::optional<PlacementDesc> player; // type 省略時はゲーム指定の既定キャラクター
    std::vector<PlacementDesc> staticObjects, particles;
    std::vector<PlacementDesc> npcs, companions;
    std::vector<SpawnerDesc> spawners;
    std::optional<DialogueStaging> staging;
    std::vector<std::string> capturePresets;
    std::optional<Vector3> boundaryColor;
    std::optional<DialogueStyle> dialogueStyle;
    bool allowPause = true;
    bool debugDraw = false;
    std::optional<FixedCameraMarkers> fixedCamera;
};

} // namespace toy::kit
