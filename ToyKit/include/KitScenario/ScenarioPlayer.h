#pragma once

#include "KitScenario/ScenarioDesc.h"
#include <functional>
#include <memory>
#include <utility>

namespace toy { class MessageBoxActor; }

namespace toy::kit {

class EventBus;

// シーンが所有し、再生中は選択肢リストを接続したボックスと共に生存させる。
class ScenarioPlayer
{
public:
    ScenarioPlayer() = default;
    ScenarioPlayer(const ScenarioPlayer&) = delete;
    ScenarioPlayer& operator=(const ScenarioPlayer&) = delete;

    using OnEnd = std::function<void()>;
    using Defer = std::function<void(OnEnd)>;
    using OnCamera = std::function<void(const ScenarioCamera&)>;
    using OnEnvironment = std::function<bool(const std::string&, float)>;
    // 通常行は 0、選択肢は選択した行番号を返す。古い行の通知は無効になる。
    using Decide = std::function<void(int)>;
    using Present = std::function<void(const ScenarioLine&, Decide)>;
    static Present MessageBox(toy::MessageBoxActor& box);
    void Play(EventBus& bus, Present present, ScenarioDesc scenario, OnEnd onEnd,
              OnCamera onCamera = {}, OnEnvironment onEnvironment = {}, Defer defer = {});
    // 決定通知を無効化する。画面を閉じる場合はこの後に Close() を呼ぶ。
    void Cancel();
    bool IsWaiting() const { return mPending != nullptr; }
    void Play(EventBus& bus, toy::MessageBoxActor& box, ScenarioDesc scenario, OnEnd onEnd,
              OnCamera onCamera = {}, OnEnvironment onEnvironment = {});

private:
    void Show(EventBus& bus, const std::string& id, std::optional<ScenarioSelection> selection = {});
    void Advance(EventBus& bus, const std::string& id, int index);

    ScenarioDesc mScenario;
    Present mPresent;
    std::shared_ptr<Decide> mPending;
    std::function<void(ScenarioSelection)> mOnEnd;
    OnCamera mOnCamera;
    OnEnvironment mOnEnvironment;
};

} // namespace toy::kit
