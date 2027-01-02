#include "Utils/Log.h"
#include "Asset/Geometry/Mesh.h"
#include "Asset/Geometry/Bone.h"
#include "Asset/Geometry/VertexArray.h"
#include "Asset/Material/Material.h"
#include "Asset/AssetManager.h"
#include "Utils/StringUtil.h"

// cgltf の実装はこの翻訳単位だけで生成する。公開ヘッダーにはパーサーの型を出さない。
#define CGLTF_IMPLEMENTATION
#include "cgltf.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <string_view>

namespace toy {
namespace {
// 変換途中でも同じ経路で読み込みを中断する。LoadGltf が理由にファイル名を添えて報告し、
// 呼び出し元の Mesh::Load が途中まで構築した描画データを破棄する。
void Require(bool ok, std::string_view reason)
{
    if (!ok)
    {
        throw std::runtime_error(std::string(reason));
    }
}

// count は頂点数やキー数などの要素数。VEC3 なら戻り値は count × 3 個の float になる。
// ストライドや整数値の正規化は cgltf に任せ、以降は連続した成分として扱う。
std::vector<float> Read(const cgltf_accessor* accessor, cgltf_type type, size_t count)
{
    Require(accessor && accessor->type == type && accessor->count == count, "invalid accessor");
    std::vector<float> values(count * cgltf_num_components(type));
    Require(cgltf_accessor_unpack_floats(accessor, values.data(), values.size()) == values.size(),
            "cannot read accessor");
    return values;
}

// glTF の列優先行列を ToyLib の行ベクトル規約で読み、左手系では Z を反転する。
struct Basis
{
    // 右手系を保つ場合は +1、左手系に変換する場合は -1。頂点、初期姿勢、
    // 逆バインド行列、アニメーションキーに同じ基底変換を適用する。
    float z;
    // 列優先の配列を行ごとに読むと行ベクトル用の転置が得られる。
    // 前後から Z 反転行列を掛けると、行と列の片方だけが Z の成分で符号が変わる。
    Matrix4 Matrix(const float* v) const
    {
        Matrix4 result;
        for (int i = 0; i < 4; ++i)
        {
            for (int j = 0; j < 4; ++j)
            {
                result.mat[i][j] = v[i*4+j] * ((i == 2) != (j == 2) ? z : 1.f);
            }
        }
        return result;
    }
    Vector3 Position(const float* v) const { return Vector3(v[0], v[1], z*v[2]); }
    // Z 軸を反転した基底で同じ回転を表すには、回転軸の X・Y 成分の符号を変える。
    Quaternion Rotation(const float* v) const
    {
        Quaternion q(z*v[0], z*v[1], v[2], v[3]);
        q.Normalize();
        return q;
    }
};

// 参照される頂点だけを元の順に詰める。描画属性のビット列を比較し、
// UV の継ぎ目・法線の境界・スキンの違いは残す。三角形の順序は変えない。
// 各属性配列の先頭に結果を詰め、indices を新しい頂点番号に書き換える。
// 戻り値が有効な頂点数。スキン付きの場合は joints と weights を対で渡す。
unsigned CompactVertices(std::vector<unsigned>& indices, float* positions, float* normals,
                         float* uvs, unsigned count, unsigned* joints = nullptr, float* weights = nullptr)
{
    constexpr unsigned unused = std::numeric_limits<unsigned>::max();
    std::vector<unsigned> remap(count, unused);
    for (auto i : indices)
    {
        remap[i] = 0;
    }

    // 出力頂点は最大でも min(入力頂点数, 索引数)。空きが半分以上になるよう確保する。
    const size_t capacity = std::bit_ceil(2 * std::min<size_t>(count, indices.size()));
    const size_t mask = capacity - 1;
    std::vector<unsigned> table(capacity, unused);
    unsigned written = 0;
    for (size_t i = 0; i < count; ++i)
    {
        if (remap[i] == unused)
        {
            continue;
        }
        auto same = [&](size_t j) {
            auto equal = [&](const auto* data, size_t width) {
                return std::memcmp(data + width * i, data + width * j, width * sizeof(*data)) == 0;
            };
            return equal(positions, 3) && equal(normals, 3) && equal(uvs, 2) &&
                   (!joints || (equal(joints, NUM_BONES_PER_VERTEX) && equal(weights, NUM_BONES_PER_VERTEX)));
        };

        // 座標は候補の検索だけに使い、同じ位置でも全属性が一致するまで探す。
        const std::string_view xyz(reinterpret_cast<const char*>(positions + 3 * i), 3 * sizeof(float));
        size_t slot = std::hash<std::string_view>{}(xyz) & mask;
        while (table[slot] != unused && !same(table[slot]))
        {
            slot = (slot + 1) & mask;
        }
        if (table[slot] == unused)
        {
            // 常に written <= i なので未処理の入力を上書きしない。
            if (written != i)
            {
                auto copy = [&](auto* data, size_t width) {
                    std::copy_n(data + width * i, width, data + width * written);
                };
                copy(positions, 3);
                copy(normals, 3);
                copy(uvs, 2);
                if (joints)
                {
                    copy(joints, NUM_BONES_PER_VERTEX);
                    copy(weights, NUM_BONES_PER_VERTEX);
                }
            }
            table[slot] = written++;
        }
        remap[i] = table[slot];
    }
    for (auto& i : indices)
    {
        i = remap[i];
    }
    return written;
}

// NORMAL がない場合だけ、座標系や巻き順を変える前の三角形から法線を作る。
// 外積を単位化せずに共有頂点へ加算し、面積の大きい面ほど強く反映する。
std::vector<float> SmoothNormals(const std::vector<float>& positions,
                                 const std::vector<unsigned>& indices)
{
    std::vector<Vector3> normals(positions.size()/3, Vector3::Zero);
    auto point = [&](unsigned i) {
        return Vector3(positions[3*i], positions[3*i+1], positions[3*i+2]);
    };
    for (size_t i = 0; i < indices.size(); i += 3)
    {
        const auto a = indices[i], b = indices[i+1], c = indices[i+2];
        const auto n = Vector3::Cross(point(b)-point(a), point(c)-point(a));
        normals[a] += n;
        normals[b] += n;
        normals[c] += n;
    }
    std::vector<float> result;
    result.reserve(positions.size());
    for (auto n : normals)
    {
        if (n.LengthSq() > 0)
        {
            n.Normalize();
        }
        else
        {
            n = Vector3::UnitZ;
        }
        result.insert(result.end(), {n.x, n.y, n.z});
    }
    return result;
}
}

// 1 ファイルの変換中だけ使う作業領域。選択シーンの階層とスキンを先に確定し、
// 頂点やクリップから参照できる状態にする。cgltf のポインターは Mesh に保存しない。
struct Mesh::GltfLoader
{
    Mesh& mesh;
    AssetManager& assets;
    const std::string& path;
    const cgltf_data& data;
    Basis basis;
    // glTF の skin 番号 → Mesh 全体の行列パレットの先頭。未登録は -1。
    std::vector<int> skinOffsets;
    // 選択シーンのルートから到達したノードだけを描画対象にする。添字は glTF のノード番号。
    std::vector<bool> active;
    std::vector<Matrix4> bindPose;

