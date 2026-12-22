#pragma once
#include "Utils/MathUtil.h"
#include <array>
#include <memory>
#include <vector>

namespace toy {

//-------------------------------------------------------------
// PointLightData
// ・OpenGL と Vulkan に共通の点光源 1 灯分のデータ。各バックエンドで GPU 用の形式に変換する。
//-------------------------------------------------------------
struct PointLightData
{
    bool operator==(const PointLightData&) const = default;
    Vector3 position  { Vector3::Zero };
    Vector3 color     { Vector3::Zero };
    float   intensity { 0.0f };
    float   constant  { 1.0f };
    float   linear    { 0.0f };
    float   quadratic { 0.0f };
    float   radius    { 100.0f };
    // outerCos < 0 は全方向。
    Vector3 direction { Vector3::Zero };
    float innerCos { 1.0f };
    float outerCos { -1.0f };
    float shadowHalfAngle { 0.f }; // 度。0 は影なし。
};

// カメラごとの描画上限。登録数は制限しない。
inline constexpr int kMaxScenePointLights = 16;
using SelectedLocalLights = std::array<const class PointLightComponent*, kMaxScenePointLights>;

//-------------------------------------------------------------
// SceneLightData
// ・LightingManager::BuildLightData() が返すバックエンド非依存の POD
// ・GL と Vulkan はこの値を各バックエンドのシーン用バッファに詰め替える。
//-------------------------------------------------------------
struct SceneLightData
{
    Vector3 cameraPos    { Vector3::Zero };

    Vector3 ambientColor { Vector3(0.8f, 0.8f, 0.8f) };
    float   sunIntensity { 1.0f };

    Vector3 dirDirection { Vector3::Zero };
    Vector3 dirDiffuse   { Vector3(0.5f, 0.5f, 0.5f) };
    Vector3 dirSpecular  { Vector3(0.5f, 0.5f, 0.5f) };

    float   fogMaxDist   { 100.0f };
    float   fogMinDist   { 0.00001f };
    Vector3 fogColor     { Vector3(0.5f, 0.5f, 0.5f) };

    int  numPointLights  { 0 };
    PointLightData pointLights[kMaxScenePointLights] {};
};

//-------------------------------------------------------------
// DirectionalLight
// ・太陽光（平行光源）を表す構造体
// ・Position → 光の発生点（見かけの位置）
// ・Target   → 光が向かう方向
// ・GetDirection = normalize(Target - Position)
//-------------------------------------------------------------
struct DirectionalLight
{
    bool operator==(const DirectionalLight&) const = default;
    Vector3 Target       { Vector3::Zero };     // 光の向く先
    Vector3 Position     { Vector3::UnitZ };    // 光源の見かけの位置
    Vector3 DiffuseColor { 0.5f, 0.5f, 0.5f }; // 拡散光
    Vector3 SpecColor    { 0.5f, 0.5f, 0.5f }; // 反射光（スペキュラー）

    // 光の方向（正規化済み）
    float ShadowStrength { 1.0f };
    Vector3 GetDirection() const { return Vector3::Normalize(Target - Position); }

    // Position / Target をまとめて設定
    void LookAt(const Vector3& position, const Vector3& target)
    {
        Position = position;
        Target   = target;
    }
    Vector3 GetDiffuseColor() const { return DiffuseColor; }
    Vector3 GetSpecularColor() const { return SpecColor; }
};


//-------------------------------------------------------------
// FogInfo
// ・霧（フォグ）表現のパラメータ
// ・MinDist〜MaxDist で徐々に Color に近づく
//-------------------------------------------------------------
struct FogInfo
{
    bool operator==(const FogInfo&) const = default;
    float MaxDist { 100.0f };          // 完全に霧に包まれる距離
    float MinDist { 0.00001f };        // 霧の開始距離
    Vector3 Color { 0.5f, 0.5f, 0.5f }; // 霧の色
};


//-------------------------------------------------------------
// LightingManager
// ・Directional Light（太陽）
// ・Ambient Light（環境光）
// ・Fog（霧）
//   これらを一元管理し、Shader に渡す役割を持つクラス
//-------------------------------------------------------------
class LightingManager
{
public:
    LightingManager() = default;

