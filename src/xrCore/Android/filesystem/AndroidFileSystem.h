#pragma once
#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <cstdint>
#include "AndroidJniBridge.h"

namespace AndroidFileSystem {
    class FileHandle {
    public:
        enum class Type { Invalid, Posix, Saf, Asset, Memory };
        FileHandle() = default;
        FileHandle(int posix_fd) : m_type(Type::Posix), m_posix_fd(posix_fd) {}
        FileHandle(void* saf_fd) : m_type(Type::Saf), m_saf_fd(saf_fd) {}
        FileHandle(void* asset, bool) : m_type(Type::Asset), m_asset(asset) {}
        FileHandle(const void* data, size_t size) : m_type(Type::Memory), m_memory_data(data), m_memory_size(size), m_memory_pos(0) {}
        FileHandle(FileHandle&& other) noexcept { *this = std::move(other); }
        FileHandle& operator=(FileHandle&& other) noexcept { Close(); m_type = other.m_type; m_posix_fd = other.m_posix_fd; m_saf_fd = other.m_saf_fd; m_asset = other.m_asset; m_memory_data = other.m_memory_data; m_memory_size = other.m_memory_size; m_memory_pos = other.m_memory_pos; other.m_type = Type::Invalid; return *this; }
        ~FileHandle() { Close(); }
        FileHandle(const FileHandle&) = delete; FileHandle& operator=(const FileHandle&) = delete;
        bool Valid() const { return m_type != Type::Invalid; }
        Type GetType() const { return m_type; }
        size_t Read(void* buffer, size_t size); size_t Write(const void* buffer, size_t size);
        int64_t Seek(int64_t offset, int whence); int64_t Tell() const; int64_t Size() const;
        void Close();
        int GetPosixFd() const { return m_type == Type::Posix ? m_posix_fd : -1; }
        void* GetSafFd() const { return m_type == Type::Saf ? m_saf_fd : nullptr; }
        void* GetAsset() const { return m_type == Type::Asset ? m_asset : nullptr; }
    private:
        Type m_type = Type::Invalid; int m_posix_fd = -1; void* m_saf_fd = nullptr; void* m_asset = nullptr;
        const void* m_memory_data = nullptr; size_t m_memory_size = 0, m_memory_pos = 0;
    };
    struct DirectoryEntry { std::string name; int64_t size = -1; bool is_directory = false, is_asset = false; };
    bool Initialize(); void Shutdown();
    bool SetGameDataUri(const char* uri); const char* GetGameDataUri(); bool HasGameDataUri();
    bool ListDirectory(const char* path, std::vector<DirectoryEntry>& entries);
    FileHandle OpenFile(const char* path, const char* mode = "rb"); FileHandle CreateFile(const char* path);
    bool DeleteFile(const char* path); bool RenameFile(const char* old_path, const char* new_path);
    bool CreateDirectory(const char* path); bool DeleteDirectory(const char* path);
    bool GetFileInfo(const char* path, int64_t& size, bool& is_directory);
    bool GetFileTime(const char* path, int64_t& creation, int64_t& last_access, int64_t& last_write);
    std::string NormalizePath(const char* path); std::string JoinPath(const char* base, const char* relative);
    std::string GetDirectory(const char* path); std::string GetFilename(const char* path); std::string GetExtension(const char* path);
    const char* GetAppFilesPath(); const char* GetAppCachePath(); const char* GetAppDataPath(); const char* GetExternalStoragePath();
    class Archive { public: virtual ~Archive() = default; virtual bool Open(const char* path) = 0; virtual void Close() = 0; virtual bool HasFile(const char* name) const = 0; virtual FileHandle OpenFile(const char* name) = 0; virtual std::vector<std::string> ListFiles(const char* pattern = "") = 0; virtual int64_t GetFileSize(const char* name) const = 0; };
    std::unique_ptr<Archive> OpenArchive(const char* path); std::unique_ptr<Archive> OpenArchive(FileHandle&& handle);
    bool MountArchive(const char* mount_point, const char* archive_path); bool UnmountArchive(const char* mount_point);
    using FileChangeCallback = std::function<void(const char* path, bool created, bool modified, bool deleted)>;
    int WatchDirectory(const char* path, FileChangeCallback callback); void UnwatchDirectory(int watch_id);
    void* MapFile(FileHandle&& handle, size_t offset, size_t size); void UnmapFile(void* addr, size_t size);
    using AsyncCallback = std::function<void(FileHandle&& handle, size_t bytes_read, bool success)>;
    bool ReadAsync(FileHandle&& handle, void* buffer, size_t size, AsyncCallback callback);
    bool WriteAsync(FileHandle&& handle, const void* buffer, size_t size, AsyncCallback callback);
}
