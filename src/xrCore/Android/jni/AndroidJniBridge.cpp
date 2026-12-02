#include "AndroidJniBridge.h"
#include <android/log.h>
#include <jni.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/native_window_jni.h>
#include <mutex>
#include <unordered_map>

#define LOG_TAG "IXRayJniBridge"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)

namespace { JavaVM* g_vm = nullptr; jobject g_activity = nullptr; jclass g_activity_class = nullptr; jmethodID m_listGameDataDirectory = nullptr, m_openGameDataFile = nullptr, m_getAppFilesPath = nullptr, m_getAppCachePath = nullptr, m_getAppDataPath = nullptr, m_setGameDataUri = nullptr, m_getGameDataUri = nullptr, m_hasGameDataUri = nullptr, m_vibrate = nullptr, m_showSoftKeyboard = nullptr, m_isSoftKeyboardVisible = nullptr, m_requestAudioFocus = nullptr, m_abandonAudioFocus = nullptr, m_setScreenOrientation = nullptr, m_getScreenOrientation = nullptr; struct SafFdEntry { jobject parcel_fd; int fd; }; std::mutex g_saf_mutex; std::unordered_map<int, SafFdEntry> g_saf_fds; int g_next_saf_fd = 1000; bool ClearPendingException(JNIEnv* env, const char* op) { if (!env->ExceptionCheck()) return false; env->ExceptionDescribe(); env->ExceptionClear(); LOGE("JNI exception during %s", op); return true; } JNIEnv* GetJniEnvInternal() { if (!g_vm) return nullptr; JNIEnv* env = nullptr; jint result = g_vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6); if (result == JNI_EDETACHED) { if (g_vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return nullptr; } else if (result != JNI_OK) { return nullptr; } return env; } }

