#pragma once
#include "KitParticle/ParticleDefinition.h"

#include "Environment/EnvironmentState.h"
#include "Environment/SpaceDomeComponent.h"
#include "Render/LightingManager.h"
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace toy {

class Actor; class StandaloneActor;
class Application;
}

namespace toy::kit {

// シーンに保存する点光源 1 灯分の設定。光源の値を残したまま enabled で点灯を切り替える。
struct EnvironmentLight
{
    bool operator==(const EnvironmentLight&) const = default;
    std::string name    { "Point light" };
    bool enabled        { true };
    PointLightData data { Vector3::Zero, Vector3(1, 1, 1), 3, 1, 0.09f, 0.032f, 28 };
};

using SkyType = SkyMode;
inline constexpr const char* SkyNames[] = {"None", "Weather", "Space"};

struct TimeDesc
{
    bool operator==(const TimeDesc&) const = default;
    int hour { 12 };
    int minute { 0 };
    float scale { 60 };
    bool running { true };
    // true は日付・秒まで復元する。false は時刻を引き継ぐ。速度と進行の有無は常に復元する。
    bool restoreOnExit { false };
};

struct WeatherDesc
{
    bool operator==(const WeatherDesc&) const = default;
    WeatherType type { WeatherType::CLEAR };
    float intensity { 1.f };
    bool overlay { true };
};

struct LightingDesc
{
    bool operator==(const LightingDesc&) const = default;
    // 自動制御中も手動設定は変更せず、自動制御を解除したときに復元する。
    std::optional<bool> automatic; // 未指定なら空の種類に追従する。
    DirectionalLight sun;
    float intensity { 1 };
    Vector3 ambient { 0.5f, 0.5f, 0.5f };
    std::vector<EnvironmentLight> pointLights;
};

struct FogDesc
{
    bool operator==(const FogDesc&) const = default;
    FogInfo base; // 保存する基準距離。倍率は描画に渡すときだけ適用する。
    float distanceScale { 1.f };
    bool weatherEnabled { false };
};

struct EnvironmentDesc
{
    bool operator==(const EnvironmentDesc&) const = default;
    TimeDesc time;
    WeatherDesc weather;
    SkyType sky { SkyType::Weather };
    SpaceDomeSettings space;
    LightingDesc lighting;
    FogDesc fog;
    std::vector<ParticleRef> particles;

    bool ResolveAutomaticLighting() const
    {
        return lighting.automatic.value_or(sky == SkyType::Weather);
    }

    float FogFactor(WeatherType type) const;
    float FogFar(WeatherType type) const;
};

EnvironmentDesc ParseEnvironment(const std::string& json);
std::string EnvironmentJson(const EnvironmentDesc& desc);

inline constexpr const char* WeatherNames[] = {"SIMPLE", "CLEAR", "CLOUDY", "RAIN", "STORM", "SNOW"};

//=============================================================================
// SceneEnvironment
//  シーンの照明、空、天候を管理する。
//  保存する光源はシーンに固定したものに限り、移動するエフェクトの光源は含めない。
//=============================================================================
class SceneEnvironment
{
public:
    SceneEnvironment(Application& app, std::string path, const std::string& sceneID = {});
    ~SceneEnvironment();
    // Default は既存の Environment.json。追加分は同じシーンの Environments/ に保存する。
    bool SupportsPresets() const { return !mSceneID.empty(); }
    const std::string& PresetID() const { return mPresetID; }
    std::vector<std::string> Presets() const;
    static std::vector<std::string> ListPresets(const std::string& assets, const std::string& sceneID);
    bool CreatePreset(const std::string& id);
    bool SwitchPreset(const std::string& id);
    bool HasUnsavedChanges() const { return mSettings != mSaved; }
    bool Reload();
    bool Save();
    // Assets からの相対パス。既存のファイルは上書きしない。
    bool SaveAs(const std::string& relativePath, bool useAsCurrent = true);
    void Reset();
    // ゲーム中の一時的な変更も含む。Settings().weather には保存用の設定が残る。
    WeatherType CurrentWeather() const;
    // true は開始時刻も適用する。進行中の時刻を保って照明などを試すときは false を渡す。
    void Apply(bool setClock);
    void RestartParticles();
    void UpdateParticles(float deltaTime, const std::string& type = {});
    void Update(float deltaTime);
    const EnvironmentDesc& Settings() const { return mSettings; }
    EnvironmentDesc& Settings() { return mSettings; }
    bool IsCodeDefined() const { return mCodeDefined; }
    const std::string& Path() const { return mPath; }
    bool AddLight(const EnvironmentLight& light);
    void RemoveLight(size_t index);
    PointLightComponent* Light(size_t index) const;
    bool Owns(const PointLightComponent* light) const;
    void ApplyLight(size_t index);

private:
    friend class IScene;
    void InitFromCode(EnvironmentDesc settings);
    bool mCodeDefined = false;
    Application& mApp;
    bool LoadFile(const std::string& path);
    std::string mSceneID;
    std::string mDefaultPath;
    std::optional<EnvironmentDesc> mInitial;
    std::string mPresetID = "Default";
    std::string mPath;
    std::string mSource;
    EnvironmentDesc mSettings;
    EnvironmentDesc mSaved;
    std::optional<EnvironmentSettings> mPreviousEnvironment;
    TimeOfDaySystem mPreviousClock;
    EnvironmentDesc mPrevious;
    std::vector<std::unique_ptr<Actor>> mLights;
    std::vector<std::unique_ptr<StandaloneActor>> mParticles;
};

} // namespace toy::kit
