#include "AndroidFileSystem.h"
#include "AndroidJniBridge.h"
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <dirent.h>
#include <cstring>
#include <algorithm>

namespace {
    bool IsSafUri(const char* p) { return p && strncmp(p, "content://", 10) == 0; }
    bool IsAssetPath(const char* p) { return p && strncmp(p, "asset://", 8) == 0; }
    std::string GetAssetPath(const char* p) { return IsAssetPath(p) ? std::string(p + 8) : std::string(p); }
}

namespace AndroidFileSystem {
    bool Initialize() { return true; }
    void Shutdown() {}
    bool SetGameDataUri(const char* uri) { return AndroidJniBridge::SetGameDataUri(uri); }
    const char* GetGameDataUri() { return AndroidJniBridge::GetGameDataUri(); }
    bool HasGameDataUri() { return AndroidJniBridge::HasGameDataUri(); }

    bool ListDirectory(const char* path, std::vector<DirectoryEntry>& entries) {
        entries.clear(); if (!path) return false;
        if (IsSafUri(path)) {
            std::vector<AndroidSafEntry> saf_entries;
            if (!AndroidJniBridge::SafListDirectory(path, saf_entries)) return false;
            for (auto& e : saf_entries) { DirectoryEntry de; de.name = e.name; de.size = e.size; de.is_directory = e.directory; de.is_asset = false; entries.push_back(std::move(de)); }
            return true;
        }
        if (IsAssetPath(path)) return false;
        DIR* dir = opendir(path); if (!dir) return false;
        struct dirent* e; while ((e = readdir(dir))) {
            if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
            std::string fp = std::string(path) + "/" + e->d_name; struct stat st;
            if (stat(fp.c_str(), &st) == 0) { DirectoryEntry de; de.name = e->d_name; de.size = st.st_size; de.is_directory = S_ISDIR(st.st_mode); de.is_asset = false; entries.push_back(std::move(de)); }
        } closedir(dir); return true;
    }

    FileHandle OpenFile(const char* path, const char* mode) {
        if (!path) return FileHandle(); const char* m = mode ? mode : "rb";
        if (IsSafUri(path)) { void* sfd = AndroidJniBridge::SafOpenFile(path); if (sfd) return FileHandle(sfd); return FileHandle(); }
        if (IsAssetPath(path)) { std::string ap = GetAssetPath(path); void* mgr = AndroidJniBridge::GetAssetManager(); if (!mgr) return FileHandle(); AAssetManager* am = (AAssetManager*)mgr; int amode = AASSET_MODE_BUFFER; if (strstr(m, "r") && !strstr(m, "w")) amode = AASSET_MODE_BUFFER; AAsset* asset = AAssetManager_open(am, ap.c_str(), amode); if (asset) return FileHandle(asset, true); return FileHandle(); }
        int flags = 0; if (strstr(m, "r") && strstr(m, "+")) flags = O_RDWR; else if (strstr(m, "r")) flags = O_RDONLY; else if (strstr(m, "w")) flags = O_WRONLY | O_CREAT | O_TRUNC; else if (strstr(m, "a")) flags = O_WRONLY | O_CREAT | O_APPEND; else flags = O_RDONLY;
        int fd = open(path, flags, 0644); if (fd >= 0) return FileHandle(fd); return FileHandle();
    }

