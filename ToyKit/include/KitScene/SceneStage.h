#pragma once

#include "KitScene/SceneLayoutDesc.h"
#include "KitTerrain/TerrainDesc.h"
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace toy { class UnlitMeshComponent; class OceanComponent; }

namespace toy::kit {

class IScene;
class Prefab;
using SceneTerrains = std::map<std::string, TerrainDesc>;

// 地形と表示設定の実行時状態。生成した Actor の寿命は IScene に揃える。
class SceneStage
{
public:
    SceneStage(const SceneStage&) = delete;
    SceneStage& operator=(const SceneStage&) = delete;

    void ApplyNameBoardDistance(NameBoardDistance distance);
    bool ApplyBackground(const Background2DDesc& background);
    OceanComponent* FindOcean(const GroundDesc& ground) const;

    Actor* PlacePrimitive(const PrimitiveDesc& desc, const Vector3& position = Vector3::Zero,
                          const Quaternion& rotation = Quaternion::Identity, float scale = 1.f, bool shadow = true);

    // terrain 指定時は解決済みの定義が必須。平面とメッシュは空のマップを渡す。
    // コードで配置した場合は計算した範囲を返す。移動制限への採用は呼び出し側で決める。
    std::optional<PlayArea> PlaceGround(const GroundDesc& desc, const SceneTerrains& terrains);
    const std::optional<PlayArea>& GetTerrainArea() const { return mTerrainArea; }
    const std::optional<PlayArea>& GetPlayArea() const { return mPlayArea; }
    void SetPlayArea(std::optional<PlayArea> area) { mPlayArea = area; }
    void ConstrainToPlayArea(Prefab& prefab) const;
    bool SnapToTerrain(Vector3& position, float offset = 0.f) const;
    Vector3 TerrainPoint(float x, float z, float offset = 0.f) const;
    void CreatePlayAreaBoundary(const Vector3& color, bool followPlayer = true);
    void UpdatePlayAreaBoundary(const Vector3& observerPosition);

private:
    friend class IScene;
    explicit SceneStage(IScene& scene) : mScene(scene) {}
    void ApplyLayout(const SceneLayoutDesc& layout, const SceneTerrains& terrains);
    void Release();
    void FollowBoundaryPlayer(const Prefab* player);
    std::optional<PlayArea> PlaceGrounds(std::span<const GroundDesc> grounds, const SceneTerrains& terrains, bool bindPreview);

    IScene& mScene;
    NameBoardDistance mNameBoard;
    class StageBackgroundSprite* mStageBackground = nullptr;
    bool mHasGround = false;
    std::optional<PlayArea> mTerrainArea, mPlayArea;
    bool mFollowPlayer = false;
    struct PlayAreaBoundarySection
    {
        UnlitMeshComponent* mesh;
        Vector3 start;
        Vector3 end;
    };
    std::vector<PlayAreaBoundarySection> mPlayAreaBoundary;
};

} // namespace toy::kit