namespace AndroidJniBridge {
bool Initialize(JavaVM* vm, JNIEnv* env, jobject activity) {
    g_vm = vm; g_activity = env->NewGlobalRef(activity); if (!g_activity) return false;
    g_activity_class = reinterpret_cast<jclass>(env->NewGlobalRef(env->GetObjectClass(activity))); if (!g_activity_class) return false;
    m_listGameDataDirectory = env->GetMethodID(g_activity_class, "listGameDataDirectory", "(Ljava/lang/String;)[Ljava/lang/String;");
    m_openGameDataFile = env->GetMethodID(g_activity_class, "openGameDataFile", "(Ljava/lang/String;)Landroid/os/ParcelFileDescriptor;");
    m_getAppFilesPath = env->GetMethodID(g_activity_class, "getAppFilesPath", "()Ljava/lang/String;");
    m_getAppCachePath = env->GetMethodID(g_activity_class, "getAppCachePath", "()Ljava/lang/String;");
    m_getAppDataPath = env->GetMethodID(g_activity_class, "getAppDataPath", "()Ljava/lang/String;");
    m_setGameDataUri = env->GetMethodID(g_activity_class, "setGameDataUri", "(Ljava/lang/String;)Z");
    m_getGameDataUri = env->GetMethodID(g_activity_class, "getGameDataUri", "()Ljava/lang/String;");
    m_hasGameDataUri = env->GetMethodID(g_activity_class, "hasGameDataUri", "()Z");
    m_vibrate = env->GetMethodID(g_activity_class, "vibrate", "(I)V");
    m_showSoftKeyboard = env->GetMethodID(g_activity_class, "showSoftKeyboard", "(Z)V");
    m_isSoftKeyboardVisible = env->GetMethodID(g_activity_class, "isSoftKeyboardVisible", "()Z");
    m_requestAudioFocus = env->GetMethodID(g_activity_class, "requestAudioFocus", "()V");
    m_abandonAudioFocus = env->GetMethodID(g_activity_class, "abandonAudioFocus", "()V");
    m_setScreenOrientation = env->GetMethodID(g_activity_class, "setScreenOrientation", "(I)V");
    m_getScreenOrientation = env->GetMethodID(g_activity_class, "getScreenOrientation", "()I");
    LOGI("JNI Bridge initialized"); return true;
}
void Shutdown() {
    JNIEnv* env = GetJniEnvInternal(); if (!env) return;
    std::lock_guard<std::mutex> lock(g_saf_mutex);
    for (auto& [fd, entry] : g_saf_fds) { if (entry.parcel_fd) { jclass pfd_class = env->GetObjectClass(entry.parcel_fd); jmethodID close_method = env->GetMethodID(pfd_class, "close", "()V"); if (close_method) { env->CallVoidMethod(entry.parcel_fd, close_method); } env->DeleteGlobalRef(entry.parcel_fd); } }
    g_saf_fds.clear(); if (g_activity) { env->DeleteGlobalRef(g_activity); g_activity = nullptr; } if (g_activity_class) { env->DeleteGlobalRef(g_activity_class); g_activity_class = nullptr; } g_vm = nullptr; LOGI("JNI Bridge shutdown");
}
JNIEnv* GetJniEnv() { return GetJniEnvInternal(); }
jobject GetActivity() { return g_activity; }

bool SafListDirectory(const char* relativePath, std::vector<AndroidSafEntry>& entries) {
    JNIEnv* env = GetJniEnvInternal(); if (!env || !m_listGameDataDirectory || !g_activity) return false;
    entries.clear(); jstring path = relativePath ? env->NewStringUTF(relativePath) : env->NewStringUTF("");
    jobjectArray result = static_cast<jobjectArray>(env->CallObjectMethod(g_activity, m_listGameDataDirectory, path)); env->DeleteLocalRef(path);
    if (env->ExceptionCheck() || !result) return false;
    jsize count = env->GetArrayLength(result); if (count % 3 != 0) return false;
    for (jsize i = 0; i < count; i += 3) {
        jstring name_str = static_cast<jstring>(env->GetObjectArrayElement(result, i));
        jstring size_str = static_cast<jstring>(env->GetObjectArrayElement(result, i + 1));
        jstring dir_str = static_cast<jstring>(env->GetObjectArrayElement(result, i + 2));
        if (!name_str || !size_str || !dir_str) continue;
        const char* name_cstr = env->GetStringUTFChars(name_str, nullptr);
        const char* size_cstr = env->GetStringUTFChars(size_str, nullptr);
        const char* dir_cstr = env->GetStringUTFChars(dir_str, nullptr);
        AndroidSafEntry entry; entry.name = name_cstr ? name_cstr : ""; entry.size = size_cstr ? std::strtoll(size_cstr, nullptr, 10) : -1; entry.directory = dir_cstr && strcmp(dir_cstr, "true") == 0;
        if (name_cstr) env->ReleaseStringUTFChars(name_str, name_cstr); if (size_cstr) env->ReleaseStringUTFChars(size_str, size_cstr); if (dir_cstr) env->ReleaseStringUTFChars(dir_str, dir_cstr);
        env->DeleteLocalRef(name_str); env->DeleteLocalRef(size_str); env->DeleteLocalRef(dir_str); entries.push_back(std::move(entry));
    } env->DeleteLocalRef(result); return true;
}

AndroidFileHandle SafOpenFile(const char* relativePath) {
    JNIEnv* env = GetJniEnvInternal(); if (!env || !m_openGameDataFile || !g_activity) return AndroidFileHandle();
    jstring path = env->NewStringUTF(relativePath ? relativePath : "");
    jobject pfd = env->CallObjectMethod(g_activity, m_openGameDataFile, path); env->DeleteLocalRef(path);
    if (env->ExceptionCheck() || !pfd) return AndroidFileHandle();
    jclass pfd_class = env->GetObjectClass(pfd); jmethodID get_fd = env->GetMethodID(pfd_class, "getFd", "()I");
    if (env->ExceptionCheck() || !get_fd) { env->DeleteLocalRef(pfd); return AndroidFileHandle(); }
    jint fd = env->CallIntMethod(pfd, get_fd); if (env->ExceptionCheck() || fd < 0) { env->DeleteLocalRef(pfd); return AndroidFileHandle(); }
    std::lock_guard<std::mutex> lock(g_saf_mutex); int our_fd = g_next_saf_fd++; SafFdEntry entry; entry.parcel_fd = env->NewGlobalRef(pfd); entry.fd = fd; g_saf_fds[our_fd] = std::move(entry); env->DeleteLocalRef(pfd); return AndroidFileHandle(our_fd);
}

int64_t SafSeek(AndroidFileHandle handle, int64_t offset, int whence) {
    std::lock_guard<std::mutex> lock(g_saf_mutex); auto it = g_saf_fds.find(handle.GetPosixFd()); if (it == g_saf_fds.end()) return -1; return lseek(it->second.fd, offset, whence);
}
size_t SafRead(AndroidFileHandle handle, void* buffer, size_t size) {
    std::lock_guard<std::mutex> lock(g_saf_mutex); auto it = g_saf_fds.find(handle.GetPosixFd()); if (it == g_saf_fds.end()) return (size_t)-1; ssize_t result = read(it->second.fd, buffer, size); return result == -1 ? (size_t)-1 : (size_t)result;
}
void SafClose(AndroidFileHandle handle) {
    std::lock_guard<std::mutex> lock(g_saf_mutex); auto it = g_saf_fds.find(handle.GetPosixFd()); if (it == g_saf_fds.end()) return; JNIEnv* env = GetJniEnvInternal(); if (env && it->second.parcel_fd) { jclass pfd_class = env->GetObjectClass(it->second.parcel_fd); jmethodID close_method = env->GetMethodID(pfd_class, "close", "()V"); if (close_method) { env->CallVoidMethod(it->second.parcel_fd, close_method); } env->DeleteGlobalRef(it->second.parcel_fd); } g_saf_fds.erase(it); }
bool SetGameDataUri(const char* uri) { JNIEnv* env = GetJniEnvInternal(); if (!env || !m_setGameDataUri || !g_activity || !uri) return false; jstring juri = env->NewStringUTF(uri); jboolean result = env->CallBooleanMethod(g_activity, m_setGameDataUri, juri); env->DeleteLocalRef(juri); return result == JNI_TRUE; }
const char* GetGameDataUri() { static std::string cached; JNIEnv* env = GetJniEnvInternal(); if (!env || !m_getGameDataUri || !g_activity) return nullptr; jstring juri = static_cast<jstring>(env->CallObjectMethod(g_activity, m_getGameDataUri)); if (env->ExceptionCheck() || !juri) return nullptr; const char* uri_cstr = env->GetStringUTFChars(juri, nullptr); if (uri_cstr) { cached = uri_cstr; env->ReleaseStringUTFChars(juri, uri_cstr); } env->DeleteLocalRef(juri); return cached.empty() ? nullptr : cached.c_str(); }
bool HasGameDataUri() { JNIEnv* env = GetJniEnvInternal(); if (!env || !m_hasGameDataUri || !g_activity) return false; jboolean result = env->CallBooleanMethod(g_activity, m_hasGameDataUri); return result == JNI_TRUE; }
const char* GetAppFilesPath() { static std::string cached; JNIEnv* env = GetJniEnvInternal(); if (!env || !m_getAppFilesPath || !g_activity) return nullptr; jstring jpath = static_cast<jstring>(env->CallObjectMethod(g_activity, m_getAppFilesPath)); if (env->ExceptionCheck() || !jpath) return nullptr; const char* path_cstr = env->GetStringUTFChars(jpath, nullptr); if (path_cstr) { cached = path_cstr; env->ReleaseStringUTFChars(jpath, path_cstr); } env->DeleteLocalRef(jpath); return cached.empty() ? nullptr : cached.c_str(); }
const char* GetAppCachePath() { static std::string cached; JNIEnv* env = GetJniEnvInternal(); if (!env || !m_getAppCachePath || !g_activity) return nullptr; jstring jpath = static_cast<jstring>(env->CallObjectMethod(g_activity, m_getAppCachePath)); if (env->ExceptionCheck() || !jpath) return nullptr; const char* path_cstr = env->GetStringUTFChars(jpath, nullptr); if (path_cstr) { cached = path_cstr; env->ReleaseStringUTFChars(jpath, path_cstr); } env->DeleteLocalRef(jpath); return cached.empty() ? nullptr : cached.c_str(); }
const char* GetAppDataPath() { static std::string cached; JNIEnv* env = GetJniEnvInternal(); if (!env || !m_getAppDataPath || !g_activity) return nullptr; jstring jpath = static_cast<jstring>(env->CallObjectMethod(g_activity, m_getAppDataPath)); if (env->ExceptionCheck() || !jpath) return nullptr; const char* path_cstr = env->GetStringUTFChars(jpath, nullptr); if (path_cstr) { cached = path_cstr; env->ReleaseStringUTFChars(jpath, path_cstr); } env->DeleteLocalRef(jpath); return cached.empty() ? nullptr : cached.c_str(); }
void* GetAssetManager() { JNIEnv* env = GetJniEnvInternal(); if (!env || !g_activity) return nullptr; jclass activity_class = env->GetObjectClass(g_activity); jmethodID get_assets = env->GetMethodID(activity_class, "getAssets", "()Landroid/content/res/AssetManager;"); if (!get_assets) return nullptr; jobject assets = env->CallObjectMethod(g_activity, get_assets); if (!assets) return nullptr; jobject global_assets = env->NewGlobalRef(assets); return AAssetManager_fromJava(env, global_assets); }
int GetApiLevel() { JNIEnv* env = GetJniEnvInternal(); if (!env) return 0; jclass build_version = env->FindClass("android/os/Build$VERSION"); if (!build_version) return 0; jfieldID sdk_int = env->GetStaticFieldID(build_version, "SDK_INT", "I"); if (!sdk_int) return 0; return env->GetStaticIntField(build_version, sdk_int); }
const char* GetDeviceModel() { static std::string cached; JNIEnv* env = GetJniEnvInternal(); if (!env) return nullptr; jclass build = env->FindClass("android/os/Build"); if (!build) return nullptr; jfieldID model_field = env->GetStaticFieldID(build, "MODEL", "Ljava/lang/String;"); if (!model_field) return nullptr; jstring model = static_cast<jstring>(env->GetStaticObjectField(build, model_field)); if (!model) return nullptr; const char* model_cstr = env->GetStringUTFChars(model, nullptr); if (model_cstr) { cached = model_cstr; env->ReleaseStringUTFChars(model, model_cstr); } env->DeleteLocalRef(model); return cached.empty() ? nullptr : cached.c_str(); }
void RequestAudioFocus() { JNIEnv* env = GetJniEnvInternal(); if (env && m_requestAudioFocus && g_activity) env->CallVoidMethod(g_activity, m_requestAudioFocus); }
void AbandonAudioFocus() { JNIEnv* env = GetJniEnvInternal(); if (env && m_abandonAudioFocus && g_activity) env->CallVoidMethod(g_activity, m_abandonAudioFocus); }
void SetScreenOrientation(int orientation) { JNIEnv* env = GetJniEnvInternal(); if (env && m_setScreenOrientation && g_activity) env->CallVoidMethod(g_activity, m_setScreenOrientation, orientation); }
int GetScreenOrientation() { JNIEnv* env = GetJniEnvInternal(); if (!env || !m_getScreenOrientation || !g_activity) return 0; jint result = env->CallIntMethod(g_activity, m_getScreenOrientation); return result; }
void Vibrate(int milliseconds) { JNIEnv* env = GetJniEnvInternal(); if (env && m_vibrate && g_activity) env->CallVoidMethod(g_activity, m_vibrate, milliseconds); }
void* GetNativeWindow() { return nullptr; }
void SetNativeWindow(void* window) {}
void ShowSoftKeyboard(bool show) { JNIEnv* env = GetJniEnvInternal(); if (env && m_showSoftKeyboard && g_activity) env->CallVoidMethod(g_activity, m_showSoftKeyboard, show); }
bool IsSoftKeyboardVisible() { JNIEnv* env = GetJniEnvInternal(); if (!env || !m_isSoftKeyboardVisible || !g_activity) return false; jboolean result = env->CallBooleanMethod(g_activity, m_isSoftKeyboardVisible); return result == JNI_TRUE; }
void LogInfo(const char* tag, const char* message) { if (tag && message) __android_log_print(ANDROID_LOG_INFO, tag, "%s", message); }
void LogError(const char* tag, const char* message) { if (tag && message) __android_log_print(ANDROID_LOG_ERROR, tag, "%s", message); }
void LogWarn(const char* tag, const char* message) { if (tag && message) __android_log_print(ANDROID_LOG_WARN, tag, "%s", message); }
}
