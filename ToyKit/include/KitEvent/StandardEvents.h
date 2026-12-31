#pragma once
#include "KitEvent/EventDesc.h"
#include <span>

namespace toy::kit {
namespace Events {
namespace Interaction {
inline constexpr char Activated[] = "Interaction.Activated";
}
namespace Attack {
inline constexpr char Hit[] = "Attack.Hit";
}
namespace Character {
inline constexpr char Greeted[] = "Character.Greeted";
inline constexpr char ExitRequested[] = "Character.ExitRequested";
inline constexpr char Exited[] = "Character.Exited";
inline constexpr char Died[] = "Character.Died";
inline constexpr char Damaged[] = "Character.Damaged";
}
namespace Status {
inline constexpr char HPChanged[] = "Status.HPChanged";
}
namespace Skill {
inline constexpr char Used[] = "Skill.Used";
}
namespace Item {
inline constexpr char Used[] = "Item.Used";
inline constexpr char Collected[] = "Item.Collected";
}
namespace Inventory {
inline constexpr char Changed[] = "Inventory.Changed";
inline constexpr char Full[] = "Inventory.Full";
}
namespace Phase {
inline constexpr char ScreenFinished[] = "Phase.ScreenFinished";
inline constexpr char Entered[] = "Phase.Entered";
inline constexpr char Exited[] = "Phase.Exited";
}
namespace Scene {
inline constexpr char Entered[] = "Scene.Entered";
inline constexpr char Exited[] = "Scene.Exited";
}
namespace Scenario {
inline constexpr char LineShown[] = "Scenario.LineShown";
inline constexpr char Started[] = "Scenario.Started";
inline constexpr char Finished[] = "Scenario.Finished";
}
} // namespace Events

std::span<const EventDesc> StandardEvents();
} // namespace toy::kit
