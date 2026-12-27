#pragma once

#include "KitCharacter/CharacterDesc.h"
#include "Utils/MathUtil.h"
#include "Physics/ColliderFlags.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace toy::kit {

class Character;

// 作品が個体値から組み立てる読み取り専用の状態。HP を持たない個体は nullopt。
struct CharacterStatus
{
    int hp;
    int maxHp;
    bool defeated;
    bool despawnOnDeath;
};

struct CharacterStatusRules
{
    std::optional<CharacterStatus> (*read)(const IntParameters&) { nullptr };
    void (*initialize)(Character&) { nullptr };
};

//=============================================================================
// CharacterCreateInfo
//  Character の生成設定。モデルと当たり判定に加え、移動、カメラ、索敵の有効化を指定する。
//=============================================================================
struct CharacterCreateInfo
{
    // 操作を持たない表示用キャラクターには移動とカメラを生成しない。
    enum class Control { None, Player, Agent };
    Control control { Control::None };
    float turnSpeedDegPerSec { DefaultTurnSpeedDegPerSec };

    // メッシュ
    std::string definitionId;
    std::string model;
    IntParameters parameters;
    std::vector<CharacterMarker> markers;
    std::vector<CharacterLightDesc> lights;
    bool        isRightHanded { false }; // 右手座標系モデル対応（GetMesh に渡す）
    int         meshDrawOrder { 100 };
    float       scale         { 1.0f };
    float       yawOffsetDeg  { 0.0f };
    bool        toonRender    { false };
    float       contourFactor { 1.0f };
    Vector3     contourColor  { 0.2f, 0.2f, 0.2f };
    Vector3     meshOffset    { Vector3::Zero };

    // ルートモーションを打ち消したいボーン名（空なら何もしない）
    std::string cancelRootTranslationBone;
    int idleClip = -1; // ポーズ中の演出用。未設定なら元の姿勢を保つ。

    // コライダー
    // Offset は元モデルの単位（scale が掛かる）。Collider の Scale は掛からない。
    Vector3  colliderOffset { Vector3::Zero };
    Vector3  colliderScale  { Vector3::One };
    uint32_t colliderFlags  { 0 };

    // 近接攻撃用コライダー（本体コライダーとは別。使うキャラ（Player等）だけ true にする）
    bool    enableAttackCollider { false };
    Vector3 attackColliderOffset { Vector3::Zero };
    Vector3 attackColliderScale  { Vector3::One };
    toy::Knockback knockback;
    IntParameters hitParameters;

    // 重力（GravityComponent 自体の既定値と揃えてある）
    bool  useGravity       { true };
    bool invulnerableDuringAttack { false };
    Vector3 invulnerableGlowColor { 0, 0, 0 };
    bool  enableGroundPose { false };
    float gravityAccel     { -60.0f };
    float jumpSpeed        { 22.0f };

    //-------------------------------------------------------------------
    // ロックオン戦闘（Free/Locked切換え・追従カメラ・索敵）
    //  プレイヤーが操作する Character だけ true にする。
    //  NPC の Character（索敵/追跡は Game Logic 側の AI が行う）では false のまま。
    //-------------------------------------------------------------------
    bool enableLockOnCombat        { false };
    bool preferNearestLockOnTarget { false };
    bool autoRetargetOnDefeat      { false }; // 撃破時に限り、攻撃終了後に生存中の候補を選び直す

    float lockBreakDist    { 35.0f };
    float lockLostGraceSec { 0.7f };

    bool freezeCameraYInAir  { true };
    bool orbitWallCollision  { true };
    bool followWallCollision { false };

    // 足音（空文字なら無効）
    std::string footstepSound;
    float       footstepVolume { 1.0f };

    // 名前ビルボード（空文字なら非表示。fontPath はゲーム側アセットなので必ず指定する）
    std::string displayName;
    bool        showHpOnNameBoard { true }; // false: HP があっても名前だけを表示する
    std::string fontPath          { "" };
    int         fontSize          { 40 };
    float       nameYOffset       { 4.0f };
    bool useSceneNameBoard        { true };
    float nameMaxDistance         { 0.0f }; // 0: 常時表示
    float nameFadeDistance        { 0.0f }; // 最大距離の手前でフェードする幅
    Vector3     nameColor         { 1.0f, 0.0f, 0.0f };

    // ターゲット表示スプライト（空文字なら非表示）
    std::string candidateTexture;
    std::string lockedTexture;
    bool fitToGroundPlane { true };

    // アンビエントサウンド（空文字なら無効。唸り声など常時ループ再生）
    std::string ambientSound;
    float       ambientSoundVolume { 1.0f };

    // 常時表示テキスト（空文字なら非表示。吹き出し等。speechFontPath はゲーム側アセットなので必ず指定する）
    std::string speechText;
    std::string speechFontPath { "" };
    int         speechFontSize { 50 };
    Vector3     speechColor    { 1.0f, 1.0f, 1.0f };

    // Prefab の視界センサー。Character はロックオン時もこの設定を使う。
    // 追跡や逃走を視認から始める場合は、対象のコライダーが visionFilter を通るように設定する。
    bool     enableVision     { false };
    float    visionFovDeg     { VisionDesc{}.fov };
    float    visionMaxDist    { VisionDesc{}.distance };
    float    visionNearDist   { VisionDesc{}.nearDistance };
    toy::ColliderFilter visionFilter {};
    bool     visionRequireLOS { VisionDesc{}.requireLOS };
};

} // namespace toy::kit
