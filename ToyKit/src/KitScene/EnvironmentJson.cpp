#include "EnvironmentJson.h"
#include "../JsonKeys.h"
#include "KitParticle/ParticleJson.h"
#include "KitStudio/StudioPaths.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace toy::kit {

namespace {
using Json = nlohmann::json;

void Require(bool valid, const char* key)
{
    if (!valid)
    {
        throw std::invalid_argument(key);
    }
}

float Number(const Json& value)
{
    Require(value.is_number(), "expected number");
    return value.get<float>();
}

Vector3 ReadVector(const Json& v)
{
    Require(v.is_array() && v.size() == 3, "expected 3 numbers");
    return Vector3(Number(v[0]), Number(v[1]), Number(v[2]));
}

} // namespace

// データの入力元にかかわらず、描画や時計に渡す前に値の範囲を確認する。
void detail::ValidateEnvironment(const EnvironmentDesc& d)
{
    auto range = [](float value, float low, float high) {
        return std::isfinite(value) && low <= value && value <= high;
    };
    auto positive = [](float v) { return std::isfinite(v) && v >= 0; };
    auto vector = [](const Vector3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); };
    auto color = [&](const Vector3& v) { return positive(v.x) && positive(v.y) && positive(v.z); };
    Require(d.time.hour >= 0 && d.time.hour < 24 && d.time.minute >= 0 && d.time.minute < 60, "time");
    Require(range(d.time.scale, 0, 86400), "time.scale");
    Require(static_cast<size_t>(d.weather.type) < std::size(WeatherNames) && range(d.weather.intensity, 0, 1), "weather");
    Require(static_cast<size_t>(d.sky) < std::size(SkyNames), "sky");
    Require(range(d.space.starDensity, 0, 1) && range(d.space.starBrightness, 0, 5) &&
            range(d.space.nebulaStrength, 0, 3) && range(d.space.rotationSpeed, -1, 1), "sky");
    const auto& sun = d.lighting.sun;
    Require(vector(sun.Position) && vector(sun.Target) && sun.Position != sun.Target,
            "directional position equals target");
    Require(color(sun.DiffuseColor) && color(sun.SpecColor) && positive(d.lighting.intensity) &&
            color(d.lighting.ambient), "lighting");
    Require(color(d.fog.base.Color) && positive(d.fog.base.MinDist) && std::isfinite(d.fog.base.MaxDist) &&
            d.fog.base.MaxDist > d.fog.base.MinDist && range(d.fog.distanceScale, .1f, 5.f), "fog range");
    for (const auto& particle : d.particles)
    {
        Require(StudioPaths::ValidId(particle.type) && vector(particle.offset) &&
                std::isfinite(particle.scale) && particle.scale > 0, "particle");
    }
    Require(d.lighting.pointLights.size() <= kMaxScenePointLights, "pointLights");
    for (const auto& light : d.lighting.pointLights)
    {
        const auto& p = light.data;
        Require(vector(p.position) && color(p.color) && positive(p.intensity) && positive(p.radius) &&
                std::isfinite(p.constant) && p.constant >= .001f && positive(p.linear) && positive(p.quadratic), "pointLight");
    }
}

namespace {

const Json& Section(const Json& parent, const char* key)
{
    static const auto empty = Json::object();
    return parent.contains(key) ? parent.at(key) : empty;
}

void Read(const Json& object, const char* key, float& value)
{
    if (object.contains(key))
    {
        value = Number(object.at(key));
    }
}

void Read(const Json& object, const char* key, Vector3& value)
{
    if (object.contains(key))
    {
        value = ReadVector(object.at(key));
    }
}

void Read(const Json& object, const char* key, bool& value)
{
    if (object.contains(key))
    {
        Require(object.at(key).is_boolean(), key);
        value = object.at(key).get<bool>();
    }
}

template<class Enum, size_t N>
void ReadEnum(const Json& object, const char* key, Enum& value, const char* const (&names)[N])
{
    if (object.contains(key))
    {
        const auto& name = object.at(key);
        const auto it = std::find(std::begin(names), std::end(names), name);
        Require(it != std::end(names), key);
        value = static_cast<Enum>(it - std::begin(names));
    }
}

} // namespace

