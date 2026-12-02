#pragma once
#include <fcntl.h>
#include <errno.h>
#include <stdint.h>
#include <utime.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <unistd.h>
#include <dirent.h>
#include <linux/limits.h>
#include <string>
#include <vector>
#include <memory>

#define PLATFORM_SLASH '/'
#define PLATFORM_SLASH_STR "/"
#define xr_fseek fseeko
#define xr_ftell ftello

static constexpr std::uint32_t FILE_BEGIN = 0;
static constexpr std::uint32_t FILE_CURRENT = 1;
static constexpr std::uint32_t FILE_END = 2;
static constexpr std::uint32_t INVALID_SET_FILE_POINTER = (std::uint32_t)-1;

using __int64 = int64_t;
using __time64_t = __int64;
using __time32_t = long;
using _fsize_t = unsigned long;

struct AndroidFileHandle
{
    enum Type { POSIX, SAF, Asset, Memory } type;
    int fd; void* saf_fd; void* asset; const void* mem_data; size_t mem_size, mem_pos;
    AndroidFileHandle() : type(POSIX), fd(-1), saf_fd(nullptr), asset(nullptr), mem_data(nullptr), mem_size(0), mem_pos(0) {}
    explicit AndroidFileHandle(int posix_fd) : type(POSIX), fd(posix_fd), saf_fd(nullptr), asset(nullptr), mem_data(nullptr), mem_size(0), mem_pos(0) {}
    explicit AndroidFileHandle(void* saf_descriptor) : type(SAF), fd(-1), saf_fd(saf_descriptor), asset(nullptr), mem_data(nullptr), mem_size(0), mem_pos(0) {}
    explicit AndroidFileHandle(void* asset_ptr, bool) : type(Asset), fd(-1), saf_fd(nullptr), asset(asset_ptr), mem_data(nullptr), mem_size(0), mem_pos(0) {}
    AndroidFileHandle(const void* data, size_t size) : type(Memory), fd(-1), saf_fd(nullptr), asset(nullptr), mem_data(data), mem_size(size), mem_pos(0) {}
    AndroidFileHandle(AndroidFileHandle&& other) noexcept { *this = std::move(other); }
    AndroidFileHandle& operator=(AndroidFileHandle&& other) noexcept { Close(); type = other.type; fd = other.fd; saf_fd = other.saf_fd; asset = other.asset; mem_data = other.mem_data; mem_size = other.mem_size; mem_pos = other.mem_pos; other.type = Type::Invalid; return *this; }
    ~AndroidFileHandle() { Close(); }
    AndroidFileHandle(const AndroidFileHandle&) = delete;
    AndroidFileHandle& operator=(const AndroidFileHandle&) = delete;
    bool Valid() const { return type != Type::Invalid; }
    Type GetType() const { return type; }
    size_t Read(void* buffer, size_t size);
    size_t Write(const void* buffer, size_t size);
    int64_t Seek(int64_t offset, int whence);
    int64_t Tell() const;
    int64_t Size() const;
    void Close();
    int GetPosixFd() const { return type == Type::Posix ? fd : -1; }
    void* GetSafFd() const { return type == Type::SAF ? saf_fd : nullptr; }
    void* GetAsset() const { return type == Type::Asset ? asset : nullptr; }
};

struct AndroidSafEntry { std::string name; int64_t size = -1; bool directory = false; };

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

namespace Platform
{
    inline const char* ValidPath(const char* path) { return path; }
    inline AndroidFileHandle CreateFile(const char* name, uint32_t access, uint32_t share_mode, uint32_t create_disposition, uint32_t flags);
    inline bool CloseHandle(AndroidFileHandle handle);
    inline size_t ReadFile(AndroidFileHandle handle, void* buffer, size_t size);
    inline size_t WriteFile(AndroidFileHandle handle, const void* buffer, size_t size);
    inline uint32_t SetFilePointer(AndroidFileHandle handle, int64_t distance, uint32_t move_method);
    inline int64_t GetFileSize(AndroidFileHandle handle);
    inline bool GetFileTime(AndroidFileHandle handle, time_t& creation, time_t& last_access, time_t& last_write);
    inline bool CreateDirectory(const char* path);
    inline bool RemoveDirectory(const char* path);
}

using FileHandle = AndroidFileHandle;
using HANDLE = AndroidFileHandle;
#define INVALID_HANDLE_VALUE AndroidFileHandle()

inline FileHandle CreateFileA(const char* lpFileName, uint32_t dwDesiredAccess, uint32_t dwShareMode, void* lpSecurityAttributes, uint32_t dwCreationDisposition, uint32_t dwFlagsAndAttributes, void* hTemplateFile) {
    return Platform::CreateFile(lpFileName, dwDesiredAccess, dwShareMode, dwCreationDisposition, dwFlagsAndAttributes);
}
inline int CloseHandle(HANDLE hObject) { return Platform::CloseHandle(hObject); }
inline int ReadFile(HANDLE hFile, void* lpBuffer, uint32_t nNumberOfBytesToRead, uint32_t* lpNumberOfBytesRead, void* lpOverlapped) {
    size_t result = Platform::ReadFile(hFile, lpBuffer, nNumberOfBytesToRead);
    if (lpNumberOfBytesRead) *lpNumberOfBytesRead = (uint32_t)result;
    return result != (size_t)-1;
}
inline int WriteFile(HANDLE hFile, const void* lpBuffer, uint32_t nNumberOfBytesToWrite, uint32_t* lpNumberOfBytesWritten, void* lpOverlapped) {
    size_t result = Platform::WriteFile(hFile, lpBuffer, nNumberOfBytesToWrite);
    if (lpNumberOfBytesWritten) *lpNumberOfBytesWritten = (uint32_t)result;
    return result != (size_t)-1;
}
inline uint32_t SetFilePointer(HANDLE hFile, int32_t lDistanceToMove, int32_t* lpDistanceToMoveHigh, uint32_t dwMoveMethod) {
    int64_t distance = lDistanceToMove;
    if (lpDistanceToMoveHigh) distance |= (int64_t)*lpDistanceToMoveHigh << 32;
    return Platform::SetFilePointer(hFile, distance, dwMoveMethod);
}
inline int GetFileSizeEx(HANDLE hFile, int64_t* lpFileSize) { int64_t size = Platform::GetFileSize(hFile); if (lpFileSize) *lpFileSize = size; return size >= 0; }
inline int SetEndOfFile(HANDLE hFile) { if (!hFile.Valid() || hFile.GetType() == AndroidFileHandle::SAF) return 0; return ftruncate(hFile.GetPosixFd(), lseek(hFile.GetPosixFd(), 0, SEEK_CUR)) == 0; }
inline int FlushFileBuffers(HANDLE hFile) { if (!hFile.Valid() || hFile.GetType() == AndroidFileHandle::SAF) return 0; return fsync(hFile.GetPosixFd()) == 0; }
