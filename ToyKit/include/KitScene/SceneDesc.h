#pragma once
#include "Graphics/Billboard/NameBoardDistance.h"
#include "KitScene/ScenePostEffect.h"

#include "Environment/OceanShoreSettings.h"
#include "KitSpawn/Spawner.h"
#include <ranges>
#include <span>
#include <string_view>
#include <vector>

namespace toy::kit {

// 座標はワールド座標。yaw は度数法で指定し、未指定のスケールは生成側の既定値を使う。
struct ScenePlacement
{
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
    std::string to;
    float period { 6.f };
    float phase { 0.f };
};

// ワールド座標上の名前付き地点。用途は参照側が決める。
struct SceneMarker
{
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
    explicit MarkerView(std::span<const SceneMarker> markers = {}) : mMarkers(markers) {}

    const SceneMarker* Find(std::string_view id) const;
    // 同じグループを Layout の記載順に列挙する。空文字列を渡した場合は 0 件。
    auto Group(std::string name) const
    {
        return std::views::filter(mMarkers, [name = std::move(name)](const SceneMarker& marker) {
            return !name.empty() && marker.group == name;
        });
    }
    // 終点はグループをまたいで ID で検索する。経路なし、自己参照、該当なしの場合は nullptr。
    const SceneMarker* Destination(const SceneMarker& start) const;
    // 指定グループを始点とし、終点を解決できた経路だけを返す。位置と周期は呼び出し時のコピー。
    std::vector<ResolvedMarkerRoute> Routes(const std::string& group) const;

private:
    std::span<const SceneMarker> mMarkers;
};

// ID を持たないシーンや不正な ID では空文字列を返す。
std::string SceneDirectory(const std::string& id, const std::string& assets = {});

// ワールド座標の XZ 矩形。移動制限と境界表示で共有し、Y は使わない。
struct PlayArea
{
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

// 地形 1 件の配置設定。歩行範囲の自動計算から外したい地形は autoPlayArea を false にする。
struct GroundDesc
{
    std::string model;
    Vector3 position    { Vector3::Zero };
    Quaternion rotation { Quaternion::Identity };
    float scale         { 1.0f };
    Vector3 axisScale   { 1, 1, 1 };
    bool collision      { true };
    bool autoPlayArea   { true };
    std::optional<float> planeSize; // model の代わりに固定の水平面を生成
    OceanSettings oceanSettings;
    bool ocean { false };
    Vector3 planeColor { 1, 1, 1 };
    std::string terrain; // Terrain Designer asset, exclusive with model and planeSize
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

//=============================================================================
// SceneDesc
//  地形、配置物、キャラクター、敵の出現地点をまとめたシーンの初期配置。
//  編集時の変更検出に使うため、読み込み元のパスと JSON も保持する。
//=============================================================================
struct SceneDesc
{
    std::vector<SceneMarker> markers;
    MarkerView Markers() const { return MarkerView(markers); }
    const SceneMarker* FindMarker(std::string_view id) const { return Markers().Find(id); }
    NameBoardDistance nameBoard;
    Background2DDesc background2D;
    ScenePostEffectSettings postEffect{};
    std::vector<GroundDesc> grounds;
    std::optional<PlayArea> playArea; // 省略時は ground の Auto から計算
    std::optional<ScenePlacement> player; // type 省略時はゲーム指定の既定キャラクター
    std::vector<ScenePlacement> staticObjects, particles;
    std::vector<ScenePlacement> npcs, companions;
    std::vector<SpawnerDesc> spawners;

    // 読み込み後の外部変更を保存時に検出する。
    std::string sourcePath;
    std::string sourceJson;
    bool newLayout { false };
};

// 読み込み時と同じ検証を行い、外部で変更されていない場合だけ置き換える。
bool SaveSceneLayout(const SceneDesc& scene, const std::string& json);

std::optional<SceneDesc> ParseSceneLayout(const std::string& path, const std::string& json, std::string& error);
std::optional<SceneDesc> LoadSceneDesc(const std::string& path, std::string* error = nullptr);

} // namespace toy::kit
