#pragma once

#include "KitBehavior/IAgent.h"
#include <memory>
#include <optional>
#include <utility>

namespace toy::kit {

// 生成関数やシーンが、本体の型を保ったまま Agent を受け渡すための型。
template<class TPrefab>
class TypedAgent : public IAgent
{
public:
    virtual TPrefab& GetBody() override = 0;
    virtual const TPrefab& GetBody() const override = 0;
};

// OnStart で初期位置を参照する行動には、生成時にこの配置を渡す。
struct AgentPlacement
{
    Vector3 position { Vector3::Zero };
    Quaternion rotation { Quaternion::Identity };
    std::optional<float> scale {};
};

} // namespace toy::kit
