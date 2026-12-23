#include "KitObject/SceneCaptureData.h"
#include "KitStudio/GearPaths.h"
#include "Engine/Core/Actor.h"
#include "Utils/JsonHelper.h"
#include <fstream>
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "../JsonKeys.h"

namespace toy::kit {
namespace {
using Json = nlohmann::json;
constexpr std::array modes{"Fixed", "Mirror", "Water"};
constexpr std::array materials{"Plain", "Monitor", "Mirror", "Water"};

int Index(const auto& names, const Json& value)
{
    auto it = std::find(names.begin(), names.end(), value.get<std::string>());
    if (it == names.end())
    {
        throw std::invalid_argument("Unknown capture or surface mode");
    }
    return int(it - names.begin());
}

SceneCaptureData Decode(const Json& j)
{
    detail::CheckKeys(j, {"format", "id", "capture", "surface", "attachment"});
    SceneCaptureData d;
    d.id = j.at("id");
    if (j.at("format") != "ToyKit.SceneCapture.1" || !GearPaths::ValidId(d.id))
    {
        throw std::invalid_argument("Invalid SceneCapture format or ID");
    }
    auto& c = j.at("capture");
    detail::CheckKeys(c, {"mode", "width", "height", "updateHz", "fov", "surfaceWidth", "surfaceHeight"});
    d.mode = CaptureMode(Index(modes, c.at("mode")));
    auto pixels = [](const Json& value) {
        if (!value.is_number_integer() || value.get<double>() < 1 || value.get<double>() > 4096)
        {
            throw std::invalid_argument("Capture dimension must be an integer from 1 to 4096");
        }
        return value.get<int>();
    };
    d.camera.width = pixels(c.at("width"));
    d.camera.height = pixels(c.at("height"));
    d.camera.fov = c.at("fov");
    d.camera.updateHz = c.at("updateHz");
    d.area.scWidth = c.at("surfaceWidth");
    d.area.scHeight = c.at("surfaceHeight");
    if (j.contains("attachment"))
    {
        const auto& a = j.at("attachment");
        detail::CheckKeys(a, {"mode", "position", "rotation", "bone", "followPosition", "followRotation",
                              "followScale", "hideTarget"});
        auto& m = d.attachment;
        m.mode = CaptureMount(Index(std::to_array(CaptureMountNames), a.at("mode")));
        auto vector = [](const Json& v) {
            if (!v.is_array() || v.size() != 3)
            {
                throw std::invalid_argument("Expected three coordinates");
            }
            Vector3 result(v[0].get<float>(), v[1].get<float>(), v[2].get<float>());
            if (!std::isfinite(result.LengthSq()))
            {
                throw std::invalid_argument("Invalid camera offset");
            }
            return result;
        };
        m.position = vector(a.at("position"));
        m.rotation = vector(a.at("rotation"));
        m.bone = a.at("bone");
        m.followPosition = a.at("followPosition");
        m.followRotation = a.at("followRotation");
        m.followScale = a.at("followScale");
        m.hideTarget = a.at("hideTarget");
        if ((m.mode != CaptureMount::World && d.mode != CaptureMode::Fixed) ||
            (m.mode == CaptureMount::FollowBone && m.bone.empty()))
        {
            throw std::invalid_argument("Attachment requires Fixed mode and a named bone for FollowBone");
        }
    }
    auto& s = j.at("surface");
    detail::CheckKeys(s, {"enabled", "mode", "width", "height", "opacity", "flipX", "flipY", "tint",
                          "scanlineStrength"});
    d.surface = s.at("enabled");
    d.material = SurfaceMode(Index(materials, s.at("mode")));
    d.width = s.at("width");
    d.height = s.at("height");
    d.opacity = s.at("opacity");
    d.flipX = s.at("flipX");
    d.flipY = s.at("flipY");
    d.scanlineStrength = s.at("scanlineStrength");
    const auto& rgb = s.at("tint");
    if (!rgb.is_array() || rgb.size() != 3)
    {
        throw std::invalid_argument("Expected RGB tint");
    }
    d.tint = Vector3(rgb[0].get<float>(), rgb[1].get<float>(), rgb[2].get<float>());
    auto valid = [](float x, float lo, float hi) { return x >= lo && x <= hi; };
    if (!valid(d.scanlineStrength, 0, 1) || !valid(d.tint.x, 0, 1) ||
        !valid(d.tint.y, 0, 1) || !valid(d.tint.z, 0, 1) ||
        !valid(d.camera.fov, 1, 179) || !valid(d.camera.updateHz, 0, 240) ||
        !valid(d.area.scWidth, .01f, 10000) || !valid(d.area.scHeight, .01f, 10000) ||
        !valid(d.width, .01f, 10000) || !valid(d.height, .01f, 10000) || !valid(d.opacity, 0, 1))
    {
        throw std::invalid_argument("Capture settings out of range");
    }
    return d;
}
}

std::string CaptureJson(const SceneCaptureData& d)
{
    Json j = {{"format","ToyKit.SceneCapture.1"}, {"id",d.id},
        {"capture", {{"mode",modes.at(int(d.mode))}, {"width",d.camera.width}, {"height",d.camera.height},
            {"updateHz",d.camera.updateHz}, {"fov",d.camera.fov},
            {"surfaceWidth",d.area.scWidth}, {"surfaceHeight",d.area.scHeight}}},
        {"surface", {{"enabled",d.surface}, {"mode",materials.at(int(d.material))},
            {"width",d.width}, {"height",d.height}, {"opacity",d.opacity},
            {"flipX",d.flipX}, {"flipY",d.flipY}}}};
    j["surface"]["tint"] = {d.tint.x, d.tint.y, d.tint.z};
    j["surface"]["scanlineStrength"] = d.scanlineStrength;
    const auto& m = d.attachment;
    if (m.mode != CaptureMount::World)
    {
        j["attachment"] = {{"mode", std::to_array(CaptureMountNames).at(int(m.mode))}, {"bone", m.bone},
            {"position", {m.position.x, m.position.y, m.position.z}},
            {"rotation", {m.rotation.x, m.rotation.y, m.rotation.z}},
            {"followPosition", m.followPosition}, {"followRotation", m.followRotation},
            {"followScale", m.followScale}, {"hideTarget", m.hideTarget}};
    }
    return j.dump(2);
}

SceneCaptureData ReadCapture(const std::filesystem::path& file)
{
    std::ifstream stream(file);
    auto d = Decode(Json::parse(stream));
    if (file.stem() != d.id)
    {
        throw std::invalid_argument("Capture ID must match filename");
    }
    return d;
}

void SaveCapture(const std::filesystem::path& file, const SceneCaptureData& data, const std::string& original)
{
    auto j = Json::parse(CaptureJson(data));
    if (Decode(j).id != file.stem())
    {
        throw std::invalid_argument("Capture ID must match filename");
    }
    if (original.empty())
    {
        if (!JsonHelper::CreateNewFile(file, j))
        {
            throw std::runtime_error("Cannot create capture. Check ID.");
        }
        return;
    }
    if (CaptureJson(ReadCapture(file)) != original)
    {
        throw std::runtime_error("File changed. Reload or Save As.");
    }
    if (!JsonHelper::ReplaceWithBackup(file, j))
    {
        throw std::runtime_error("Backup or save failed");
    }
}

MountedCapture::MountedCapture(Actor* actor)
    : SceneCaptureComponent(actor), mPosition(actor->GetPosition()),
      mRotation(actor->GetRotation()), mScale(actor->GetScale()) {}

void MountedCapture::Bind(ActorHandle target)
{
    mTarget = target;
    ApplyPose();
}

bool MountedCapture::ApplyPose()
{
    const auto& a = attachment;
    if (a.mode == CaptureMount::World)
    {
        return true;
    }
    auto* target = mTarget.Resolve();
    auto* camera = GetOwner();
    if (!target || target == camera)
    {
        return false;
    }
    auto point = target->GetPosition();
    auto rotation = target->GetRotation();
    if (a.mode == CaptureMount::FollowBone)
    {
        auto* mesh = target->GetComponent<SkeletalMeshComponent>();
        Matrix4 joint;
        if (!mesh || !mesh->BoneWorld(a.bone, joint))
        {
            return false;
        }
        point = joint.GetTranslation();
        rotation = Quaternion::CreateFromMatrix(joint);
    }
    auto offset = a.position * (a.followScale ? target->GetScale() : 1.f);
    auto angles = Quaternion::FromEulerDegrees(a.rotation);
    if (a.mode == CaptureMount::LookAt)
    {
        // 配置時の位置を保ち、カメラの前方（ローカルの −Z）を注視点に向ける。
        auto z = mPosition - (point + offset);
        if (z.LengthSq() < 1e-8f)
        {
            return false;
        }
        z.Normalize();
        // 真上や真下を向くと Y 軸との外積がほぼゼロになるため、代わりに Z 軸を使う。
        auto up = std::abs(z.y) > .999f ? Vector3::UnitZ : Vector3::UnitY;
        auto x = Vector3::Normalize(Vector3::Cross(up, z));
        rotation = Quaternion::CreateFromMatrix(Matrix4::CreateFromAxes(x, Vector3::Cross(z, x), z));
        camera->SetPosition(mPosition);
    }
    else
    {
        if (!a.followRotation)
        {
            rotation = mRotation;
        }
        camera->SetPosition((a.followPosition ? point : mPosition) + Vector3::Transform(offset, rotation));
    }
    camera->SetRotation(Quaternion::Concatenate(angles, rotation));
    camera->SetScale(mScale * (a.followScale ? target->GetScale() : 1.f));
    return true;
}

void MountedCapture::OnUpdate(float dt)
{
    SetHiddenActor(attachment.mode != CaptureMount::World && attachment.hideTarget ? mTarget : ActorHandle{});
    ApplyPose(); // 追従先を失っても、最後に有効だった姿勢で撮影を続ける。
    SceneCaptureComponent::OnUpdate(dt);
}

void SceneCaptureData::ApplySurface(RenderSurfaceComponent& plane) const
{
    plane.SetScale(width, height);
    plane.SetFlip(flipX, flipY);
    plane.SetSurfaceMode(material);
    plane.SetOpacity(opacity);
    plane.SetTint(tint);
    plane.SetScanlineStrength(scanlineStrength);
}

MountedCapture* AttachCapture(Actor& actor, const SceneCaptureData& d)
{
    auto* capture = actor.CreateComponent<MountedCapture>();
    capture->attachment = d.attachment;
    capture->Init(d.camera);
    capture->SetCaptureMode(d.mode);
    capture->SetSurfaceInfo(d.area);
    if (d.surface)
    {
        auto* plane = actor.CreateComponent<RenderSurfaceComponent>();
        plane->SetTexture(capture->GetColorTexture());
        d.ApplySurface(*plane);
    }
    return capture;
}
} // namespace toy::kit
