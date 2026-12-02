#include "AndroidLifecycle.h"
#include <android/log.h>
#include <chrono>
#include <condition_variable>

#define LOG_TAG "IXRayLifecycle"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)

namespace
{
    std::mutex g_mutex;
    std::condition_variable g_cv;
    AndroidLifecycle::AppState g_app_state = AndroidLifecycle::AppState::Created;
    AndroidLifecycle::SurfaceState g_surface_state = AndroidLifecycle::SurfaceState::None;
    int g_surface_width = 0;
    int g_surface_height = 0;
    bool g_window_focus = false;
    int64_t g_app_start_time = 0;
    int64_t g_resume_time = 0;
    std::vector<AndroidLifecycle::StateChangeCallback> g_state_callbacks;
    std::vector<AndroidLifecycle::SurfaceCallback> g_surface_callbacks;
    std::vector<AndroidLifecycle::MemoryPressureCallback> g_memory_callbacks;
    std::vector<AndroidLifecycle::ConfigChangeCallback> g_config_callbacks;

    void NotifyStateChange(AndroidLifecycle::AppState new_state, AndroidLifecycle::AppState old_state)
    {
        for (auto& cb : g_state_callbacks) {
            try { cb(new_state, old_state); } catch (...) { LOGE("Exception in state change callback"); }
        }
    }
    void NotifySurfaceChange(AndroidLifecycle::SurfaceState state, int width, int height)
    {
        for (auto& cb : g_surface_callbacks) {
            try { cb(state, width, height); } catch (...) { LOGE("Exception in surface callback"); }
        }
    }
}

namespace AndroidLifecycle
{
    void Initialize()
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_app_state != AppState::Created) return;
        auto now = std::chrono::system_clock::now();
        g_app_start_time = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        LOGI("Lifecycle initialized");
    }

    void Shutdown()
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_state_callbacks.clear();
        g_surface_callbacks.clear();
        g_memory_callbacks.clear();
        g_config_callbacks.clear();
        g_app_state = AppState::Destroyed;
        g_surface_state = SurfaceState::None;
        LOGI("Lifecycle shutdown");
    }

    AppState GetAppState() { std::lock_guard<std::mutex> lock(g_mutex); return g_app_state; }
    SurfaceState GetSurfaceState() { std::lock_guard<std::mutex> lock(g_mutex); return g_surface_state; }
    void GetSurfaceSize(int& width, int& height) { std::lock_guard<std::mutex> lock(g_mutex); width = g_surface_width; height = g_surface_height; }

    void RegisterStateChangeCallback(StateChangeCallback callback) { std::lock_guard<std::mutex> lock(g_mutex); g_state_callbacks.push_back(std::move(callback)); }
    void RegisterSurfaceCallback(SurfaceCallback callback) { std::lock_guard<std::mutex> lock(g_mutex); g_surface_callbacks.push_back(std::move(callback)); }
    void RegisterMemoryPressureCallback(MemoryPressureCallback callback) { std::lock_guard<std::mutex> lock(g_mutex); g_memory_callbacks.push_back(std::move(callback)); }
    void RegisterConfigChangeCallback(ConfigChangeCallback callback) { std::lock_guard<std::mutex> lock(g_mutex); g_config_callbacks.push_back(std::move(callback)); }

    void SetAppState(AppState new_state)
    {
        AppState old_state = g_app_state;
        if (old_state == new_state) return;
        g_app_state = new_state;
        if (new_state == AppState::Resumed) {
            auto now = std::chrono::system_clock::now();
            g_resume_time = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        }
        LOGI("App state: %d -> %d", static_cast<int>(old_state), static_cast<int>(new_state));
        std::vector<StateChangeCallback> callbacks;
        { std::lock_guard<std::mutex> lock(g_mutex); callbacks = g_state_callbacks; }
        for (auto& cb : callbacks) { try { cb(new_state, old_state); } catch (...) { LOGE("Exception in state change callback"); } }
        g_cv.notify_all();
    }

    void OnCreate() { LOGI("OnCreate"); }
    void OnStart() { SetAppState(AppState::Started); LOGI("OnStart"); }
    void OnResume() { SetAppState(AppState::Resumed); LOGI("OnResume"); }
    void OnPause() { SetAppState(AppState::Paused); LOGI("OnPause"); }
    void OnStop() { SetAppState(AppState::Stopped); LOGI("OnStop"); }
    void OnDestroy() { SetAppState(AppState::Destroyed); LOGI("OnDestroy"); }

    void OnSurfaceCreated(int width, int height)
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_surface_state = SurfaceState::Created;
        g_surface_width = width;
        g_surface_height = height;
        LOGI("Surface created: %dx%d", width, height);
        std::vector<SurfaceCallback> callbacks = g_surface_callbacks;
        for (auto& cb : callbacks) { try { cb(SurfaceState::Created, width, height); } catch (...) { LOGE("Exception in surface created callback"); } }
    }

    void OnSurfaceChanged(int width, int height)
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_surface_state = SurfaceState::Changed;
        g_surface_width = width;
        g_surface_height = height;
        LOGI("Surface changed: %dx%d", width, height);
        std::vector<SurfaceCallback> callbacks = g_surface_callbacks;
        for (auto& cb : callbacks) { try { cb(SurfaceState::Changed, width, height); } catch (...) { LOGE("Exception in surface changed callback"); } }
    }

    void OnSurfaceDestroyed()
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_surface_state = SurfaceState::Destroyed;
        g_surface_width = 0;
        g_surface_height = 0;
        LOGI("Surface destroyed");
        std::vector<SurfaceCallback> callbacks = g_surface_callbacks;
        for (auto& cb : callbacks) { try { cb(SurfaceState::Destroyed, 0, 0); } catch (...) { LOGE("Exception in surface destroyed callback"); } }
    }

    void OnLowMemory()
    {
        LOGI("OnLowMemory");
        std::vector<MemoryPressureCallback> callbacks;
        { std::lock_guard<std::mutex> lock(g_mutex); callbacks = g_memory_callbacks; }
        for (auto& cb : callbacks) { try { cb(); } catch (...) { LOGE("Exception in low memory callback"); } }
    }

    void OnTrimMemory(int level)
    {
        LOGI("OnTrimMemory: level=%d", level);
        std::vector<MemoryPressureCallback> callbacks;
        { std::lock_guard<std::mutex> lock(g_mutex); callbacks = g_memory_callbacks; }
        for (auto& cb : callbacks) { try { cb(); } catch (...) { LOGE("Exception in trim memory callback"); } }
    }

    void OnConfigurationChanged(int config_changes)
    {
        LOGI("OnConfigurationChanged: 0x%x", config_changes);
        std::vector<ConfigChangeCallback> callbacks;
        { std::lock_guard<std::mutex> lock(g_mutex); callbacks = g_config_callbacks; }
        for (auto& cb : callbacks) { try { cb(config_changes); } catch (...) { LOGE("Exception in config change callback"); } }
    }

    void OnWindowFocusChanged(bool has_focus)
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_window_focus = has_focus;
        LOGI("Window focus: %s", has_focus ? "true" : "false");
    }

    bool WaitForState(AppState target_state, std::chrono::milliseconds timeout)
    {
        std::unique_lock<std::mutex> lock(g_mutex);
        return g_cv.wait_for(lock, timeout, [target_state]() { return g_app_state == target_state; });
    }

    bool IsForeground()
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        return g_app_state == AppState::Resumed && g_window_focus;
    }

    bool HasValidSurface()
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        return g_surface_state == SurfaceState::Created || g_surface_state == SurfaceState::Changed;
    }

    int64_t GetAppStartTime()
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        return g_app_start_time;
    }

    int64_t GetTimeSinceResume()
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_resume_time == 0) return 0;
        auto now = std::chrono::system_clock::now();
        int64_t now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        return now_ms - g_resume_time;
    }
}

