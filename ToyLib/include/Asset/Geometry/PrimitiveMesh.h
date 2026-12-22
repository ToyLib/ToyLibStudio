#pragma once

#include "Utils/MathUtil.h"
#include <memory>
#include <span>
#include <vector>

namespace toy { class VertexArray; }

namespace toy::geometry
{

// 頂点を共有する三角形と、面の対角線を含まないワイヤー用の線分。
struct PrimitiveMesh
{
    struct Vertex
    {
        Vector3 position;
        Vector3 normal;
        Vector2 uv;
    };
    std::vector<Vertex> vertices;
    std::vector<unsigned> triangles;
    std::vector<unsigned> lines;
};

// 原点中心、Y 軸が高さ方向。平面・円盤・リングの表は +Y。
// 不正な寸法や分割数では空を返す。円周 3..512、半球 1..256 分割。
PrimitiveMesh MakeBoxMesh(const Vector3& size);
PrimitiveMesh MakePlane(float width, float depth);
PrimitiveMesh MakeSphere(float radius, unsigned segments = 32, unsigned hemisphere = 8);
PrimitiveMesh MakeCylinder(float radius, float height, unsigned segments = 32);
PrimitiveMesh MakeCone(float radius, float height, unsigned segments = 32);
// height は両端を含む全高。直径と等しい場合は球。
PrimitiveMesh MakeCapsule(float radius, float height, unsigned segments = 32, unsigned hemisphere = 8);
// innerRadius が 0 の場合は円盤。Polar は U が円周、V が内周から外周への距離。
enum class RingUV { Planar, Polar };
PrimitiveMesh MakeRing(float innerRadius, float outerRadius, unsigned segments = 32,
                       RingUV uv = RingUV::Planar);

// 3 頂点ずつ外積から面法線を生成する。縮退面は除外する。
PrimitiveMesh MakeFlatMesh(std::span<const Vector3> triangles);

// 描画用の頂点配列を作成する。レンダラー初期化後に呼ぶ。空または不正な索引は拒否する。
std::shared_ptr<VertexArray> UploadPrimitive(PrimitiveMesh mesh, bool wire = false);

} // namespace toy::geometry