    void Build();
    void Node(const cgltf_node& node, int parent);
    void Skin(const cgltf_skin& skin);
    void Primitive(const cgltf_primitive& primitive, const cgltf_node& node);
    void Materials();
    std::shared_ptr<Texture> Image(const cgltf_image& image);
    void Animations();
};

// ファイルの解析、外部バッファの読み込み、検証を済ませてから Mesh へ変換する。
// cgltf_data はこの関数が所有し、例外で中断した場合もバッファごと解放する。
bool Mesh::LoadGltf(const std::string& fileName, AssetManager& assets, bool isRightHanded)
{
    try
    {
        const auto fullName = assets.ResolveLogicalPath(fileName).string();
        cgltf_options options{};
        cgltf_data* raw = nullptr;
        const auto result = cgltf_parse_file(&options, fullName.c_str(), &raw);
        std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(raw, cgltf_free);
        Require(result == cgltf_result_success, "parse error " + std::to_string(result));
        if (data->extensions_required_count)
        {
            throw std::runtime_error(std::string("unsupported required extension: ") + data->extensions_required[0]);
        }
        Require(cgltf_load_buffers(&options, raw, fullName.c_str()) == cgltf_result_success,
                "cannot load buffers");
        Require(cgltf_validate(raw) == cgltf_result_success, "invalid glTF");
        GltfLoader loader{*this, assets, fileName, *data, {isRightHanded ? 1.f : -1.f}, {}, {}, {}};
        loader.Build();
        return true;
    }
    catch (const std::exception& error)
    {
        toy::LogError("cgltf: %s: %s", fileName.c_str(), error.what());
        return false;
    }
}

// 既定シーンの指定がなければ先頭を使う。ノード番号を詰め直さず、
// スキンのジョイントとアニメーションの対象が同じ EvalNode を指せるようにする。
void Mesh::GltfLoader::Build()
{
    const auto* scene = data.scene ? data.scene : data.scenes;
    Require(scene && scene->nodes_count, "missing scene roots");
    mesh.mSkeleton.mEvalNodes.resize(data.nodes_count);
    active.resize(data.nodes_count);
    skinOffsets.resize(data.skins_count, -1);
    if (scene->nodes_count == 1)
    {
        mesh.mSkeleton.mRootEvalNodeIndex = static_cast<int>(scene->nodes[0] - data.nodes);
        Node(*scene->nodes[0], -1);
        // 単一ルートでは初期配置の逆行列を保存し、姿勢評価と静的頂点の両方をルート相対に揃える。
        mesh.mSkeleton.mGlobalInverseTransform = mesh.mSkeleton.mEvalNodes[mesh.mSkeleton.mRootEvalNodeIndex].defaultTransform;
        mesh.mSkeleton.mGlobalInverseTransform.Invert();
        Require(std::isfinite(mesh.mSkeleton.mGlobalInverseTransform.mat[3][3]), "singular root transform");
    }
    else
    {
        // 複数ルートを単位行列の親にまとめる。末尾に追加すれば元のノード番号は変わらない。
        mesh.mSkeleton.mRootEvalNodeIndex = static_cast<int>(data.nodes_count);
        mesh.mSkeleton.mEvalNodes.emplace_back();
        for (size_t i = 0; i < scene->nodes_count; ++i)
        {
            Node(*scene->nodes[i], mesh.mSkeleton.mRootEvalNodeIndex);
        }
    }

    for (size_t i = 0; i < data.nodes_count; ++i)
    {
        if (active[i] && data.nodes[i].skin)
        {
            Skin(*data.nodes[i].skin);
        }
    }

    Materials();
    // メッシュ順を維持し、同じ形状を参照するノードごとに配置を生成する。
    std::vector<std::vector<const cgltf_node*>> instances(data.meshes_count);
    for (size_t i = 0; i < data.nodes_count; ++i)
    {
        const auto& node = data.nodes[i];
        if (active[i] && node.mesh)
        {
            instances[node.mesh - data.meshes].push_back(&node);
        }
    }
    if (!mesh.mSkeleton.mInverseBindMatrices.empty())
    {
        // 描画順に固定パーツの領域を確保。初期姿勢は全パーツで一度だけ評価する。
        for (const auto& nodes : instances)
        {
            for (const auto* node : nodes)
            {
                if (!node->skin && node->mesh->primitives_count)
                {
                    mesh.mSkeleton.mEvalNodes[node - data.nodes].attachmentIndex = static_cast<int>(
                        mesh.mSkeleton.mInverseBindMatrices.size() + mesh.mSkeleton.mAttachmentCount++);
                }
            }
        }
        mesh.ComputeBindPose(bindPose);
    }
    for (size_t m = 0; m < data.meshes_count; ++m)
    {
        const auto& src = data.meshes[m];
        for (const auto* node : instances[m])
        {
            for (size_t j = 0; j < src.primitives_count; ++j)
            {
                Primitive(src.primitives[j], *node);
            }
        }
    }
    Require(!mesh.mVertexArray.empty(), "no mesh in scene");
    Animations();
}

// 親から子へたどり、ローカル行列と移動・回転・拡縮（TRS）の初期値を保存する。
// キーのないノードには行列全体を、部分的に動くノードには未指定成分の初期値を使う。
void Mesh::GltfLoader::Node(const cgltf_node& node, int parent)
{
    const int index = static_cast<int>(&node - data.nodes);
    Require(!active[index], "duplicate scene node");
    active[index] = true;
    auto& dst = mesh.mSkeleton.mEvalNodes[index];
    if (parent >= 0)
    {
        mesh.mSkeleton.mEvalNodes[parent].children.push_back(index);
    }
    if (node.name)
    {
        dst.name = node.name;
    }
    float matrix[16];
    cgltf_node_transform_local(&node, matrix);
    dst.defaultTransform = basis.Matrix(matrix);
    dst.defaultPosition = basis.Position(node.translation);
    dst.defaultRotation = basis.Rotation(node.rotation);
    dst.defaultScale.Set(node.scale[0], node.scale[1], node.scale[2]);
    for (size_t i = 0; i < node.children_count; ++i)
    {
        Node(*node.children[i], index);
    }
}

// 同じ skin を使う複数のメッシュはパレットを共有する。別の skin では同じジョイントでも
// 逆バインド行列が異なる場合があるため、skin ごとに joints の順で領域を確保する。
void Mesh::GltfLoader::Skin(const cgltf_skin& skin)
{
    auto& offset = skinOffsets[&skin - data.skins];
    if (offset >= 0)
    {
        return;
    }
    auto& inverseBinds = mesh.mSkeleton.mInverseBindMatrices;
    offset = static_cast<int>(inverseBinds.size());
    std::vector<float> matrices;
    if (skin.inverse_bind_matrices)
    {
        matrices = Read(skin.inverse_bind_matrices, cgltf_type_mat4, skin.joints_count);
    }
    for (size_t i = 0; i < skin.joints_count; ++i)
    {
        const size_t index = skin.joints[i] - data.nodes;
        Require(active[index], "joint outside active scene");
        auto& node = mesh.mSkeleton.mEvalNodes[index];
        const auto boneIndex = static_cast<uint32_t>(inverseBinds.size());
        node.boneIndices.push_back(boneIndex);
        // 名前検索用には最初の登録を残す。姿勢評価では同名ノードを区別できるよう boneIndices を使う。
        mesh.mSkeleton.mBoneMapping.emplace(node.name, boneIndex);
        inverseBinds.push_back(matrices.empty() ? Matrix4::Identity : basis.Matrix(matrices.data() + 16 * i));
    }
}

// 1 プリミティブを 1 個の VertexArray に変換する。インデックスのない入力も連番に揃え、
// 法線生成、巻き順の調整、重複頂点の統合を同じ手順で処理する。
void Mesh::GltfLoader::Primitive(const cgltf_primitive& primitive, const cgltf_node& node)
{
    Require(primitive.type == cgltf_primitive_type_triangles, "expected triangle list");
    Require(!primitive.targets_count, "morph targets are unsupported");
    const auto* position = cgltf_find_accessor(&primitive, cgltf_attribute_type_position, 0);
    Require(position && position->count && position->count <= std::numeric_limits<unsigned>::max(),
            "invalid vertex count");
    const auto count = static_cast<unsigned>(position->count);
    auto positions = Read(position, cgltf_type_vec3, count);
    const size_t indexCount = primitive.indices ? primitive.indices->count : count;
    Require(indexCount && indexCount % 3 == 0 && indexCount <= std::numeric_limits<unsigned>::max(),
            "invalid index count");
    const auto size = static_cast<unsigned>(indexCount);
    std::vector<unsigned> indices(size);
    if (primitive.indices)
    {
        Require(primitive.indices->type == cgltf_type_scalar &&
                cgltf_accessor_unpack_indices(primitive.indices, indices.data(), sizeof(unsigned), size) == size,
                "unsupported index accessor");
        Require(*std::max_element(indices.begin(), indices.end()) < count, "index out of range");
    }
    else
    {
        std::iota(indices.begin(), indices.end(), 0u);
    }

    const auto* normal = cgltf_find_accessor(&primitive, cgltf_attribute_type_normal, 0);
    auto normals = normal ? Read(normal, cgltf_type_vec3, count) : SmoothNormals(positions, indices);
    const auto* uv = cgltf_find_accessor(&primitive, cgltf_attribute_type_texcoord, 0);
    auto uvs = uv ? Read(uv, cgltf_type_vec2, count) : std::vector<float>(2*count, 0.f);

    // 座標系の変換は位置と法線に適用し、UV は glTF の値をそのまま使う。
    for (size_t i = 2; i < positions.size(); i += 3)
    {
        positions[i] *= basis.z;
        normals[i] *= basis.z;
    }
    // Z 反転だけで面の向きが変わる。右手系を保つ場合だけ頂点順を逆にして表面を揃える。
    if (basis.z > 0)
    {
        for (size_t i = 0; i < size; i += 3)
        {
            std::swap(indices[i], indices[i+2]);
        }
    }

    const unsigned part = static_cast<unsigned>(mesh.mVertexArray.size());
    if (mesh.mSkeleton.mInverseBindMatrices.empty())
    {
        // 静的モデルはノード別のパレットを持たないため、ルート相対の配置を頂点に反映。
        float world[16];
        cgltf_node_transform_world(&node, world);
        const Matrix4 transform = basis.Matrix(world) * mesh.mSkeleton.mGlobalInverseTransform;
        Matrix4 inverse = transform;
        inverse.Invert();
        Require(std::isfinite(inverse.mat[3][3]), "singular mesh transform");
        for (size_t i = 0; i < positions.size(); i += 3)
        {
            const auto p = Vector3::Transform(Vector3(positions[i], positions[i+1], positions[i+2]), transform);
            positions[i] = p.x;
            positions[i+1] = p.y;
            positions[i+2] = p.z;
            const Vector3 n(normals[i], normals[i+1], normals[i+2]);
            Vector3 transformed;
            // 非等方スケールでも面と直交するよう、法線には逆転置行列の線形成分だけを掛ける。
            auto axis = [&](int row) {
                return inverse.mat[row][0]*n.x + inverse.mat[row][1]*n.y + inverse.mat[row][2]*n.z;
            };
            transformed.Set(axis(0), axis(1), axis(2));
            if (transformed.LengthSq() > 0)
            {
                transformed.Normalize();
            }
            normals[i] = transformed.x;
            normals[i+1] = transformed.y;
            normals[i+2] = transformed.z;
        }
        const auto vertexCount = CompactVertices(indices, positions.data(), normals.data(),
                                                 uvs.data(), count);
        mesh.mVertexArray.push_back(std::make_shared<VertexArray>(
            vertexCount, positions.data(), normals.data(), uvs.data(), size, indices.data()));
    }
    else
    {
        std::vector<unsigned> ids(count * NUM_BONES_PER_VERTEX);
        std::vector<float> weights(ids.size());
        if (node.skin)
        {
            const auto& skin = *node.skin;
            // JOINTS_0 はこの skin の joints 配列内の番号。描画時に SkinPart の範囲だけを渡すので、
            // 頂点の ID には Mesh 全体のパレットオフセットを加算しない。
            const auto joints = Read(cgltf_find_accessor(&primitive, cgltf_attribute_type_joints, 0),
                                     cgltf_type_vec4, count);
            const auto values = Read(cgltf_find_accessor(&primitive, cgltf_attribute_type_weights, 0),
                                     cgltf_type_vec4, count);
            Require(!cgltf_find_accessor(&primitive, cgltf_attribute_type_joints, 1),
                    "more than four influences per vertex");
            for (size_t i = 0; i < ids.size(); i += NUM_BONES_PER_VERTEX)
            {
                VertexBoneData bone;
                for (unsigned j = 0; j < NUM_BONES_PER_VERTEX; ++j)
                {
                    const float id = joints[i+j];
                    Require(id >= 0 && id < skin.joints_count && std::floor(id) == id, "invalid joint index");
                    bone.IDs[j] = static_cast<unsigned>(id);
                    bone.Weights[j] = values[i+j];
                }
                bone.NormalizeWeights(mesh.mMinBoneWeightThreshold);
                std::copy_n(bone.IDs, NUM_BONES_PER_VERTEX, ids.data()+i);
                std::copy_n(bone.Weights, NUM_BONES_PER_VERTEX, weights.data()+i);
            }
            const auto offset = skinOffsets[&skin - data.skins];
            mesh.mSkinParts.push_back({part, static_cast<size_t>(offset), skin.joints_count});
        }
        else
        {
            // スキン付きモデルに混在する固定パーツ。ノードごとに行列を 1 枚確保し、
            // 同じノードの全プリミティブからローカル ID 0、重み 1 で参照する。
            const auto index = mesh.mSkeleton.mEvalNodes[&node - data.nodes].attachmentIndex;
            for (size_t i = 0; i < weights.size(); i += NUM_BONES_PER_VERTEX)
            {
                weights[i] = 1.f;
            }
            mesh.mSkinParts.push_back({part, static_cast<size_t>(index), 1});
        }
        const auto vertexCount = CompactVertices(indices, positions.data(), normals.data(),
                                                 uvs.data(), count, ids.data(), weights.data());
        auto& draw = mesh.mSkinParts.back();
        for (size_t i = 0; i < vertexCount; ++i)
        {
            const Vector3 local(positions[3*i], positions[3*i+1], positions[3*i+2]);
            Vector3 point = Vector3::Zero;
            for (size_t j = 0; j < NUM_BONES_PER_VERTEX; ++j)
            {
                const auto k = i * NUM_BONES_PER_VERTEX + j;
                if (weights[k] > 0)
                {
                    point += Vector3::Transform(local, bindPose[draw.paletteOffset + ids[k]]) * weights[k];
                }
            }
            auto& box = draw.bindBounds;
            if (!i)
            {
                box.min = box.max = point;
            }
            else
            {
                box.min.Set(std::min(box.min.x, point.x), std::min(box.min.y, point.y), std::min(box.min.z, point.z));
                box.max.Set(std::max(box.max.x, point.x), std::max(box.max.y, point.y), std::max(box.max.z, point.z));
            }
        }
        mesh.mVertexArray.push_back(std::make_shared<VertexArray>(
            vertexCount, positions.data(), normals.data(), uvs.data(), ids.data(), weights.data(), size, indices.data()));
    }
    // VertexArray の MaterialIndex には mMaterials の添字を格納する。省略時は末尾の既定材質を使う。
    const size_t material = primitive.material
        ? static_cast<size_t>(primitive.material - data.materials) : data.materials_count;
    mesh.mVertexArray.back()->SetMaterialIndex(static_cast<unsigned>(material));
}

// 外部画像はモデルの論理パスを基準に解決する。bufferView と data URI の画像は、
// 別モデルの同じ画像番号と衝突しないようモデルパスと画像番号を組にしてキャッシュする。
std::shared_ptr<Texture> Mesh::GltfLoader::Image(const cgltf_image& image)
{
    const auto key = path + "_GLTF_IMAGE_" + std::to_string(&image - data.images);
    if (image.buffer_view)
    {
        return assets.GetEmbeddedTexture(key, cgltf_buffer_view_data(image.buffer_view), image.buffer_view->size);
    }

    Require(image.uri, "image has no source");
    std::string uri(image.uri);
    if (!uri.starts_with("data:"))
    {
        uri.resize(cgltf_decode_uri(uri.data()));
        const auto [textureMount, textureRelative] = assets.SplitPath(StringUtil::GetDirectory(path) + uri);
        return assets.GetTexture(textureMount, textureRelative);
    }

    const auto comma = uri.find(',');
    Require(comma != std::string::npos && std::string_view(uri).substr(0, comma).ends_with(";base64"),
            "expected base64 image");
    const std::string_view encoded(uri.data()+comma+1, uri.size()-comma-1);
    Require(!encoded.empty() && encoded.size()%4 == 0, "invalid base64 length");
    const size_t length = encoded.size()/4*3 - encoded.ends_with("=") - encoded.ends_with("==");
    void* bytes = nullptr;
    cgltf_options options{};
    Require(cgltf_load_buffer_base64(&options, length, encoded.data(), &bytes) == cgltf_result_success,
            "invalid base64 image");
    std::unique_ptr<void, decltype(&std::free)> owner(bytes, std::free);
    return assets.GetEmbeddedTexture(key, static_cast<const uint8_t*>(bytes), length);
}

// glTF の material 番号を保って描画用の Material を作る。ベースカラーを拡散色に、
// 粗さから求めた光沢度を既存シェーダーのスペキュラー指数に変換する。
void Mesh::GltfLoader::Materials()
{
    // 最後の1件は material を省略したプリミティブ用。
    for (size_t i = 0; i <= data.materials_count; ++i)
    {
        auto material = std::make_shared<Material>();
        const auto* src = i < data.materials_count ? &data.materials[i] : nullptr;
        const cgltf_texture* texture = nullptr;
        material->SetDiffuseColor(Vector3(1, 1, 1));
        if (src && src->has_pbr_metallic_roughness)
        {
            const auto& pbr = src->pbr_metallic_roughness;
            const auto& color = pbr.base_color_factor;
            material->SetDiffuseColor(Vector3(color[0], color[1], color[2]));
            const float gloss = 1.f - pbr.roughness_factor;
            material->SetSpecPower(gloss * gloss * 1000.f);
            material->SetSpecularStrength(gloss);
            texture = pbr.base_color_texture.texture;
            Require(!texture || pbr.base_color_texture.texcoord == 0, "only TEXCOORD_0 is supported");
        }
        if (texture)
        {
            Require(texture->image, "missing base color image");
            material->SetDiffuseMap(Image(*texture->image));
        }
        else
        {
            material->SetDiffuseMap(assets.GetWhite1x1Texture());
        }
        material->SetUseTexture(texture != nullptr);
        mesh.mMaterials.push_back(std::move(material));
    }
}

// 再生側がクリップ番号で参照するため、ファイル内のアニメーション順を維持する。
// glTF では移動・回転・拡縮が別々のチャンネルなので、対象ノードごとに 1 つにまとめる。
void Mesh::GltfLoader::Animations()
{
    mesh.mAnimationClips.reserve(data.animations_count);
    for (size_t i = 0; i < data.animations_count; ++i)
    {
        const auto& animation = data.animations[i];
        auto& clip = mesh.mAnimationClips.emplace_back();
        if (animation.name)
        {
            clip.mName = animation.name;
        }
        clip.mChannelByEvalNode.resize(mesh.mSkeleton.mEvalNodes.size(), -1);
        for (size_t j = 0; j < animation.channels_count; ++j)
        {
            const auto& src = animation.channels[j];
            Require(src.target_node && !src.target_node->has_matrix, "expected TRS animation target");
            const auto& sampler = *src.sampler;
            const bool step = sampler.interpolation == cgltf_interpolation_type_step;
            Require(step || sampler.interpolation == cgltf_interpolation_type_linear,
                    "unsupported interpolation in " + clip.mName);
            const auto times = Read(sampler.input, cgltf_type_scalar, sampler.input->count);
            Require(!times.empty() && times.front() >= 0, "invalid key times");
            for (size_t k = 1; k < times.size(); ++k)
            {
                Require(times[k] > times[k-1], "key times must increase");
            }
            // 成分ごとにキーの時刻と個数が異なる。最も遅い終端をクリップ全体の長さとする。
            clip.mDurationSeconds = std::max(clip.mDurationSeconds, times.back());
            auto& index = clip.mChannelByEvalNode[src.target_node - data.nodes];
            if (index < 0)
            {
                index = static_cast<int>(clip.mChannels.size());
                clip.mChannels.emplace_back();
            }
            auto& dst = clip.mChannels[index];
            if (src.target_path == cgltf_animation_path_type_rotation)
            {
                dst.stepRotation = step;
                const auto values = Read(sampler.output, cgltf_type_vec4, times.size());
                dst.rotations.reserve(times.size());
                for (size_t k = 0; k < times.size(); ++k)
                {
                    dst.rotations.push_back({times[k], basis.Rotation(values.data()+4*k)});
                }
            }
            else
            {
                const bool translation = src.target_path == cgltf_animation_path_type_translation;
                Require(translation || src.target_path == cgltf_animation_path_type_scale,
                        "unsupported animation path");
                (translation ? dst.stepPosition : dst.stepScale) = step;
                auto& keys = translation ? dst.positions : dst.scales;
                const auto values = Read(sampler.output, cgltf_type_vec3, times.size());
                keys.reserve(times.size());
                for (size_t k = 0; k < times.size(); ++k)
                {
                    const float* v = values.data()+3*k;
                    keys.push_back({times[k], translation ? basis.Position(v) : Vector3(v[0], v[1], v[2])});
                }
            }
        }
    }
}

} // namespace toy
