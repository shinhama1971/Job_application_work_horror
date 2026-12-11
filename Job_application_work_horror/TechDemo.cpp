// ゲーム本編で使用する描画方式の既定値。
#include "TechDemo.h"
#include "CaptureMode.h"

namespace Tools::TechDemo
{
    namespace
    {
        // デバッグ画面で選んだ方式（-1 なら選んでいない）
        int g_ShadowModeOverride = -1;
        int g_ReflectionMethodOverride = -1;
        int g_RayTracingOverride = -1;
    }

    ReflectionMethod GetReflectionMethod()
    {
        // 撮影・計測の起動オプション（--reflection）が一番強く、次にデバッグ画面、どちらもなければ既定
        const int reflectionOverride = Tools::CaptureMode::GetReflectionMethodOverride();
        if (reflectionOverride >= 0)
        {
            return static_cast<ReflectionMethod>(reflectionOverride);
        }
        return g_ReflectionMethodOverride >= 0
            ? static_cast<ReflectionMethod>(g_ReflectionMethodOverride)
            : DefaultReflectionMethod;
    }

    ShadowMode GetShadowMode()
    {
        return g_ShadowModeOverride >= 0 ? static_cast<ShadowMode>(g_ShadowModeOverride) : DefaultShadowMode;
    }

    void SetShadowModeOverride(int mode)
    {
        g_ShadowModeOverride = mode;
    }

    void SetReflectionMethodOverride(int method)
    {
        g_ReflectionMethodOverride = method;
    }

    bool UseRayTracedReflections()
    {
        if (!Tools::CaptureMode::UsesRayTracing())
        {
            return false;
        }
        return g_RayTracingOverride != 0;
    }

    void SetRayTracingOverride(int enabled)
    {
        g_RayTracingOverride = enabled;
    }
}
