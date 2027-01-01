// Batch interface for behavior_inventory.py. Never load or execute the project.
#include "LuaAssist.h"
#include "Utils/JsonHelper.h"
#include <iostream>

int main()
{
    try
    {
        const auto sources = nlohmann::json::parse(std::cin);
        auto results = nlohmann::json::object();
        for (const auto& [id, source] : sources.items())
        {
            const auto usage = character_designer::ScanActions(source.get_ref<const std::string&>());
            results[id] = {{"actions", usage.ids}, {"slots", usage.slots}, {"signalSlots", usage.signalSlots},
                           {"dynamicSlotLines", usage.dynamicSlotLines}, {"dynamicLines", usage.dynamicLines},
                           {"annotated", usage.annotated}};
        }
        std::cout << results.dump() << '\n';
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
