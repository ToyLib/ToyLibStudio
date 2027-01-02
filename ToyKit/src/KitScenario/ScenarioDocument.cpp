#include "KitScenario/ScenarioDocument.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace toy::kit {

ScenarioDesc ScenarioDocument::Build() const
{
    ScenarioDesc result{eventID, start, {}, staging};
    for (const auto& node : nodes)
    {
        if (node.editorPos && (!std::isfinite((*node.editorPos)[0]) || !std::isfinite((*node.editorPos)[1])))
        {
            throw std::invalid_argument("Invalid editorPos: " + node.id);
        }
        if (!result.lines.emplace(node.id, node).second)
        {
            throw std::runtime_error("Duplicate scenario node: " + node.id);
        }
    }
    result.Validate();
    return result;
}

int ScenarioDocument::Find(const std::string& id) const
{
    for (int i = 0; i < static_cast<int>(nodes.size()); ++i)
    {
        if (nodes[i].id == id)
        {
            return i;
        }
    }
    return -1;
}

int ScenarioDocument::Add()
{
    int n = 1;
    while (Find("node" + std::to_string(n)) >= 0)
    {
        ++n;
    }
    auto& node = nodes.emplace_back();
    node.id = "node" + std::to_string(n);
    node.routes.emplace_back();
    return static_cast<int>(nodes.size()) - 1;
}

void ScenarioDocument::Rename(int index, const std::string& id)
{
    auto& current = nodes.at(index).id;
    if (current == id)
    {
        return;
    }
    if (id.empty() || Find(id) >= 0)
    {
        throw std::runtime_error("Enter a unique, non-empty node ID.");
    }
    if (start == current)
    {
        start = id;
    }
    for (auto& node : nodes)
    {
        for (auto& route : node.routes)
        {
            if (route.next == current)
            {
                route.next = id;
            }
        }
    }
    current = id;
}

void ScenarioDocument::Remove(int index)
{
    const auto id = nodes.at(index).id;
    if (start == id)
    {
        throw std::runtime_error("Set another start node first.");
    }
    for (const auto& node : nodes)
    {
        if (node.id == id)
        {
            continue;
        }
        for (const auto& route : node.routes)
        {
            if (route.next == id)
            {
                throw std::runtime_error("Disconnect the link from " + node.id + " first.");
            }
        }
    }
    nodes.erase(nodes.begin() + index);
}

void ScenarioDocument::AddChoice(int index)
{
    auto& node = nodes.at(index);
    if (!node.choices.empty())
    {
        node.routes.emplace_back();
    }
    node.choices.emplace_back();
}

void ScenarioDocument::MoveChoiceUp(int index, int choice)
{
    auto& node = nodes.at(index);
    auto& choices = node.choices;
    choices.at(choice).swap(choices.at(choice - 1));
    std::swap(node.routes.at(choice), node.routes.at(choice - 1));
    const int selected = node.defaultChoice;
    if (selected == choice)
    {
        node.defaultChoice = choice - 1;
    }
    else if (selected == choice - 1)
    {
        node.defaultChoice = choice;
    }
}

void ScenarioDocument::RemoveChoice(int index, int choice)
{
    auto& node = nodes.at(index);
    auto& choices = node.choices;
    if (choice < 0 || static_cast<size_t>(choice) >= choices.size())
    {
        throw std::out_of_range("Invalid choice");
    }
    choices.erase(choices.begin() + choice);
    if (!choices.empty())
    {
        node.routes.erase(node.routes.begin() + choice);
    }
    if (node.defaultChoice == choice)
    {
        node.defaultChoice = 0;
    }
    else if (node.defaultChoice > choice)
    {
        --node.defaultChoice;
    }
}

} // namespace toy::kit
