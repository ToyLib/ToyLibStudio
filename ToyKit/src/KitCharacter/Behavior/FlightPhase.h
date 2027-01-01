#pragma once

namespace toy::kit::runtime
{
// Lua の ToyKit.Utilities.Flight に公開する状態値。
enum class FlightPhase
{
    Grounded, Adjusting, AtAltitude, Descending
};
}