extern "C"
{
    void Java_org_ixray_android_IXRayLifecycle_nativeOnCreate(JNIEnv*, jobject) { AndroidLifecycle::OnCreate(); }
    void Java_org_ixray_android_IXRayLifecycle_nativeOnStart(JNIEnv*, jobject) { AndroidLifecycle::OnStart(); }
    void Java_org_ixray_android_IXRayLifecycle_nativeOnResume(JNIEnv*, jobject) { AndroidLifecycle::OnResume(); }
    void Java_org_ixray_android_IXRayLifecycle_nativeOnPause(JNIEnv*, jobject) { AndroidLifecycle::OnPause(); }
    void Java_org_ixray_android_IXRayLifecycle_nativeOnStop(JNIEnv*, jobject) { AndroidLifecycle::OnStop(); }
    void Java_org_ixray_android_IXRayLifecycle_nativeOnDestroy(JNIEnv*, jobject) { AndroidLifecycle::OnDestroy(); }
    void Java_org_ixray_android_IXRayLifecycle_nativeOnSurfaceCreated(JNIEnv*, jobject, jint width, jint height) { AndroidLifecycle::OnSurfaceCreated(static_cast<int>(width), static_cast<int>(height)); }
    void Java_org_ixray_android_IXRayLifecycle_nativeOnSurfaceChanged(JNIEnv*, jobject, jint width, jint height) { AndroidLifecycle::OnSurfaceChanged(static_cast<int>(width), static_cast<int>(height)); }
    void Java_org_ixray_android_IXRayLifecycle_nativeOnSurfaceDestroyed(JNIEnv*, jobject) { AndroidLifecycle::OnSurfaceDestroyed(); }
    void Java_org_ixray_android_IXRayLifecycle_nativeOnLowMemory(JNIEnv*, jobject) { AndroidLifecycle::OnLowMemory(); }
    void Java_org_ixray_android_IXRayLifecycle_nativeOnTrimMemory(JNIEnv*, jobject, jint level) { AndroidLifecycle::OnTrimMemory(static_cast<int>(level)); }
    void Java_org_ixray_android_IXRayLifecycle_nativeOnConfigurationChanged(JNIEnv*, jobject, jint config_changes) { AndroidLifecycle::OnConfigurationChanged(static_cast<int>(config_changes)); }
    void Java_org_ixray_android_IXRayLifecycle_nativeOnWindowFocusChanged(JNIEnv*, jobject, jboolean has_focus) { AndroidLifecycle::OnWindowFocusChanged(static_cast<bool>(has_focus)); }
}