    //---------------------------------------------------------
    // 一括設定（構造体丸ごと）
    //---------------------------------------------------------
    
    void SetDirectionalLight(const DirectionalLight& light) { mDirLight = light; }
    const DirectionalLight& GetDirectionalLight() const { return mDirLight; }
    
    // 表示中の空と距離霧だけを切り替える。保存対象の FogInfo は変更しない。
    bool IsAtmosphereEnabled() const { return mAtmosphereEnabled; }
    void SetAtmosphereEnabled(bool enabled) { mAtmosphereEnabled = enabled; }

    void SetFogInfo(const FogInfo& fog) { mFog = fog; }
    const FogInfo& GetFogInfo() const { return mFog; }
    
    
    //---------------------------------------------------------
    // 個別設定（Directional Light）
    //---------------------------------------------------------
    
    void SetLightPosition(const Vector3& pos) { mDirLight.Position = pos; }
    void SetLightTarget(const Vector3& target) { mDirLight.Target = target; }
    
    // Position & Target 同時設定
    void SetLightDirection(const Vector3& pos, const Vector3& target)
    {
        mDirLight.LookAt(pos, target);
    }
    
    void SetLightDiffuseColor(const Vector3& color) { mDirLight.DiffuseColor = color; }
    void SetLightSpecColor(const Vector3& color)    { mDirLight.SpecColor    = color; }
    
    const Vector3& GetLightPosition() const { return mDirLight.Position; }
    
    // 正規化方向
    Vector3 GetLightDirection() const { return mDirLight.GetDirection(); }
    
    
    //---------------------------------------------------------
    // 個別設定（Ambient Light）
    //---------------------------------------------------------
    
    void SetAmbientColor(const Vector3& color) { mAmbientColor = color; }
    const Vector3& GetAmbientColor() { return mAmbientColor; }
    
    
    //---------------------------------------------------------
    // 個別設定（Fog）
    //---------------------------------------------------------
    
    void SetFogMinDist(float min) { mFog.MinDist = min; }
    void SetFogMaxDist(float max) { mFog.MaxDist = max; }
    void SetFogColor(const Vector3& color) { mFog.Color = color; }
    
    float GetFogMinDist() const { return mFog.MinDist; }
    float GetFogMaxDist() const { return mFog.MaxDist; }
    const Vector3& GetFogColor() const { return mFog.Color; }
    
    
    //---------------------------------------------------------
    // 太陽光の強さ（シーンの明度調整などに使用）
    //---------------------------------------------------------
    
    void  SetSunIntensity(const float i) { mSunIntensity = i; }
    float GetSunIntensity() const { return mSunIntensity; }
    
    
    //---------------------------------------------------------
    // バックエンド非依存データ取得
    // ・GL / VK どちらからでも呼べる純粋なデータ収集メソッド
    // ・VK は UpdateSceneUBO_World() からこれを使う
    //---------------------------------------------------------

    // 優先順の非所有参照。未使用の末尾は nullptr。
    SelectedLocalLights SelectLocalLights(const Vector3& camera) const;
    SceneLightData BuildLightData(const Matrix4& viewMatrix) const;

    //---------------------------------------------------------
    // Point Light 管理
    //---------------------------------------------------------
    void RegisterPointLight(class PointLightComponent* light);
    void UnregisterPointLight(class PointLightComponent* light);
    const std::vector<class PointLightComponent*>& GetPointLights() const
    {
        return mPointLights;
    }
    
private:
    //---------------------------------------------------------
    // ライト / フォグ / アンビエント
    //---------------------------------------------------------
    

    DirectionalLight mDirLight      { Vector3::Zero };
    bool mAtmosphereEnabled { true };
    FogInfo          mFog           {};
    Vector3          mAmbientColor  { 0.8f, 0.8f, 0.8f };
    
    float mSunIntensity { 1.0f }; // 太陽の強さ（環境の自動制御中は時間帯で変化）
    
    // ポイントライト
    std::vector<class PointLightComponent*> mPointLights;
};

} // namespace toy