    FileHandle CreateFile(const char* path) { if (!path) return FileHandle(); if (IsSafUri(path) || IsAssetPath(path)) return FileHandle(); int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644); if (fd >= 0) return FileHandle(fd); return FileHandle(); }
    bool DeleteFile(const char* path) { if (!path) return false; if (IsSafUri(path) || IsAssetPath(path)) return false; return unlink(path) == 0; }
    bool RenameFile(const char* o, const char* n) { if (!o || !n) return false; if (IsSafUri(o) || IsSafUri(n) || IsAssetPath(o) || IsAssetPath(n)) return false; return rename(o, n) == 0; }
    bool CreateDirectory(const char* p) { if (!p) return false; if (IsSafUri(p) || IsAssetPath(p)) return false; std::string cp = p, cur; size_t s = 0; if (cp[0] == '/') { cur = "/"; s = 1; } for (size_t i = s; i <= cp.size(); ++i) { if (i == cp.size() || cp[i] == '/') { if (!cur.empty()) { if (mkdir(cur.c_str(), 0755) != 0 && errno != EEXIST) return false; } if (i < cp.size()) cur += "/"; } else cur += cp[i]; } return true; }
    bool DeleteDirectory(const char* p) { if (!p) return false; if (IsSafUri(p) || IsAssetPath(p)) return false; return rmdir(p) == 0; }
    bool GetFileInfo(const char* p, int64_t& size, bool& is_dir) { if (!p) return false; if (IsSafUri(p)) return false; if (IsAssetPath(p)) { std::string ap = GetAssetPath(p); void* mgr = AndroidJniBridge::GetAssetManager(); if (!mgr) return false; AAssetManager* am = (AAssetManager*)mgr; AAsset* asset = AAssetManager_open(am, ap.c_str(), AASSET_MODE_BUFFER); if (asset) { size = AAsset_getLength(asset); is_dir = false; AAsset_close(asset); return true; } return false; } struct stat st; if (stat(p, &st) == 0) { size = st.st_size; is_dir = S_ISDIR(st.st_mode); return true; } return false; }
    bool GetFileTime(const char* p, int64_t& cr, int64_t& la, int64_t& lw) { if (!p) return false; if (IsSafUri(p) || IsAssetPath(p)) return false; struct stat st; if (stat(p, &st) == 0) { cr = st.st_ctime; la = st.st_atime; lw = st.st_mtime; return true; } return false; }

    FileHandle::FileHandle() = default;
    FileHandle::FileHandle(int pf) : m_type(Type::Posix), m_posix_fd(pf) {}
    FileHandle::FileHandle(void* sfd) : m_type(Type::Saf), m_saf_fd(sfd) {}
    FileHandle::FileHandle(void* a, bool) : m_type(Type::Asset), m_asset(a) {}
    FileHandle::FileHandle(const void* d, size_t sz) : m_type(Type::Memory), m_memory_data(d), m_memory_size(sz), m_memory_pos(0) {}
    FileHandle::~FileHandle() { Close(); }
    void FileHandle::Close() {
        switch (m_type) {
            case Type::Posix: if (m_posix_fd >= 0) { close(m_posix_fd); m_posix_fd = -1; } break;
            case Type::Saf: if (m_saf_fd) { AndroidJniBridge::SafClose(FileHandle(m_saf_fd)); m_saf_fd = nullptr; } break;
            case Type::Asset: if (m_asset) { AAsset_close((AAsset*)m_asset); m_asset = nullptr; } break;
            case Type::Memory: m_memory_data = nullptr; m_memory_size = m_memory_pos = 0; break;
        } m_type = Type::Invalid;
    }
    size_t FileHandle::Read(void* b, size_t sz) { if (!b || sz == 0 || m_type == Type::Invalid) return 0;
        switch (m_type) {
            case Type::Posix: { ssize_t r = read(m_posix_fd, b, sz); return r > 0 ? (size_t)r : 0; }
            case Type::Saf: return AndroidJniBridge::SafRead(FileHandle(m_saf_fd), b, sz);
            case Type::Asset: return AAsset_read((AAsset*)m_asset, b, sz);
            case Type::Memory: { size_t av = m_memory_size - m_memory_pos; size_t tr = std::min(sz, av); if (tr > 0) { memcpy(b, (const char*)m_memory_data + m_memory_pos, tr); m_memory_pos += tr; } return tr; }
            default: return 0;
        }
    }
    size_t FileHandle::Write(const void* b, size_t sz) { if (!b || sz == 0 || m_type == Type::Invalid) return 0;
        if (m_type == Type::Posix) { ssize_t r = write(m_posix_fd, b, sz); return r > 0 ? (size_t)r : 0; }
        return 0;
    }
    int64_t FileHandle::Seek(int64_t off, int wh) { if (m_type == Type::Invalid) return -1;
        switch (m_type) {
            case Type::Posix: { int pw; switch(wh){case SEEK_SET:pw=SEEK_SET;break;case SEEK_CUR:pw=SEEK_CUR;break;case SEEK_END:pw=SEEK_END;break;default:return -1;} off_t r = lseek(m_posix_fd, off, pw); return r >= 0 ? r : -1; }
            case Type::Saf: return AndroidJniBridge::SafSeek(FileHandle(m_saf_fd), off, wh);
            case Type::Asset: { int aw; switch(wh){case SEEK_SET:aw=SEEK_SET;break;case SEEK_CUR:aw=SEEK_CUR;break;case SEEK_END:aw=SEEK_END;break;default:return -1;} return AAsset_seek((AAsset*)m_asset, off, aw); }
            case Type::Memory: { int64_t np; switch(wh){case SEEK_SET:np=off;break;case SEEK_CUR:np=m_memory_pos+off;break;case SEEK_END:np=m_memory_size+off;break;default:return -1;} if (np < 0) np = 0; if (np > (int64_t)m_memory_size) np = m_memory_size; m_memory_pos = (size_t)np; return m_memory_pos; }
            default: return -1;
        }
    }
    int64_t FileHandle::Tell() const { if (m_type == Type::Invalid) return -1;
        switch (m_type) {
            case Type::Posix: return lseek(m_posix_fd, 0, SEEK_CUR);
            case Type::Saf: return AndroidJniBridge::SafSeek(FileHandle(m_saf_fd), 0, SEEK_CUR);
            case Type::Asset: return AAsset_seek((AAsset*)m_asset, 0, SEEK_CUR);
            case Type::Memory: return m_memory_pos;
            default: return -1;
        }
    }
    int64_t FileHandle::Size() const { if (m_type == Type::Invalid) return -1;
        switch (m_type) {
            case Type::Posix: { struct stat st; if (fstat(m_posix_fd, &st) == 0) return st.st_size; return -1; }
            case Type::Saf: return -1;
            case Type::Asset: return AAsset_getLength((AAsset*)m_asset);
            case Type::Memory: return m_memory_size;
            default: return -1;
        }
    }

    std::string NormalizePath(const char* p) { if (!p) return ""; std::string r = p; std::replace(r.begin(), r.end(), '\\', '/'); size_t pos = 0; while ((pos = r.find("//", pos)) != std::string::npos) r.erase(pos, 1); return r; }
    std::string JoinPath(const char* b, const char* r) { if (!b) return r ? r : ""; if (!r) return b; std::string res = b; if (!res.empty() && res.back() != '/') res += '/'; res += r; return NormalizePath(res.c_str()); }
    std::string GetDirectory(const char* p) { if (!p) return ""; std::string np = NormalizePath(p); size_t pos = np.find_last_of('/'); if (pos == std::string::npos) return ""; return np.substr(0, pos); }
    std::string GetFilename(const char* p) { if (!p) return ""; std::string np = NormalizePath(p); size_t pos = np.find_last_of('/'); if (pos == std::string::npos) return np; return np.substr(pos + 1); }
    std::string GetExtension(const char* p) { std::string fn = GetFilename(p); size_t pos = fn.find_last_of('.'); if (pos == std::string::npos || pos == 0) return ""; return fn.substr(pos + 1); }
    const char* GetAppFilesPath() { return AndroidJniBridge::GetAppFilesPath(); }
    const char* GetAppCachePath() { return AndroidJniBridge::GetAppCachePath(); }
    const char* GetAppDataPath() { return AndroidJniBridge::GetAppDataPath(); }
    const char* GetExternalStoragePath() { return "/sdcard"; }
    std::unique_ptr<Archive> OpenArchive(const char*) { return nullptr; }
    std::unique_ptr<Archive> OpenArchive(FileHandle&&) { return nullptr; }
    bool MountArchive(const char*, const char*) { return false; }
    bool UnmountArchive(const char*) { return false; }
    int WatchDirectory(const char*, FileChangeCallback) { return -1; }
    void UnwatchDirectory(int) {}
    void* MapFile(FileHandle&& h, size_t o, size_t s) { if (h.GetType() != FileHandle::Type::Posix) return nullptr; int fd = h.GetPosixFd(); if (fd < 0) return nullptr; return mmap(nullptr, s, PROT_READ, MAP_PRIVATE, fd, o); }
    void UnmapFile(void* a, size_t s) { if (a) munmap(a, s); }
    bool ReadAsync(FileHandle&& h, void* b, size_t s, AsyncCallback cb) { if (cb) cb(std::move(h), 0, false); return false; }
    bool WriteAsync(FileHandle&& h, const void* b, size_t s, AsyncCallback cb) { if (cb) cb(std::move(h), 0, false); return false; }
}
