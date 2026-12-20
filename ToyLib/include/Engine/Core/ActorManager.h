#pragma once
#include <type_traits>
#include <typeindex>

#include "Engine/Core/Actor.h"
#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

namespace toy {

class Application;

//=============================================================================
// ActorManager
//  Actor の生成から回収までを管理する。更新中に生成した Actor は Finalize() で合流する。
//  Destroy() は破棄を予約し、実際の回収は更新処理を抜けてから行う。
//=============================================================================
class ActorManager
{
public:
    explicit ActorManager(Application* app) : mApp(app) {}
    ActorManager(const ActorManager&) = delete;
    ActorManager& operator=(const ActorManager&) = delete;

    // 所有権は Manager に残る。長期参照には Actor::GetHandle() を使う。
    template<class T, class... Args>
    T* Create(Args&&... args)
    {
        static_assert(!std::is_same_v<T, StandaloneActor>, "StandaloneActor is ticked by its owner");
        auto actor = std::make_unique<T>(mApp, std::forward<Args>(args)...);
        auto* result = actor.get();
        Add(std::move(actor));
        return result;
    }

    void Destroy(Actor* actor);
    std::size_t GetCount() const { return mActors.size(); }

    // 診断時だけ作る読み取り用のコピー。回収後も Actor や Component を参照しない。
    struct ComponentInfo
    {
        std::type_index type;
        int order;
        bool tickEnabled;
    };
    struct ActorInfo
    {
        std::string id;
        std::type_index type;
        Actor::State state;
        bool pending;
        Vector3 position;
        Quaternion rotation;
        float scale;
        std::vector<ComponentInfo> components;
    };
    std::vector<ActorInfo> Inspect() const;

    // 診断パネルでは対象の個体だけを選択し、次のフレームで再解決する。
    template<class T>
    std::vector<ActorHandle> ActorsWith() const
    {
        std::vector<ActorHandle> matches;
        for (const auto& actor : mActors)
        {
            if (actor && actor->GetState() != Actor::State::Dead && actor->GetComponent<T>())
            {
                matches.push_back(actor->GetHandle());
            }
        }
        return matches;
    }

    // フレーム進行は Application が担当する。Actor のコールバックからは呼ばない。
    void ProcessInput(const InputState& state, bool uiCaptured);
    void Update(float deltaTime, bool uiPaused, float environmentDt = 0.f);
    void Finalize();

private:
    friend class Application;
    void ApplyScreenLayouts();
    void Clear();
    void Add(std::unique_ptr<Actor> actor);

    Application* mApp;
    std::vector<std::unique_ptr<Actor>> mActors;
    std::vector<std::unique_ptr<Actor>> mPendingActors;
    bool mUpdating { false };
};

} // namespace toy
