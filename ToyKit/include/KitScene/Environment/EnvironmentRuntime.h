#pragma once

#include "KitScene/Environment/EnvironmentAsset.h"
#include "Utils/Tween.h"
#include "Environment/EnvironmentSystem.h"
#include <functional>
#include <map>
#include <memory>

namespace toy {
class Application;
class Actor;
class StandaloneActor;
class PointLightComponent;
}

namespace toy::kit {

// 照明・時計・空・パーティクルを適用し、終了時に開始前の環境を復元する。
class EnvironmentRuntime
{
public:
    explicit EnvironmentRuntime(Application& app, ScenePostEffect* postEffect = nullptr);
    ~EnvironmentRuntime();
    void SetSettings(EnvironmentAsset asset, float duration = 0.f);
    void SetParticles(ParticleCatalog particles);
    // ゲーム中の一時的な変更も含む。Settings().weather には保存用の設定が残る。
    WeatherType CurrentWeather() const;
    // true は開始時刻も適用する。進行中の時刻を保って照明などを試すときは false を渡す。
    // プレビュー時の天候は保存用の設定と分け、同じ目標なら補間を継続する。
    void Apply(bool setClock, std::optional<WeatherType> previewWeather = {});
    void RestartParticles();
    void UpdateParticles(float deltaTime, const std::string& type = {});
    void Update(float deltaTime);
    const EnvironmentDesc& Settings() const { return mSettings; }
    EnvironmentDesc& Settings() { return mSettings; }
    bool AddLight(const LocalLightDesc& light);
    void RemoveLight(size_t index);
    PointLightComponent* Light(size_t index) const;
    bool Owns(const PointLightComponent* light) const;
    void ApplyLight(size_t index);

private:
    friend class IScene;
    std::function<void(const MeshRendering&)> mSyncMeshRendering;
    Tween mLightBlend{0.f};
    std::map<std::string, float> mPreviousIntensities{};
    ScenePostEffect* mPostEffect{};
    Application& mApp;
    EnvironmentDesc mSettings;
    ParticleCatalog mDefinitions;
    std::optional<EnvironmentSnapshot> mPreviousEnvironment;
    TimeOfDaySystem mPreviousClock;
    EnvironmentDesc mPrevious;
    std::vector<std::unique_ptr<Actor>> mLights;
    std::vector<std::unique_ptr<StandaloneActor>> mParticles;
};

} // namespace toy::kit
