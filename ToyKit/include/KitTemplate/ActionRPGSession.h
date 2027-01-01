#pragma once

#include "KitCore/Flow/GameFlow.h"
#include "KitGameplay/Item/Inventory.h"

namespace toy::kit
{
// ゲームごとに進行型を指定し、各シーンに同じ所持品と進行を渡す。
template<class Story>
struct ActionRPGSession
{
    std::shared_ptr<Inventory> inventory;
    std::shared_ptr<Story> progress;
    std::shared_ptr<void> sceneEvents;

    void Start(GameFlow& flow, std::shared_ptr<const ItemCatalog> catalog, std::string title = {})
    {
        sceneEvents.reset();
        inventory = std::make_shared<Inventory>(std::move(catalog));
        progress = std::make_shared<Story>();
        if (!title.empty())
        {
            sceneEvents = flow.SubscribeSceneEvents([&flow, title, items = inventory, story = progress](GameFlow::SceneEvent event)
            {
                if (event == GameFlow::SceneEvent::Ready && flow.CurrentRegisteredID() == title)
                {
                    items->Clear();
                    *story = Story{};
                }
            });
        }
    }

    template<class Scene>
    void RegisterField(GameFlow& flow, const std::string& id) const
    {
        if (!inventory || !progress)
        {
            throw std::logic_error("Start the RPG session before registering fields");
        }
        const bool added = flow.RegisterScene(id, [id, items = inventory, story = progress]()
        {
            if constexpr (std::is_constructible_v<Scene, std::string, decltype(items), decltype(story)>)
            {
                return std::make_unique<Scene>(id, items, story);
            }
            else
            {
                return std::make_unique<Scene>(items, story);
            }
        });
        if (!added)
        {
            throw std::invalid_argument("Cannot register field " + id);
        }
    }
};
}
