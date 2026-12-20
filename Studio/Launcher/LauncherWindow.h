#pragma once

#include "Render/RenderBackendState.h"
#include <span>
#include <string_view>

namespace toy::launcher
{
enum class GearMode { Default, Off, Debug, Full };

// 作品の既定値は Studio 側で管理し、ゲーム本体や次回ビルドの設定には持ち込まない。
constexpr GearMode ResolveGear(std::string_view id, GearMode requested)
{
    if (requested != GearMode::Default)
    {
        return requested;
    }
    return id == "StarRelay" ? GearMode::Off : GearMode::Full;
}

struct LaunchRow
{
    std::string_view id;
    const char* label;
    const char* badge { nullptr };
    bool separatorBefore { false };
    const char* frameworkBadge { nullptr };
    bool sandbox { false };
    bool vulkanOnly { false };
};

struct LaunchRequest
{
    int row { -1 };
    RenderBackendType backend { RenderBackendType::Unknown };
    GearMode gear { GearMode::Default };
};

//=============================================================================
// RunLauncherWindow
//  ゲームまたはツールの選択を待ち、ウィンドウと SDL を終了してから選択行と今回だけの描画 API を返す。
//  selected は初期選択行。tools にはゲーム一覧に続く番号を割り当てる。
//  選択がなければ row は -1 とし、ユーザーが閉じた場合は cancelled を true にする。
//=============================================================================
LaunchRequest RunLauncherWindow(std::span<const LaunchRow> labels, std::span<const LaunchRow> tools,
                      int selected, bool& cancelled, const char* title);

} // namespace toy::launcher
