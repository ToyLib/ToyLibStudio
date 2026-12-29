#include "Engine/Developer/DebugWireframeComponent.h"

#include "Engine/Core/Application.h"
#include "Engine/Core/Actor.h"

namespace toy {

DebugWireframeComponent::DebugWireframeComponent(
    Actor* owner,
    int drawOrder,
    VisualLayer layer
)
    : WireframeComponent(owner, drawOrder, layer)
{
}

// デバッグワイヤーが非表示の間は、描画キューへの登録を省く。
void DebugWireframeComponent::GatherRenderItems(RenderQueue& q)
{
    auto* app = GetOwner()->GetApp();
    if (!app)
    {
        return;
    }

    if (!app->AreCollidersVisible())
    {
        return;
    }

    if (mBoxWorld)
    {
        QueueLines(q, GetDrawOrder(), *mBoxWorld);
        return;
    }
    WireframeComponent::GatherRenderItems(q);
}

} // namespace toy
