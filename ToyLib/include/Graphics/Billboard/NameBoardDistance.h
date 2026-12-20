#pragma once

namespace toy {

//=============================================================================
// NameBoardDistance
//  名前表示の距離制限。maxDistance が正なら、その手前の fadeDistance の区間で透明にする。
//  maxDistance が 0 以下の場合は距離で非表示にしない。
//=============================================================================
struct NameBoardDistance
{
    bool operator==(const NameBoardDistance&) const = default;
    float maxDistance  { 0.0f };
    float fadeDistance { 0.0f };
};

} // namespace toy
