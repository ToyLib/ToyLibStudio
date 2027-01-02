#pragma once

#include "Document.h"
#include <algorithm>
#include <vector>

namespace studio::assets
{
class NavigationHistory
{
public:
    enum class Action
    {
        Select,
        Back,
        Forward,
        Reload,
        Close
    };

    const Key* Target(Action action) const
    {
        if (action == Action::Back && !mBack.empty())
        {
            return &mBack.back();
        }
        if (action == Action::Forward && !mForward.empty())
        {
            return &mForward.back();
        }
        return nullptr;
    }

    void Commit(Action action, const Key& current, bool hasDocument)
    {
        switch (action)
        {
        case Action::Close:
            std::erase(mBack, current);
            std::erase(mForward, current);
            return;
        case Action::Reload:
            return;
        case Action::Select:
            mForward.clear();
            break;
        case Action::Back:
        case Action::Forward:
            if (!Target(action))
            {
                return;
            }
            (action == Action::Back ? mBack : mForward).pop_back();
            break;
        }
        if (hasDocument)
        {
            (action == Action::Back ? mForward : mBack).push_back(current);
        }
    }

    void Replace(const Key& previous, const Key& next)
    {
        for (auto* stack : {&mBack, &mForward})
        {
            std::replace(stack->begin(), stack->end(), previous, next);
        }
    }

private:
    std::vector<Key> mBack;
    std::vector<Key> mForward;
};
}
