#include "KitProjectile/FlightDesc.h"
#include "Utils/JsonHelper.h"
#include "../JsonKeys.h"
#include <fstream>
#include <cmath>

namespace toy::kit {
using Json = nlohmann::json;

ProjectileBehavior FlightDesc::Individual() const
{
    return individualLua.empty() ? ProjectileBehavior{} : LuaProjectileBehavior(individualLua);
}

GroupBehavior FlightDesc::Group() const
{
    return GroupBehavior(orbit.value(), motion.speed, groupLua.empty() ? ProjectileBehavior{} : LuaProjectileBehavior(groupLua));
}

static void Validate(const FlightDesc& d)
{
    if (d.particle.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos)
        throw std::invalid_argument("Invalid particle ID");
    const auto& m = d.motion;
    if (!std::isfinite(m.speed + m.chargeSec + m.homingRate + d.flightSec) ||
        m.speed < 0 || m.chargeSec < 0 || m.homingRate < 0 || d.flightSec <= 0 ||
        (d.orbit && m.chargeSec != 0) || (!d.orbit && !d.groupLua.empty()))
        throw std::invalid_argument("Invalid flight settings (orbit requires zero charge)");
    if (d.orbit) d.Group();
    d.Individual();
}

std::string FlightJson(const FlightDesc& d)
{
    Validate(d);
    Json j{{"format","ToyKit.Flight.1"},{"speed",d.motion.speed},{"chargeSec",d.motion.chargeSec},
           {"homingRate",d.motion.homingRate},{"flightSec",d.flightSec}};
    if (!d.particle.empty()) j["particle"] = d.particle;
    if (!d.individualLua.empty()) j["individualLua"] = d.individualLua;
    if (d.orbit)
    {
        const auto& o = *d.orbit;
        j["orbit"] = {{"count",o.count},{"radius",o.radius},{"orbitSec",o.orbitSec},{"intervalSec",o.intervalSec},
                      {"startDeg",o.startDeg},{"arcDeg",o.arcDeg},{"radial",o.radial}};
        if (!d.groupLua.empty()) j["groupLua"] = d.groupLua;
    }
    return j.dump(2);
}

FlightDesc ReadFlight(const std::filesystem::path& file)
{
    std::ifstream input(file);
    const auto j = Json::parse(input);
    detail::CheckKeys(j, {"format","particle","speed","chargeSec","homingRate","flightSec","individualLua","groupLua","orbit"});
    if (j.at("format") != "ToyKit.Flight.1") throw std::invalid_argument("Unknown flight format");
    FlightDesc d;
    d.particle = j.value("particle", "");
    d.motion = {j.at("speed").get<float>(), j.at("chargeSec").get<float>(), j.at("homingRate").get<float>()};
    d.flightSec = j.at("flightSec").get<float>();
    d.individualLua = j.value("individualLua", "");
    d.groupLua = j.value("groupLua", "");
    if (j.contains("orbit"))
    {
        const auto& o = j.at("orbit");
        detail::CheckKeys(o, {"count","radius","orbitSec","intervalSec","startDeg","arcDeg","radial"});
        if (!o.at("count").is_number_integer() || o.at("count") < 1 || o.at("count") > 4096)
            throw std::invalid_argument("Invalid projectile count");
        d.orbit = OrbitDesc{o.at("count").get<int>(), o.at("radius").get<float>(),
                            o.at("orbitSec").get<float>(), o.at("intervalSec").get<float>(),
                            o.value("startDeg",0.f), o.value("arcDeg",360.f), o.value("radial",false)};
    }
    Validate(d);
    return d;
}

void SaveFlight(const std::filesystem::path& file, const FlightDesc& d, const std::string& original)
{
    const auto data = Json::parse(FlightJson(d));
    std::filesystem::create_directories(file.parent_path());
    if (original.empty() ? !JsonHelper::CreateNewFile(file, data)
                         : original != FlightJson(ReadFlight(file)) || !JsonHelper::ReplaceWithBackup(file, data))
        throw std::runtime_error("Cannot save flight. Check for external changes.");
}
}
