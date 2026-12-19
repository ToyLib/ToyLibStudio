#pragma once

// メッシュ用パイプラインの登録と検索で共有する名前。CW は時計回りを表面とする構成。
namespace toy::vkmesh
{
inline constexpr char Mesh[] = "Mesh";
inline constexpr char MeshCW[] = "Mesh_CW";
inline constexpr char MeshNoCull[] = "Mesh_NoCull";
inline constexpr char Skinned[] = "SkinnedMesh";
inline constexpr char SkinnedCW[] = "SkinnedMesh_CW";
inline constexpr char Alpha[] = "SkinnedMesh_Alpha";
inline constexpr char AlphaCW[] = "SkinnedMesh_Alpha_CW";
inline constexpr char Add[] = "SkinnedMesh_Add";
inline constexpr char ShadowMesh[] = "ShadowMesh";
inline constexpr char ShadowSkinned[] = "ShadowSkinned";
}
