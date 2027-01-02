#include "KitEvent/EventDocument.h"
#include "KitScenario/ScenarioPlayer.h"
#include "KitEvent/EventBus.h"
#include "KitEvent/StandardEvents.h"
#include "UI/MessageBoxActor.h"
#include "Utils/Log.h"
#include <stdexcept>

namespace toy::kit {

void ScenarioPlayer::Play(EventBus& bus, toy::MessageBoxActor& box, ScenarioDesc scenario, OnEnd onEnd,
                          OnCamera onCamera, OnEnvironment onEnvironment)
{
    Play(bus, MessageBox(box), std::move(scenario), std::move(onEnd), std::move(onCamera), std::move(onEnvironment));
}

ScenarioPlayer::Present ScenarioPlayer::MessageBox(toy::MessageBoxActor& box)
{
    return [&box](const ScenarioLine& line, Decide decide) {
        if (line.choices.empty())
        {
            box.Show(line.Message(), [decide = std::move(decide)] { decide(0); });
        }
        else
        {
            box.ShowWithChoices(line.Message(), line.choices, std::move(decide), line.defaultChoice);
        }
    };
}

void ScenarioPlayer::Cancel()
{
    mPending.reset();
    mPresent = {};
    mOnEnd = {};
    mOnCamera = {};
    mOnEnvironment = {};
}

void ScenarioPlayer::Play(EventBus& bus, Present present, ScenarioDesc scenario, OnEnd onEnd,
                          OnCamera onCamera, OnEnvironment onEnvironment, Defer defer)
{
    scenario.Validate();
    ValidateEventReferences(bus.Registry(), scenario);
    Cancel();
    mPresent = std::move(present);
    mScenario = std::move(scenario);
    mOnEnd = [&bus, id = mScenario.eventID, done = std::move(onEnd), defer = std::move(defer)](ScenarioSelection selection)
    {
        auto trace = std::make_shared<const ScenarioTrace>(ScenarioTrace{id, selection.lineID, std::move(selection)});
        auto finish = [&bus, trace, done]
        {
            auto finished = bus.Registry().Make(Events::Scenario::Finished, {{"eventID", trace->eventID}});
            finished.scenario = trace;
            bus.EmitSignal(std::move(finished));
            if (const auto& emission = trace->selection->route.emission)
            {
                auto event = bus.Registry().Make(*emission);
                event.scenario = trace;
                bus.EmitSignal(std::move(event));
            }
            if (done)
            {
                done();
            }
        };
        if (defer)
        {
            defer(std::move(finish));
        }
        else
        {
            finish();
        }
    };
    mOnCamera = std::move(onCamera);
    mOnEnvironment = std::move(onEnvironment);
    auto started = bus.Registry().Make(Events::Scenario::Started, {{"eventID", mScenario.eventID}});
    started.scenario = std::make_shared<const ScenarioTrace>(ScenarioTrace{mScenario.eventID, mScenario.start});
    bus.EmitSignal(std::move(started));
    Show(bus, mScenario.start);
}

void ScenarioPlayer::Show(EventBus& bus, const std::string& id, std::optional<ScenarioSelection> selection)
{
    // 行の表示前に環境と視点を切り替える。環境の切り替え失敗は記録し、会話は続行する。
    const auto& line = mScenario.lines.at(id);
    if (line.environment && mOnEnvironment && !mOnEnvironment(*line.environment, line.environmentDuration))
    {
        toy::LogError("Scenario %s / %s: cannot switch environment to %s",
                      mScenario.eventID.c_str(), id.c_str(), line.environment->c_str());
    }
    if (line.camera && mOnCamera)
    {
        mOnCamera(*line.camera);
    }
    // Hide() も通常の決定通知を送る。中断・再生し直し・二重決定では行を進めない。
    mPending = std::make_shared<Decide>([this, &bus, id](int index)
    {
        mPending.reset();
        Advance(bus, id, index);
    });
    auto shown = bus.Registry().Make(Events::Scenario::LineShown, {{"eventID", mScenario.eventID}, {"lineId", id}});
    shown.scenario = std::make_shared<const ScenarioTrace>(ScenarioTrace{mScenario.eventID, id, std::move(selection)});
    bus.EmitSignal(std::move(shown));
    mPresent(line, [pending = std::weak_ptr(mPending)](int index) {
        if (auto decide = pending.lock(); decide && *decide)
        {
            auto once = std::exchange(*decide, {});
            once(index);
        }
    });
}

void ScenarioPlayer::Advance(EventBus& bus, const std::string& id, int index)
{
    const auto& line = mScenario.lines.at(id);
    const auto& route = line.routes.at(index);
    if (!route.next.empty() && line.choices.empty())
    {
        Show(bus, route.next);
        return;
    }
    ScenarioSelection selection{id, index, {}, route};
    if (!line.choices.empty())
    {
        selection.choice = line.choices.at(index);
    }
    if (!route.next.empty())
    {
        Show(bus, route.next, std::move(selection));
        return;
    }
    mOnCamera = {};
    mOnEnvironment = {};
    // 終了通知から別の会話が始まっても、今回の終了処理がその状態を上書きしないようにする。
    auto done = std::move(mOnEnd);
    if (done)
    {
        done(std::move(selection));
    }
}

} // namespace toy::kit
