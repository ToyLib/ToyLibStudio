#include "TestSupport.h"
#include "Animation/AnimationPlayer.h"
#include "Asset/AssetManager.h"
#include "Asset/Material/Material.h"
#include "Asset/Geometry/Mesh.h"
#include "Asset/Geometry/Polygon.h"
#include "Asset/Geometry/VertexArray.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>

namespace tests {

// 移行時に旧ローダーと差が出た 2 種類の Head を検証する。
// 逆バインド行列の扱いと、同名ノードの取り違えを別々のモデルで検出する。
static void TestHeadPoses(toy::AssetManager& assets)
{
    toy::Mesh mesh;
    std::vector<Matrix4> pose;
    auto idleMidpoint = [&] {
        const auto& clips = mesh.GetAnimationClips();
        const auto idle = std::find_if(clips.begin(), clips.end(),
            [](const auto& clip) { return clip.mName == "Idle"; });
        CHECK(idle != clips.end());
        mesh.ComputePoseAtTime(idle->mDurationSeconds * 0.5f, *idle, pose);
    };

    // glTF の初期 TRS と inverseBindMatrices から独立に計算した値。
    // Blob の Head は初期状態で単位行列にならず、Idle 中央で回転が消える。
    CHECK(mesh.Load("ToyKit/Models/Monsters/Blob/Alien.gltf", &assets));
    // roughnessFactor の省略値は 1。広いハイライトを出さない。
    CHECK(mesh.GetMaterial(0) && mesh.GetMaterial(0)->GetSpecularStrength() == 0.0f);
    const auto head = mesh.BoneIndices().at("Head");
    mesh.ComputeBindPose(pose);
    CHECK(std::abs(pose.at(head).mat[2][1] - 0.1744064f) < 1.e-5f);
    idleMidpoint();
    CHECK(std::abs(pose.at(head).mat[2][1]) < 1.e-5f);
    CHECK(std::abs(pose.at(head).GetTranslation().y - 0.0555114f) < 1.e-5f);

    // Cleric の Head ジョイント (node 2) と同名の固定メッシュ (node 1) は別物。
    CHECK(mesh.Load("ToyKit/Models/RPGCharacters/Cleric.gltf", &assets));
    // Cleric は roughnessFactor が 0.9。
    CHECK(mesh.GetMaterial(0) && std::abs(mesh.GetMaterial(0)->GetSpecularStrength() - 0.1f) < 1.e-5f);
    const auto joint = mesh.BoneIndices().at("Head");
    const auto& parts = mesh.SkinParts();
    const auto face = std::find_if(parts.begin(), parts.end(),
        [](const auto& part) { return part.meshIndex == 1; });
    CHECK(face != parts.end() && face->paletteCount == 1);
    mesh.ComputeBindPose(pose);
    CHECK(std::abs(pose.at(joint).GetTranslation().y + 0.0145164f) < 1.e-5f);
    CHECK(std::abs(pose.at(face->paletteOffset).GetTranslation().y - 2.6881678f) < 1.e-5f);
    // プレビューの表示範囲には顔パーツのノード変換も含める。
    const auto& faceTriangle = mesh.GetVertexArray()[face->meshIndex]->GetPolygons().front();
    const auto point = Vector3::Transform(faceTriangle.a, pose.at(face->paletteOffset));
    CHECK(face->bindBounds.min.y <= point.y && point.y <= face->bindBounds.max.y);
    idleMidpoint();
    CHECK(std::abs(pose.at(joint).GetTranslation().y + 0.0410781f) < 1.e-5f);
    CHECK(std::abs(pose.at(face->paletteOffset).GetTranslation().y - 2.6623519f) < 1.e-5f);
}

// Move は長さ 2 秒、Hold は 0 秒のキーだけを持つ。再生時刻と実際の姿勢を対で確認する。
static void TestPlaybackBoundaries(toy::AssetManager& assets, const std::filesystem::path& file)
{
    auto mesh = std::make_shared<toy::Mesh>();
    CHECK(mesh->Load(file.string(), &assets, true));
    const auto& clips = mesh->GetAnimationClips();
    CHECK(clips.size() == 2 && clips[1].mName == "Hold" && clips[1].mDurationSeconds == 0.f);
    toy::AnimationPlayer player(mesh);
    const auto& pose = player.Palette();

    // 通常再生は更新前の時刻を評価する。ちょうど 1 周進めてから先頭を再評価する。
    player.Play(0);
    player.Update(2.f);
    CHECK(pose.size() == 2 && pose[0].GetTranslation().z == 1.f);
    player.Update(0.f);
    CHECK(player.GetNormalizedTime() == 0.f && pose[0].GetTranslation().z == 1.f);

    toy::AnimationPlayer scrub(mesh);
    const auto& sampled = scrub.Palette();
    scrub.Pause();
    scrub.Seek(3.f);
    CHECK(scrub.IsPaused() && scrub.GetNormalizedTime() == 1.f && sampled[0].GetTranslation().z == 4.f);
    scrub.Seek(1.f);
    scrub.Update(1.f);
    CHECK(scrub.GetNormalizedTime() == .5f && sampled[0].GetTranslation().z == 3.f);
    scrub.Seek(-1.f);
    CHECK(scrub.GetNormalizedTime() == 0.f && sampled[0].GetTranslation().z == 1.f);
    scrub.PlayOnce(0, -1);
    scrub.Seek(2.f);
    CHECK(scrub.IsFinished());
    scrub.Seek(.5f);
    CHECK(!scrub.IsFinished() && scrub.GetNormalizedTime() == .25f);
    scrub.Play(1);
    scrub.Seek(1.f);
    CHECK(scrub.GetNormalizedTime() == 0.f);

    // Synchronized players reuse evaluation but retain independent playback and storage.
    toy::AnimationPlayer a(mesh), b(mesh);
    for (auto* p : {&a, &b})
    {
        p->Play(0);
        p->Update(1.f);
    }
    a.Update(.25f);
    b.Update(1.f);
    CHECK(a.Palette().data() != b.Palette().data() && a.Pose().data() != b.Pose().data());
    CHECK(a.Palette()[0].GetTranslation().z == 3.f && b.Palette()[0].GetTranslation().z == 3.f);
    a.Update(0.f);
    b.Update(0.f);
    CHECK(a.GetNormalizedTime() == .625f && b.GetNormalizedTime() == 0.f);
    CHECK(a.Palette()[0].GetTranslation().z == 3.f && b.Palette()[0].GetTranslation().z == 1.f);
    b.Update(1.25f);
    a.Update(0.f);
    b.FixTranslation("Joint");
    b.Update(0.f);
    CHECK(a.GetNormalizedTime() == b.GetNormalizedTime());
    CHECK(a.Palette()[0].GetTranslation().z == 3.f && b.Palette()[0].GetTranslation().z == 1.f);
    toy::AnimationPlayer other(mesh);
    other.PlayOnce(0, 1, toy::AnimFlags::Trail);
    other.SetSpeed(.5f);
    other.Update(.5f);
    other.Update(0.f);
    CHECK(other.GetNormalizedTime() == .25f / mesh->GetAnimationClips()[0].mDurationSeconds);
    other.SetSpeed(2.f);
    other.Update(0.f);
    CHECK(other.GetNormalizedTime() == .125f);
    other.Pause();
    other.Update(10.f);
    CHECK(other.IsPaused() && other.IsPlayingOnce() && other.GetFlags() == toy::AnimFlags::Trail);
    CHECK(pose.size() == 2 && pose[0].GetTranslation().z == 1.f);
    other.Resume();
    other.Update(10.f);
    CHECK(other.CurrentClip() == 1 && other.IsLooping() && other.GetFlags() == toy::AnimFlags::None);
    player.PlayOnce(0, -1);
    player.Update(1.5f);
    CHECK(!player.IsFinished());
    player.Update(.5f);
    CHECK(player.IsFinished() && player.GetNormalizedTime() == 1.f);
    CHECK(pose[0].GetTranslation().z == 4.f);
    // 終了直後にフレーム間隔が短くなっても、終了前の 1.5 秒の姿勢に戻さない。
    player.Update(.1f);
    CHECK(player.IsFinished() && player.GetNormalizedTime() == 1.f);
    CHECK(pose[0].GetTranslation().z == 4.f);

    // 位置のキャンセル設定が変わったときだけ、保持中の終端姿勢にも反映する。
    player.FixTranslation("Joint");
    player.Update(0.f);
    CHECK(pose[0].GetTranslation().z == 1.f && pose[0].GetScale().x == 3.f);
    other.PlayOnce(0);
    other.Update(2.f);
    CHECK(other.Palette()[0].GetTranslation().z == 4.f);
    CHECK(player.Palette()[0].GetTranslation().z == 1.f);
    player.FixTranslation("Other");
    player.Update(0.f);
    CHECK(pose[0].GetTranslation().z == 4.f);
    player.FixTranslation({});
    player.PlayOnce(0);
    player.Update(.1f);
    CHECK(!player.IsFinished() && pose[0].GetTranslation().z == 1.f);

    // 終端を越えたら次のクリップへ移り、長さ 0 でも先頭の姿勢を維持する。
    player.PlayOnce(0, 1);
    player.Update(2.5f);
    CHECK(player.CurrentClip() == 1 && player.IsLooping() && !player.IsFinished());
    for (int i = 0; i < 2; ++i)
    {
        player.Update(.5f);
        CHECK(player.GetNormalizedTime() == 0.f);
        CHECK(pose.size() == 2 && pose[1].GetTranslation().z == 1.f);
    }
}

static void TestOnceBlends(toy::AssetManager& assets, const std::filesystem::path& motion)
{
    auto mesh = std::make_shared<toy::Mesh>();
    CHECK(mesh->Load(motion.string(), &assets, true));
    toy::AnimationPlayer player(mesh);
    player.Play(1);
    player.Update(0.f);
    const auto z = [&] { return player.Palette()[0].GetTranslation().z; };
    const float hold = z();
    player.PlayOnce(0, {.blendIn = .5f, .blendOut = .25f}, toy::AnimFlags::Trail);
    player.Update(.25f);
    CHECK(player.IsPlayingOnce() && player.LoopClip() == 1 && z() == hold);
    player.Update(0.f);
    CHECK(player.FadeWeight() == .5f && player.GetNormalizedTime() == .125f);
    CHECK(z() == (hold + 1.f) * .5f);
    player.Update(.75f);
    player.Update(0.f);
    CHECK(player.FadeSource() == -1 && player.GetNormalizedTime() == .5f && z() == 3.f);
    player.Update(1.f);
    CHECK(player.CurrentClip() == 1 && player.IsLooping() && !player.IsPlayingOnce());
    CHECK(player.GetFlags() == toy::AnimFlags::None && player.FadeSource() == 0 && z() == 4.f);
    player.Pause();
    player.Update(2.f);
    player.Resume();
    player.Update(.125f);
    player.Update(0.f);
    CHECK(player.FadeWeight() == .5f && z() == (hold + 4.f) * .5f);
    const float mixed = z();
    player.PlayOnce(0, {.blendIn = .25f, .blendOut = .5f, .next = -1});
    player.Update(0.f);
    CHECK(z() == mixed);
    player.Update(2.f);
    CHECK(player.IsFinished() && player.FadeSource() == -1 && z() == 4.f);

    // 短い単発が入りの途中で終わっても姿勢を飛ばさず復帰する。
    player.Play(1);
    player.PlayOnce(0, {.blendIn = 4.f, .blendOut = .5f, .next = 1});
    player.Update(2.f);
    CHECK(z() == (hold + 4.f) * .5f);
    player.Update(.5f);
    player.Update(0.f);
    CHECK(player.FadeSource() == -1 && z() == hold);
}

// 同じ Mesh を再利用しても、要素数だけで前のモデルのパレットを使い回さない。
static void TestPoseReuse(toy::AssetManager& assets, const std::filesystem::path& motion)
{
    auto mesh = std::make_shared<toy::Mesh>();
    CHECK(mesh->Load(motion.string(), &assets, true));
    toy::AnimationPlayer player(mesh);
    const auto& pose = player.Palette();
    player.PlayOnce(0, -1);
    player.Update(2.f);
    CHECK(pose.size() == 2 && pose[0].GetTranslation().z == 4.f);
    CHECK(mesh->Load(motion.string(), &assets, false));
    player.Update(0.f);
    CHECK(pose.size() == 2 && pose[0].GetTranslation().z == -4.f);

    // 同じループの再指定で遷移をやり直さず、単発終了時には逆方向の設定を使う。
    toy::AnimationPlayer transitions(mesh);
    transitions.SetClipSpeeds({{0, 1.5f}, {1, .5f}});
    CHECK(transitions.Speed() == 1.5f);
    transitions.SetTransitions({{0, 1, .5f}, {1, 0, .25f}});
    transitions.Play(1);
    transitions.Update(.25f);
    transitions.Play(1);
    transitions.Update(0.f);
    CHECK(transitions.FadeWeight() == .5f && transitions.Speed() == .5f);
    transitions.PlayOnce(0, 1);
    CHECK(transitions.Speed() == 1.5f && transitions.FadeSource() == 1);
    transitions.Update(2.f);
    CHECK(transitions.CurrentClip() == 1 && transitions.Speed() == .5f && transitions.FadeSource() == 0);
    transitions.SetTransitions({});
    CHECK(transitions.Speed() == .5f);
    transitions.SetClipSpeeds({{0, 2.f}});
    transitions.Play(0);
    CHECK(transitions.Speed() == 2.f && transitions.FadeSource() == -1);
    transitions.Update(.25f);
    transitions.Update(0.f);
    CHECK(transitions.GetNormalizedTime() == .25f);
    transitions.Play(1);
    CHECK(transitions.Speed() == 1.f);

    // 同じローカル位置の補間でも、親の回転・拡縮は合成後に一度だけ適用する。
    CHECK(player.Find("Hold") == 1 && player.Find("missing") == -1);
    player.Play(0);
    player.CrossFade(1, 2.f);
    player.Update(1.f);
    player.Update(.25f);
    CHECK(pose[0].GetTranslation().z == -1.5f);
    CHECK(pose[1].GetTranslation().x == 2.5f && pose[1].GetTranslation().z == -.5f);

    const auto halfway = pose[0].GetTranslation();
    player.CrossFade(0, .5f);
    player.Update(0.f);
    CHECK((pose[0].GetTranslation() - halfway).Length() < .0001f);
    player.Update(.5f);
    CHECK(player.FadeSource() == 1 && player.FadeWeight() == 0.f);
    player.Update(0.f);
    CHECK(player.FadeSource() == -1);
    CHECK(player.CurrentClip() == 0 && player.GetNormalizedTime() == .25f);
    player.CrossFade(1, 1.f);

    // ブレンド中にクリップのないモデルへ切り替えたら、そのフレームから初期姿勢を使う。
    CHECK(mesh->Load((motion.parent_path() / "GltfVertices.gltf").string(), &assets));
    for (int i = 0; i < 2; ++i)
    {
        player.Update(.1f);
        CHECK(pose.size() == 2);
        CHECK(pose[0].GetTranslation().z == 0.f && pose[1].GetTranslation().x == 0.f);
    }
    mesh->Unload();
    player.Update(0.f);
    CHECK(pose.empty());
}

// 小さな glTF で座標変換・補間・頂点共有の条件を個別に確かめ、最後に実モデルの姿勢を検証する。
void RunGltfTests()
{
    const auto root = std::filesystem::path(__FILE__).parent_path().parent_path();
    toy::AssetManager assets;
    toy::Mesh mesh;
    const auto motion = root / "fixtures/GltfMotion.gltf";
    TestPlaybackBoundaries(assets, motion);
    TestOnceBlends(assets, motion);
    TestPoseReuse(assets, motion);
    // 180 度の中間でも回転軸に直交する方向が縮まない。
    toy::LocalPose a(1), b(1);
    a[0].animated = b[0].animated = true;
    a[0].rotation = Quaternion::Identity;
    b[0].rotation = Quaternion(Vector3::UnitY, Math::ToRadians(180.f));
    toy::PoseBlender::Mix(a, b, .5f);
    const auto v = Vector3::Transform(Vector3::UnitX, a[0].rotation);
    CHECK(std::abs(v.x) < .001f && std::abs(std::abs(v.z) - 1.f) < .001f);
    for (bool rightHanded : {false, true})
    {
        CHECK(mesh.Load(motion.string(), &assets, rightHanded));
        CHECK(mesh.GetAnimationClips().size() == 2);
        const auto& clip = mesh.GetAnimationClips().front();
        CHECK(clip.mName == "Move" && clip.mDurationSeconds == 2.f);
        CHECK(mesh.GetVertexArray().size() == 2);
        const auto& triangles = mesh.GetVertexArray().front()->GetPolygons();
        CHECK(triangles.size() == 1);
        // Z の符号で座標変換を、三角形の先頭頂点の Y で巻き順の反転を確認する。
        const float sign = rightHanded ? 1.f : -1.f;
        CHECK(triangles.front().a.z == sign);
        CHECK(triangles.front().a.y == (rightHanded ? 1.f : 0.f));

        // 同じ形状と同名のジョイントでも、各スキンに独立したパレットを割り当てる。
        CHECK(mesh.SkinParts().size() == 2);
        CHECK(mesh.SkinParts()[0].paletteOffset == 0 && mesh.SkinParts()[1].paletteOffset == 1);
        std::vector<Matrix4> pose;
        // 1 秒の直前・境界・直後で、位置の STEP と拡縮の LINEAR が独立に働くことを確かめる。
        for (float t : {0.f, 0.999f, 1.f, 1.001f, 2.f})
        {
            mesh.ComputePoseAtTime(t, clip, pose);
            CHECK(pose.size() == 2);
            CHECK(pose[0].GetTranslation().z == sign * (t < 1.f ? 1.f : t < 2.f ? 3.f : 4.f));
            CHECK(std::abs(pose[0].GetScale().x - (1.f + t)) < 1.e-5f);
            CHECK(pose[1].GetTranslation().x == 5.f && pose[1].GetTranslation().z == 0.f);
        }
    }
    // 有効な OBJ でも拒否し、直前のモデルの状態を残さない。
    const auto obj = std::filesystem::temp_directory_path() /
                     ("ToyLibMesh_" + std::to_string(std::random_device{}()) + ".obj");
    {
        std::ofstream file(obj);
        file << "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
        file.close();
        CHECK(file.good());
    }
    const bool loaded = mesh.Load(obj.string(), &assets);
    std::filesystem::remove(obj);
    CHECK(!loaded);
    CHECK(mesh.GetVertexArray().empty() && mesh.SkinParts().empty());
    CHECK(mesh.GetAnimationClips().empty());

    // 頂点0は未使用。1と4だけが完全一致し、5〜8は順に UV・法線・ID・重みが異なる。
    CHECK(mesh.Load((root / "fixtures/GltfVertices.gltf").string(), &assets));
    CHECK(mesh.GetVertexArray().size() == 1);
    const auto& geometry = mesh.GetVertexArray().front();
    CHECK(geometry->GetNumVerts() == 7);
    CHECK(geometry->GetNumIndices() == 18);
    CHECK(geometry->GetPolygons().size() == 6);
    for (const auto& triangle : geometry->GetPolygons())
    {
        CHECK(triangle.a.LengthSq() == 0);
        CHECK((triangle.b - Vector3::UnitX).LengthSq() == 0);
        CHECK((triangle.c - Vector3::UnitY).LengthSq() == 0);
    }

    // 読み込み失敗をキャッシュしない。同じ名前でも画像の由来が違えば共有しない。
    toy::detail::AssetCache<int, toy::detail::TextureSource> cache;
    using Source = toy::detail::TextureSource;
    CHECK(!cache.Get({"A", "image"}, [](int&) { return false; }));
    auto file = cache.Get({"A", "image"}, [](int&) { return true; });
    auto embedded = cache.Get({"A", "image", Source::Embedded}, [](int&) { return true; });
    CHECK(file && embedded && file != embedded);
    CHECK(file == cache.Get({"A", "image"}, [](int&) { return false; }));

    const auto summary = cache.Stats();
    CHECK(summary.entries == 2 && summary.hits == 1 && summary.misses == 3);
    CHECK(summary.failures == 1 && summary.unused == 0);

    assets.Mount("Fixture", root / "fixtures");
    const auto left = assets.GetMesh("Fixture", "GltfVertices.gltf", false);
    CHECK(left && left == assets.GetMesh("Fixture", "GltfVertices.gltf", false));
    auto right = assets.GetMesh("Fixture", "GltfVertices.gltf", true);
    CHECK(right && left != right);
    CHECK(right == assets.GetMesh("Fixture", "./GltfVertices.gltf", true));
    std::weak_ptr<toy::Mesh> released = right;
    right.reset();
    CHECK(assets.CollectUnused() >= 1);
    CHECK(released.expired());
    CHECK(left == assets.GetMesh("Fixture", "GltfVertices.gltf"));
    CHECK(assets.CollectUnused() == 0);
    assets.Unmount("Fixture");
    CHECK(left->GetVertexArray().size() == 1);

    assets.Mount(toy::Mount::ToyKit, root.parent_path() / "ToyKit/Assets");
    TestHeadPoses(assets);
    CHECK(mesh.Load("ToyKit/Models/Animals/noriko.glb", &assets));
    CHECK(mesh.GetAnimationClips().size() == 4);
    CHECK(mesh.Load("ToyKit/Models/Animals/NorikoNew.glb", &assets));
    CHECK(mesh.GetAnimationClips().size() == 7);
    // 猫の頂点はモデル空間より約100倍大きなローカル座標で保存されている。
    CHECK(mesh.Load("ToyKit/Models/Animals/cat.glb", &assets));
    CHECK(!mesh.SkinParts().empty());
    for (const auto& part : mesh.SkinParts())
    {
        CHECK(part.bindBounds.min.Length() < 200.f);
        CHECK(part.bindBounds.max.Length() < 200.f);
    }
}

} // namespace tests
