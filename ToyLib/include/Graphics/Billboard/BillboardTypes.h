#pragma once

namespace toy {

enum class BillboardFacing
{
    YAxis,         // ワールドの Y 軸まわりのみ回転
    CameraFacing,  // カメラ位置に正対
    ScreenAligned  // 画面の水平・垂直に合わせる
};

enum class BillboardShading { Unlit, SimpleLit };
enum class BillboardPivot { Center, BottomCenter };

} // namespace toy
