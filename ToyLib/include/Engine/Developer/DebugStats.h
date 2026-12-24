#pragma once
#include "Render/RenderStats.h"

namespace toy {

//=============================================================================
// DebugStats
//  開発用モニターに渡すフレーム統計。処理時間はミリ秒、描画回数と描画対象数は個別に集計する。
//=============================================================================
struct DebugStats
{
    float DeltaTimeMs        { 0.0f };
    float FPS                { 0.0f };

    int   ActorCount         { 0 };
    int   ColliderCount      { 0 };
    int   DrawCallCount      { 0 };
    int   DrawObjectCount    { 0 };
    int   OffDrawCallCount   { 0 };
    int   OffDrawObjectCount { 0 };
    int   ShadowDrawCallCount { 0 };
    VKDrawStats vk {};
    int   CaptureCount        { 0 };

    float PhysicsTimeMs      { 0.0f };
    float RenderTimeMs       { 0.0f };
    float RenderWaitTimeMs   { 0.0f };
    float FrameLimitTimeMs   { 0.0f };
    float DeveloperUITimeMs  { 0.0f }; // CPU UI construction, including auxiliary windows
    float AuxiliaryUITimeMs  { 0.0f }; // subset including SDL_RenderPresent
    
    float UpdateGameTimeMs   { 0.0f };
    float ActorUpdateTimeMs  { 0.0f };
    float ActorFinalizeTimeMs { 0.0f };
    float SoundTimeMs        { 0.0f };
    float TimeOfDayTimeMs    { 0.0f };
    float DebugStatsTimeMs   { 0.0f };

    float UpdateTotalTimeMs  { 0.0f };
    
    int ScreenW              { 0 };
    int ScreenH              { 0 };
};

} // namespace toy
