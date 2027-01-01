#include "KitScene/Environment/EnvironmentDocument.h"
#include "EnvironmentJson.h"
#include "../../KitWorld/Light/LocalLightCodec.h"
#include "../../JsonKeys.h"
#include "../../KitWorld/Particle/ParticleCodec.h"
#include "KitCore/Project/DefinitionPaths.h"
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
    CheckKeys(root, {"time", "weather", "sky", "space", "lighting", "fog", "particles", "postEffect", "meshRendering"});
    EnvironmentDesc d;
    if (root.contains("meshRendering"))
    {
        const auto& source = root.at("meshRendering");
        CheckKeys(source, {"toon", "outline", "characterOverrides"});
        auto readStyle = [](const Json& data, auto& style)
        {
            const auto& outline = Section(data, "outline");
            CheckKeys(outline, {"factor", "color"});
            if (data.contains("toon"))
            {
                Require(data.at("toon").is_boolean(), "toon");
                style.toon = data.at("toon").get<bool>();
            }
            if (outline.contains("factor"))
            {
                style.outlineFactor = Number(outline.at("factor"));
            }
            if (outline.contains("color"))
            {
                style.outlineColor = ReadVector(outline.at("color"));
            }
        };
        readStyle(source, d.meshRendering.defaults);
        const auto& characterOverrides = Section(source, "characterOverrides");
        Require(characterOverrides.is_object(), "meshRendering.characterOverrides");
        for (const auto& [id, entry] : characterOverrides.items())
        {
            CheckKeys(entry, {"toon", "outline"});
            readStyle(entry, d.meshRendering.characterOverrides[id]);
        }
    }
    if (root.contains("postEffect"))
    {
        const auto& effect = root.at("postEffect");
        CheckKeys(effect, {"type", "intensity"});
        const auto name = effect.at("type").get<std::string>();
        const auto found = std::ranges::find(PostEffectNames, name);
        Require(found != std::end(PostEffectNames), "Unknown postEffect type");
        d.postEffect = PostEffectStage{static_cast<PostEffectType>(found - std::begin(PostEffectNames)),
                                       Number(effect.at("intensity"))};
    }
    if (root.contains("particles"))
    {
        const auto& particles = root.at("particles");
        Require(particles.is_array(), "particles");
        for (const auto& ref : particles)
        {
            CheckKeys(ref, {"type", "offset", "scale", "followCamera", "useLight"});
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
    CheckKeys(lighting, {"automatic", "ambient", "sun", "intensity", "localLights"});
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
    if (lighting.contains("localLights"))
    {
        const auto& lights = lighting.at("localLights");
        Require(lights.is_array(), "localLights");
        lights.get_to(d.lighting.localLights);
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
    d.Validate();
    return d;
}

Json detail::EncodeEnvironment(const EnvironmentDesc& d)
{
    d.Validate();
    auto vec = [](const Vector3& v) { return Json::array({v.x, v.y, v.z}); };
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
                      {"localLights", d.lighting.localLights}, {"sun", {{"position", vec(s.Position)}, {"target", vec(s.Target)},
                      {"diffuse", vec(s.DiffuseColor)}, {"specular", vec(s.SpecColor)}}}}},
        {"fog", {{"base", {{"color", vec(d.fog.base.Color)}, {"near", d.fog.base.MinDist}, {"far", d.fog.base.MaxDist}}},
                 {"distanceScale", d.fog.distanceScale}, {"weatherEnabled", d.fog.weatherEnabled}}}
    };
    const auto& rendering = d.meshRendering;
    if (rendering != MeshRendering{})
    {
        const auto& base = rendering.defaults;
        auto& target = root["meshRendering"];
        target = {{"toon", base.toon}, {"outline", {{"factor", base.outlineFactor}, {"color", vec(base.outlineColor)}}}};
        for (const auto& [id, style] : rendering.characterOverrides)
        {
            auto& entry = target["characterOverrides"][id];
            entry = Json::object();
            if (style.toon)
            {
                entry["toon"] = *style.toon;
            }
            if (style.outlineFactor)
            {
                entry["outline"]["factor"] = *style.outlineFactor;
            }
            if (style.outlineColor)
            {
                entry["outline"]["color"] = vec(*style.outlineColor);
            }
        }
    }
    if (d.lighting.automatic.has_value())
    {
        root["lighting"]["automatic"] = *d.lighting.automatic;
    }
    if (d.postEffect)
    {
        root["postEffect"] = {{"type", PostEffectNames[static_cast<size_t>(d.postEffect->type)]},
                              {"intensity", d.postEffect->intensity}};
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
