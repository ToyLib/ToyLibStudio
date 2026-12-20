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
    Require(d.hour >= 0 && d.hour < 24 && d.minute >= 0 && d.minute < 60, "time");
    Require(range(d.timeScale, 0, 86400), "timeScale");
    Require(static_cast<size_t>(d.weather) < std::size(WeatherNames) && range(d.weatherIntensity, 0, 1), "weather");
    Require(static_cast<size_t>(d.sky) < std::size(SkyNames), "sky.type");
    Require(range(d.space.starDensity, 0, 1) && range(d.space.starBrightness, 0, 5) &&
            range(d.space.nebulaStrength, 0, 3) && range(d.space.rotationSpeed, -1, 1), "sky");
    Require(vector(d.sun.Position) && vector(d.sun.Target) && d.sun.Position != d.sun.Target, "directional position equals target");
    Require(color(d.sun.DiffuseColor) && color(d.sun.SpecColor) && positive(d.intensity) && color(d.ambient), "lighting");
    Require(color(d.fog.Color) && positive(d.fog.MinDist) && std::isfinite(d.fog.MaxDist) &&
            d.fog.MaxDist > d.fog.MinDist && range(d.fogDistanceScale, .1f, 5.f), "fog range");
    for (const auto& particle : d.particles)
    {
        Require(StudioPaths::ValidId(particle.type) && vector(particle.offset) &&
                std::isfinite(particle.scale) && particle.scale > 0, "particle");
    }
    Require(d.pointLights.size() <= kMaxScenePointLights, "pointLights");
    for (const auto& light : d.pointLights)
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
    d.hour = readTime("hour", 23);
    d.minute = readTime("minute", 59);
    d.restoreTime = time.value("restoreOnExit", false);
    d.running = time.at("running").get<bool>();
    d.timeScale = Number(time.at("timeScale"));

    const auto& sky = root.at("weather");
    auto type = sky.at("type").get<std::string>();
    auto it = std::find(std::begin(WeatherNames), std::end(WeatherNames), type);
    Require(it != std::end(WeatherNames), "weather.type");
    d.weather = static_cast<WeatherType>(it - std::begin(WeatherNames));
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
    else
    {
        d.sky = sky.at("dome").get<bool>() ? SkyType::Weather : SkyType::None;
    }
    if (sky.contains("intensity"))
    {
        d.weatherIntensity = Number(sky.at("intensity"));
    }
    d.overlay = sky.at("overlay").get<bool>();

    const auto& lighting = root.at("lighting");
    // 自動照明の指定を省いたファイルでは、天候の空を選んだときだけ照明も連動する。
    d.automaticLighting = lighting.value("automatic", d.sky == SkyType::Weather);
    d.ambient = ReadVector(lighting.at("ambient"));
    const auto& sun = lighting.at("directional");
    d.sun.Position = ReadVector(sun.at("position"));
    d.sun.Target = ReadVector(sun.at("target"));
    d.sun.DiffuseColor = ReadVector(sun.at("diffuse"));
    d.sun.SpecColor = ReadVector(sun.at("specular"));
    d.intensity = Number(sun.at("intensity"));
    const auto& fog = root.at("fog");
    d.fog.Color = ReadVector(fog.at("color"));
    d.fog.MinDist = Number(fog.at("near"));
    d.fog.MaxDist = Number(fog.at("far"));
    if (fog.contains("distanceScale"))
    {
        d.fogDistanceScale = Number(fog.at("distanceScale"));
    }
    if (fog.contains("weatherEnabled"))
    {
        Require(fog.at("weatherEnabled").is_boolean(), "fog.weatherEnabled");
        d.weatherFogEnabled = fog.at("weatherEnabled").get<bool>();
    }

    const auto& lights = root.at("pointLights");
    Require(lights.is_array() && lights.size() <= kMaxScenePointLights, "pointLights");
    for (const auto& entry : lights)
    {
        auto& l = d.pointLights.emplace_back();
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
    for (const auto& l : d.pointLights)
    {
        const auto& p = l.data;
        lights.push_back({{"name", l.name}, {"enabled", l.enabled}, {"position", vec(p.position)},
                          {"color", vec(p.color)}, {"intensity", p.intensity}, {"radius", p.radius},
                          {"attenuation", {{"constant", p.constant}, {"linear", p.linear}, {"quadratic", p.quadratic}}}});
    }
    const auto& s = d.sun;
    return {
        {"particles",d.particles},
        {"time", {{"restoreOnExit", d.restoreTime}, {"hour", d.hour}, {"minute", d.minute}, {"running", d.running}, {"timeScale", d.timeScale}}},
        {"sky", {{"type", SkyNames[static_cast<int>(d.sky)]},
                 {"starDensity", d.space.starDensity}, {"starBrightness", d.space.starBrightness},
                 {"nebulaStrength", d.space.nebulaStrength}, {"rotationSpeed", d.space.rotationSpeed}}},
        {"weather", {{"intensity", d.weatherIntensity}, {"type", WeatherNames[static_cast<int>(d.weather)]}, {"dome", d.sky == SkyType::Weather}, {"overlay", d.overlay}}},
        {"lighting", {{"automatic", d.automaticLighting}, {"ambient", vec(d.ambient)}, {"directional", {
            {"position", vec(s.Position)}, {"target", vec(s.Target)}, {"diffuse", vec(s.DiffuseColor)},
            {"specular", vec(s.SpecColor)}, {"intensity", d.intensity}}}}},

        {"fog", {{"color", vec(d.fog.Color)}, {"near", d.fog.MinDist}, {"far", d.fog.MaxDist},
                 {"distanceScale", d.fogDistanceScale}, {"weatherEnabled", d.weatherFogEnabled}}},
        {"pointLights", lights}
    };
}

} // namespace toy::kit
