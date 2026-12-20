#include "EnvironmentJson.h"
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
    Require(range(d.time.scale, 0, 86400), "timeScale");
    Require(static_cast<size_t>(d.weather.type) < std::size(WeatherNames) && range(d.weather.intensity, 0, 1), "weather");
    Require(static_cast<size_t>(d.sky) < std::size(SkyNames), "sky.type");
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

// 環境設定を JSON から復元し、省略された値には各項目の既定値を使う。
EnvironmentDesc detail::DecodeEnvironment(const Json& root)
{
    EnvironmentDesc d;
    if (root.contains("particles"))
    {
        root.at("particles").get_to(d.particles);
    }
    const auto& time = root.at("time");
    auto readTime = [&](const char* key, int maximum)
    {
        const auto& n = time.at(key);
        Require(n.is_number_integer() && n >= 0 && n <= maximum, key);
        return n.get<int>();
    };
    d.time.hour = readTime("hour", 23);
    d.time.minute = readTime("minute", 59);
    d.time.restoreOnExit = time.value("restoreOnExit", d.time.restoreOnExit);
    d.time.running = time.at("running").get<bool>();
    d.time.scale = Number(time.at("timeScale"));

    const auto& weather = root.at("weather");
    Require(!weather.contains("dome"), "use sky.type instead of weather.dome");
    auto type = weather.at("type").get<std::string>();
    auto it = std::find(std::begin(WeatherNames), std::end(WeatherNames), type);
    Require(it != std::end(WeatherNames), "weather.type");
    d.weather.type = static_cast<WeatherType>(it - std::begin(WeatherNames));
    if (root.contains("sky"))
    {
        const auto& settings = root.at("sky");
        const auto name = settings.at("type").get<std::string>();
        auto mode = std::find(std::begin(SkyNames), std::end(SkyNames), name);
        Require(mode != std::end(SkyNames), "sky.type");
        d.sky = static_cast<SkyType>(mode - std::begin(SkyNames));
        auto read = [&](const char* key, float& value) {
            if (settings.contains(key))
            {
                value = Number(settings.at(key));
            }
        };
        read("starDensity", d.space.starDensity);
        read("starBrightness", d.space.starBrightness);
        read("nebulaStrength", d.space.nebulaStrength);
        read("rotationSpeed", d.space.rotationSpeed);
    }
    if (weather.contains("intensity"))
    {
        d.weather.intensity = Number(weather.at("intensity"));
    }
    d.weather.overlay = weather.at("overlay").get<bool>();

    const auto& lighting = root.at("lighting");
    if (lighting.contains("automatic"))
    {
        d.lighting.automatic = lighting.at("automatic").get<bool>();
    }
    d.lighting.ambient = ReadVector(lighting.at("ambient"));
    const auto& sun = lighting.at("directional");
    d.lighting.sun.Position = ReadVector(sun.at("position"));
    d.lighting.sun.Target = ReadVector(sun.at("target"));
    d.lighting.sun.DiffuseColor = ReadVector(sun.at("diffuse"));
    d.lighting.sun.SpecColor = ReadVector(sun.at("specular"));
    d.lighting.intensity = Number(sun.at("intensity"));
    const auto& fog = root.at("fog");
    d.fog.base.Color = ReadVector(fog.at("color"));
    d.fog.base.MinDist = Number(fog.at("near"));
    d.fog.base.MaxDist = Number(fog.at("far"));
    if (fog.contains("distanceScale"))
    {
        d.fog.distanceScale = Number(fog.at("distanceScale"));
    }
    if (fog.contains("weatherEnabled"))
    {
        Require(fog.at("weatherEnabled").is_boolean(), "fog.weatherEnabled");
        d.fog.weatherEnabled = fog.at("weatherEnabled").get<bool>();
    }

    const auto& lights = root.at("pointLights");
    Require(lights.is_array() && lights.size() <= kMaxScenePointLights, "pointLights");
    for (const auto& entry : lights)
    {
        auto& l = d.lighting.pointLights.emplace_back();
        l.name = entry.at("name").get<std::string>();
        l.enabled = entry.at("enabled").get<bool>();
        l.data.position = ReadVector(entry.at("position"));
        l.data.color = ReadVector(entry.at("color"));
        l.data.intensity = Number(entry.at("intensity"));
        l.data.radius = Number(entry.at("radius"));
        const auto& a = entry.at("attenuation");
        l.data.constant = Number(a.at("constant"));
        l.data.linear = Number(a.at("linear"));
        l.data.quadratic = Number(a.at("quadratic"));
    }
    ValidateEnvironment(d);
    return d;
}

Json detail::EncodeEnvironment(const EnvironmentDesc& d)
{
    auto vec = [](const Vector3& v) { return Json::array({v.x, v.y, v.z}); };
    Json lights = Json::array();
    for (const auto& l : d.lighting.pointLights)
    {
        const auto& p = l.data;
        lights.push_back({{"name", l.name}, {"enabled", l.enabled}, {"position", vec(p.position)},
                          {"color", vec(p.color)}, {"intensity", p.intensity}, {"radius", p.radius},
                          {"attenuation", {{"constant", p.constant}, {"linear", p.linear}, {"quadratic", p.quadratic}}}});
    }
    const auto& s = d.lighting.sun;
    Json root = {
        {"particles", d.particles},
        {"time", {{"restoreOnExit", d.time.restoreOnExit}, {"hour", d.time.hour}, {"minute", d.time.minute},
                  {"running", d.time.running}, {"timeScale", d.time.scale}}},
        {"sky", {{"type", SkyNames[static_cast<int>(d.sky)]},
                 {"starDensity", d.space.starDensity}, {"starBrightness", d.space.starBrightness},
                 {"nebulaStrength", d.space.nebulaStrength}, {"rotationSpeed", d.space.rotationSpeed}}},
        {"weather", {{"intensity", d.weather.intensity}, {"type", WeatherNames[static_cast<int>(d.weather.type)]},
                     {"overlay", d.weather.overlay}}},
        {"lighting", {{"ambient", vec(d.lighting.ambient)}, {"directional", {
            {"position", vec(s.Position)}, {"target", vec(s.Target)}, {"diffuse", vec(s.DiffuseColor)},
            {"specular", vec(s.SpecColor)}, {"intensity", d.lighting.intensity}}}}},

        {"fog", {{"color", vec(d.fog.base.Color)}, {"near", d.fog.base.MinDist}, {"far", d.fog.base.MaxDist},
                 {"distanceScale", d.fog.distanceScale}, {"weatherEnabled", d.fog.weatherEnabled}}},
        {"pointLights", lights}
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
    detail::ValidateEnvironment(desc);
    return detail::EncodeEnvironment(desc).dump(2) + "\n";
}
} // namespace toy::kit
