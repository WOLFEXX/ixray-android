#pragma once

#include <functional>
#include <mutex>
#include <atomic>
#include <thread>

namespace AndroidLifecycle
{
    enum class AppState
    {
        Created,
        Started,
        Resumed,
        Paused,
        Stopped,
        Destroyed
    };

    enum class SurfaceState
    {
        None,
        Created,
        Changed,
        Destroyed
    };

    using StateChangeCallback = std::function<void(AppState new_state, AppState old_state)>;
    using SurfaceCallback = std::function<void(SurfaceState state, int width, int height)>;
    using MemoryPressureCallback = std::function<void()>;
    using ConfigChangeCallback = std::function<void(int config_changes)>;

    void Initialize();
    void Shutdown();
    AppState GetAppState();
    SurfaceState GetSurfaceState();
    void GetSurfaceSize(int& width, int& height);
    void RegisterStateChangeCallback(StateChangeCallback callback);
    void RegisterSurfaceCallback(SurfaceCallback callback);
    void RegisterMemoryPressureCallback(MemoryPressureCallback callback);
    void RegisterConfigChangeCallback(ConfigChangeCallback callback);
    void OnCreate();
    void OnStart();
    void OnResume();
    void OnPause();
    void OnStop();
    void OnDestroy();
    void OnSurfaceCreated(int width, int height);
    void OnSurfaceChanged(int width, int height);
    void OnSurfaceDestroyed();
    void OnLowMemory();
    void OnTrimMemory(int level);
    void OnConfigurationChanged(int config_changes);
    void OnWindowFocusChanged(bool has_focus);
    bool WaitForState(AppState target_state, std::chrono::milliseconds timeout = std::chrono::seconds(5));
    bool IsForeground();
    bool HasValidSurface();
    int64_t GetAppStartTime();
    int64_t GetTimeSinceResume();
}

extern "C"
{
    void Java_org_ixray_android_IXRayLifecycle_nativeOnCreate(JNIEnv*, jobject);
    void Java_org_ixray_android_IXRayLifecycle_nativeOnStart(JNIEnv*, jobject);
    void Java_org_ixray_android_IXRayLifecycle_nativeOnResume(JNIEnv*, jobject);
    void Java_org_ixray_android_IXRayLifecycle_nativeOnPause(JNIEnv*, jobject);
    void Java_org_ixray_android_IXRayLifecycle_nativeOnStop(JNIEnv*, jobject);
    void Java_org_ixray_android_IXRayLifecycle_nativeOnDestroy(JNIEnv*, jobject);
    void Java_org_ixray_android_IXRayLifecycle_nativeOnSurfaceCreated(JNIEnv*, jobject, jint, jint);
    void Java_org_ixray_android_IXRayLifecycle_nativeOnSurfaceChanged(JNIEnv*, jobject, jint, jint);
    void Java_org_ixray_android_IXRayLifecycle_nativeOnSurfaceDestroyed(JNIEnv*, jobject);
    void Java_org_ixray_android_IXRayLifecycle_nativeOnLowMemory(JNIEnv*, jobject);
    void Java_org_ixray_android_IXRayLifecycle_nativeOnTrimMemory(JNIEnv*, jobject, jint);
    void Java_org_ixray_android_IXRayLifecycle_nativeOnConfigurationChanged(JNIEnv*, jobject, jint);
    void Java_org_ixray_android_IXRayLifecycle_nativeOnWindowFocusChanged(JNIEnv*, jobject, jboolean);
}
