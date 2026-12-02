#pragma once
#include <string>
#include <vector>
#include "OSFile.h"

namespace AndroidJniBridge
{
    bool Initialize(JavaVM* vm, JNIEnv* env, jobject activity);
    void Shutdown();
    JNIEnv* GetJniEnv();
    jobject GetActivity();
    bool SafListDirectory(const char* relativePath, std::vector<AndroidSafEntry>& entries);
    AndroidFileHandle SafOpenFile(const char* relativePath);
    int64_t SafSeek(AndroidFileHandle handle, int64_t offset, int whence);
    size_t SafRead(AndroidFileHandle handle, void* buffer, size_t size);
    void SafClose(AndroidFileHandle handle);
    bool SetGameDataUri(const char* uri);
    const char* GetGameDataUri();
    bool HasGameDataUri();
    const char* GetAppFilesPath();
    const char* GetAppCachePath();
    const char* GetAppDataPath();
    void* GetAssetManager();
    bool AssetExists(const char* path);
    AndroidFileHandle AssetOpen(const char* path);
    int GetApiLevel();
    const char* GetDeviceModel();
    void RequestAudioFocus();
    void AbandonAudioFocus();
    void SetScreenOrientation(int orientation);
    int GetScreenOrientation();
    void Vibrate(int milliseconds);
    void* GetNativeWindow();
    void SetNativeWindow(void* window);
    void ShowSoftKeyboard(bool show);
    bool IsSoftKeyboardVisible();
    void LogInfo(const char* tag, const char* message);
    void LogError(const char* tag, const char* message);
    void LogWarn(const char* tag, const char* message);
}
inline JNIEnv* GetJniEnv() { return AndroidJniBridge::GetJniEnv(); }
inline jobject GetActivity() { return AndroidJniBridge::GetActivity(); }
