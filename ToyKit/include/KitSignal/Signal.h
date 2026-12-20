#pragma once

#include <functional>
#include <memory>
#include <algorithm>
#include <vector>

namespace toy::kit {

//=============================================================================
// Signal<TEvent>
//  Prefab が発生したイベントを通知し、ゲーム側が Connect() で処理を登録する。
//  Emit() は登録順に同期実行する。通知中は同じ Signal への追加登録や破棄を避ける。
//=============================================================================
template<typename TEvent>
class Signal
{
public:
    using Handler = std::function<void(const TEvent&)>;

    // ハンドラは Signal が保持する。参照で捕捉する変数の寿命に注意。
    void Connect(Handler handler) { mHandlers.push_back({std::move(handler), {}}); }

    // 戻り値の最後の所有者が手放すと解除される。通知中の解除でも列は変更しない。
    [[nodiscard]] std::shared_ptr<void> Subscribe(Handler handler)
    {
        std::erase_if(mHandlers, [](const auto& entry) { return !entry.permanent && entry.scoped.expired(); });
        auto subscription = std::make_shared<Handler>(std::move(handler));
        mHandlers.push_back({{}, subscription});
        return subscription;
    }

    // イベントをキューに積まず、その場で全ハンドラに同じ参照を渡す。
    // 後のフレームで使う値は、ハンドラが戻る前にコピーしておく。
    void Emit(const TEvent& e) const
    {
        for (const auto& h : mHandlers)
        {
            if (h.permanent)
            {
                h.permanent(e);
            }
            else if (auto scoped = h.scoped.lock(); scoped && *scoped)
            {
                (*scoped)(e);
            }
        }
    }

private:
    struct Entry
    {
        Handler permanent;
        std::weak_ptr<Handler> scoped;
    };
    std::vector<Entry> mHandlers;
};

} // namespace toy::kit
