#pragma once
#include "Render/RenderStats.h"

namespace toy {

//=============================================================================
// DebugStats
//  開発用モニターに渡すフレーム統計。処理時間はミリ秒、描画回数と描画対象数は個別に集計する。
//=============================================================================
struct DebugStats
{
    float DeltaTimeMs{};
    float FPS{};

    int   ActorCount{};
    int   ColliderCount{};
    int   DrawCallCount{};
    int   DrawObjectCount{};
    int   OffDrawCallCount{};
    int   OffDrawObjectCount{};
    int   ShadowDrawCallCount{};
    VKDrawStats vk{};
    int   CaptureCount{};

    float PhysicsTimeMs{};
    float RenderTimeMs{};
    float RenderWaitTimeMs{};
    float FrameLimitTimeMs{};
    float DeveloperUITimeMs{}; // CPU UI construction, including auxiliary windows
    float AuxiliaryUITimeMs{}; // subset including SDL_RenderPresent
    
    float UpdateGameTimeMs{};
    float ActorUpdateTimeMs{};
    float ActorFinalizeTimeMs{};
    float SoundTimeMs{};
    float TimeOfDayTimeMs{};
    float DebugStatsTimeMs{};

    float UpdateTotalTimeMs{};
    
    int ScreenW{};
    int ScreenH{};
};

} // namespace toy