EnvironmentDesc detail::DecodeEnvironment(const Json& root)
{
    CheckKeys(root, {"time", "weather", "sky", "space", "lighting", "fog", "particles"});
    EnvironmentDesc d;
    if (root.contains("particles"))
    {
        const auto& particles = root.at("particles");
        Require(particles.is_array(), "particles");
        for (const auto& ref : particles)
        {
            CheckKeys(ref, {"type", "offset", "scale", "followCamera"});
        }
        particles.get_to(d.particles);
    }

    const auto& time = Section(root, "time");
    CheckKeys(time, {"hour", "minute", "running", "scale", "restoreOnExit"});
    auto clock = [&](const char* key, int& value, int maximum) {
        if (time.contains(key))
        {
            const auto& n = time.at(key);
            Require(n.is_number_integer() && n >= 0 && n <= maximum, key);
            value = n.get<int>();
        }
    };
    clock("hour", d.time.hour, 23);
    clock("minute", d.time.minute, 59);
    Read(time, "scale", d.time.scale);
    Read(time, "running", d.time.running);
    Read(time, "restoreOnExit", d.time.restoreOnExit);

    const auto& weather = Section(root, "weather");
    CheckKeys(weather, {"type", "intensity", "overlay"});
    ReadEnum(weather, "type", d.weather.type, WeatherNames);
    Read(weather, "intensity", d.weather.intensity);
    Read(weather, "overlay", d.weather.overlay);
    ReadEnum(root, "sky", d.sky, SkyNames);
    const auto& space = Section(root, "space");
    CheckKeys(space, {"starDensity", "starBrightness", "nebulaStrength", "rotationSpeed"});
    Read(space, "starDensity", d.space.starDensity);
    Read(space, "starBrightness", d.space.starBrightness);
    Read(space, "nebulaStrength", d.space.nebulaStrength);
    Read(space, "rotationSpeed", d.space.rotationSpeed);

    const auto& lighting = Section(root, "lighting");
    CheckKeys(lighting, {"automatic", "ambient", "sun", "intensity", "pointLights"});
    if (lighting.contains("automatic"))
    {
        d.lighting.automatic = lighting.at("automatic").get<bool>();
    }
    Read(lighting, "ambient", d.lighting.ambient);
    Read(lighting, "intensity", d.lighting.intensity);
    const auto& sun = Section(lighting, "sun");
    CheckKeys(sun, {"position", "target", "diffuse", "specular"});
    Read(sun, "position", d.lighting.sun.Position);
    Read(sun, "target", d.lighting.sun.Target);
    Read(sun, "diffuse", d.lighting.sun.DiffuseColor);
    Read(sun, "specular", d.lighting.sun.SpecColor);
    if (lighting.contains("pointLights"))
    {
        const auto& lights = lighting.at("pointLights");
        Require(lights.is_array() && lights.size() <= kMaxScenePointLights, "pointLights");
        for (const auto& item : lights)
        {
            CheckKeys(item, {"name", "enabled", "data"});
            auto& light = d.lighting.pointLights.emplace_back();
            light.name = item.value("name", light.name);
            Read(item, "enabled", light.enabled);
            const auto& data = Section(item, "data");
            CheckKeys(data, {"position", "color", "intensity", "radius", "constant", "linear", "quadratic"});
            Read(data, "position", light.data.position);
            Read(data, "color", light.data.color);
            Read(data, "intensity", light.data.intensity);
            Read(data, "radius", light.data.radius);
            Read(data, "constant", light.data.constant);
            Read(data, "linear", light.data.linear);
            Read(data, "quadratic", light.data.quadratic);
        }
    }
    const auto& fog = Section(root, "fog");
    CheckKeys(fog, {"base", "distanceScale", "weatherEnabled"});
    const auto& base = Section(fog, "base");
    CheckKeys(base, {"color", "near", "far"});
    Read(base, "color", d.fog.base.Color);
    Read(base, "near", d.fog.base.MinDist);
    Read(base, "far", d.fog.base.MaxDist);
    Read(fog, "distanceScale", d.fog.distanceScale);
    Read(fog, "weatherEnabled", d.fog.weatherEnabled);
    ValidateEnvironment(d);
    return d;
}

Json detail::EncodeEnvironment(const EnvironmentDesc& d)
{
    ValidateEnvironment(d);
    auto vec = [](const Vector3& v) { return Json::array({v.x, v.y, v.z}); };
    Json lights = Json::array();
    for (const auto& l : d.lighting.pointLights)
    {
        const auto& p = l.data;
        lights.push_back({{"name", l.name}, {"enabled", l.enabled},
                          {"data", {{"position", vec(p.position)}, {"color", vec(p.color)}, {"intensity", p.intensity},
                                    {"radius", p.radius}, {"constant", p.constant}, {"linear", p.linear}, {"quadratic", p.quadratic}}}});
    }
    const auto& s = d.lighting.sun;
    Json root = {
        {"particles", d.particles},
        {"time", {{"restoreOnExit", d.time.restoreOnExit}, {"hour", d.time.hour}, {"minute", d.time.minute},
                  {"running", d.time.running}, {"scale", d.time.scale}}},
        {"sky", SkyNames[static_cast<int>(d.sky)]},
        {"space", {{"starDensity", d.space.starDensity}, {"starBrightness", d.space.starBrightness},
                   {"nebulaStrength", d.space.nebulaStrength}, {"rotationSpeed", d.space.rotationSpeed}}},
        {"weather", {{"intensity", d.weather.intensity}, {"type", WeatherNames[static_cast<int>(d.weather.type)]},
                     {"overlay", d.weather.overlay}}},
        {"lighting", {{"ambient", vec(d.lighting.ambient)}, {"intensity", d.lighting.intensity},
                      {"pointLights", std::move(lights)}, {"sun", {{"position", vec(s.Position)}, {"target", vec(s.Target)},
                      {"diffuse", vec(s.DiffuseColor)}, {"specular", vec(s.SpecColor)}}}}},
        {"fog", {{"base", {{"color", vec(d.fog.base.Color)}, {"near", d.fog.base.MinDist}, {"far", d.fog.base.MaxDist}}},
                 {"distanceScale", d.fog.distanceScale}, {"weatherEnabled", d.fog.weatherEnabled}}}
    };
    if (d.lighting.automatic.has_value())
    {
        root["lighting"]["automatic"] = *d.lighting.automatic;
    }
    return root;
}

EnvironmentDesc ParseEnvironment(const std::string& json)
{
    return detail::DecodeEnvironment(Json::parse(json));
}

std::string EnvironmentJson(const EnvironmentDesc& desc)
{
    return detail::EncodeEnvironment(desc).dump(2) + "\n";
}
} // namespace toy::kit
