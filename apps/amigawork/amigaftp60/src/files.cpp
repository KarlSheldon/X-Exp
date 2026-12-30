#include "files.hpp"
#include "common.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>

#ifdef __amigaos__
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/dos.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace ftp {

#ifdef __amigaos__
namespace {
const long long kAmigaEpochOffset = 252460800LL;

long long date_stamp_to_unix(const struct DateStamp &date) {
    return static_cast<long long>(date.ds_Days) * 86400LL +
           static_cast<long long>(date.ds_Minute) * 60LL +
           static_cast<long long>(date.ds_Tick) / 50LL + kAmigaEpochOffset;
}

class DosInfo {
public:
    DosInfo() : info_(static_cast<FileInfoBlock *>(AllocDosObject(DOS_FIB, NULL))) {}
    ~DosInfo() { if (info_) FreeDosObject(DOS_FIB, info_); }
    FileInfoBlock *get() const { return info_; }
private:
    FileInfoBlock *info_;
};
} // namespace
#endif

std::string resolve_local_path(const std::string &path) {
#ifdef __amigaos__
    return path;
#else
    const std::string up = upper(path);
    const char *prefixes[][2] = {
        { "SYS:", "/sys" },
        { "RAM:", "/ram" },
        { "T:", "/tmp" },
        { "GDRIVE:", "/mnt/gdrive" },
        { "DH0:", "/sys" },
    };
    for (std::size_t i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); ++i) {
        const std::size_t plen = std::strlen(prefixes[i][0]);
        if (up.size() >= plen && up.compare(0, plen, prefixes[i][0]) == 0) {
            std::string rest = path.substr(plen);
            while (!rest.empty() && rest[0] == '/') rest.erase(0, 1);
            return rest.empty() ? std::string(prefixes[i][1])
                                : std::string(prefixes[i][1]) + "/" + rest;
        }
    }
    return path;
#endif
}

std::string file_error_text() {
#ifdef __amigaos__
    char buffer[256];
    if (Fault(IoErr(), (CONST_STRPTR) "", (STRPTR)buffer, sizeof(buffer)) != 0) {
        return buffer;
    }
    return "AmigaDOS error";
#else
    return std::strerror(errno);
#endif
}

bool file_info(const std::string &path, FileEntry &entry) {
#ifdef __amigaos__
    BPTR lock = Lock((CONST_STRPTR)path.c_str(), ACCESS_READ);
    if (lock == 0) return false;
    DosInfo info;
    const bool ok = info.get() && Examine(lock, info.get());
    if (ok) {
        entry.name = info.get()->fib_FileName;
        entry.directory = info.get()->fib_DirEntryType > 0;
        entry.size = static_cast<std::uint32_t>(info.get()->fib_Size);
        entry.modified = date_stamp_to_unix(info.get()->fib_Date);
    }
    UnLock(lock);
    return ok;
#else
    const std::string local = resolve_local_path(path);
    struct stat status;
    if (stat(local.c_str(), &status) != 0) return false;
    entry.name = leaf_name(local);
    entry.directory = S_ISDIR(status.st_mode);
    entry.size = status.st_size < 0 ? 0U : static_cast<std::uint32_t>(status.st_size);
    entry.modified = static_cast<long long>(status.st_mtime);
    return true;
#endif
}

bool path_is_directory(const std::string &path) {
    FileEntry entry;
    return file_info(path, entry) && entry.directory;
}

bool directory_entries(const std::string &path, std::vector<FileEntry> &entries,
                       std::string &error) {
    entries.clear();
#ifdef __amigaos__
    BPTR lock = Lock((CONST_STRPTR)path.c_str(), ACCESS_READ);
    if (lock == 0) {
        error = "Cannot open directory " + path + ": " + file_error_text();
        return false;
    }
    DosInfo info;
    bool ok = info.get() && Examine(lock, info.get());
    if (!ok) {
        error = "Cannot examine directory " + path;
        UnLock(lock);
        return false;
    }
    if (info.get()->fib_DirEntryType <= 0) {
        error = path + " is not a directory";
        UnLock(lock);
        return false;
    }
    while (ExNext(lock, info.get())) {
        FileEntry entry;
        entry.name = info.get()->fib_FileName;
        entry.directory = info.get()->fib_DirEntryType > 0;
        entry.size = static_cast<std::uint32_t>(info.get()->fib_Size);
        entry.modified = date_stamp_to_unix(info.get()->fib_Date);
        entries.push_back(entry);
    }
    const LONG final_error = IoErr();
    UnLock(lock);
    if (final_error != ERROR_NO_MORE_ENTRIES) {
        error = "Directory read failed: " + file_error_text();
        return false;
    }
    return true;
#else
    const std::string local = resolve_local_path(path);
    DIR *directory = opendir(local.c_str());
    if (!directory) {
        error = "Cannot open directory " + path + ": " + file_error_text();
        return false;
    }
    errno = 0;
    while (dirent *item = readdir(directory)) {
        const std::string name = item->d_name;
        if (name == "." || name == "..") continue;
        FileEntry entry;
        const std::string full = local + "/" + name;
        if (!file_info(full, entry)) {
            error = "Cannot inspect " + full + ": " + file_error_text();
            closedir(directory);
            return false;
        }
        entry.name = name;
        entries.push_back(entry);
        errno = 0;
    }
    const int final_error = errno;
    closedir(directory);
    if (final_error != 0) {
        error = std::string("Directory read failed: ") + std::strerror(final_error);
        return false;
    }
    return true;
#endif
}

bool make_directory(const std::string &path, std::string &error) {
#ifdef __amigaos__
    BPTR lock = CreateDir((CONST_STRPTR)path.c_str());
    if (lock == 0) {
        error = "MKD failed: " + file_error_text();
        return false;
    }
    UnLock(lock);
    return true;
#else
    const std::string local = resolve_local_path(path);
    if (mkdir(local.c_str(), 0770) != 0) {
        error = "MKD failed: " + file_error_text();
        return false;
    }
    return true;
#endif
}

bool delete_file(const std::string &path, std::string &error) {
    FileEntry entry;
    if (!file_info(path, entry) || entry.directory) {
        error = "File does not exist or is a directory";
        return false;
    }
#ifdef __amigaos__
    if (!DeleteFile((CONST_STRPTR)path.c_str())) {
        error = "DELE failed: " + file_error_text();
        return false;
    }
#else
    const std::string local = resolve_local_path(path);
    if (unlink(local.c_str()) != 0) {
        error = "DELE failed: " + file_error_text();
        return false;
    }
#endif
    return true;
}

bool delete_directory(const std::string &path, std::string &error) {
    if (!path_is_directory(path)) {
        error = "Directory does not exist";
        return false;
    }
#ifdef __amigaos__
    if (!DeleteFile((CONST_STRPTR)path.c_str())) {
        error = "RMD failed (directory must be empty): " + file_error_text();
        return false;
    }
#else
    const std::string local = resolve_local_path(path);
    if (rmdir(local.c_str()) != 0) {
        error = "RMD failed (directory must be empty): " + file_error_text();
        return false;
    }
#endif
    return true;
}

bool rename_file(const std::string &from, const std::string &to,
                 std::string &error) {
#ifdef __amigaos__
    if (!Rename((CONST_STRPTR)from.c_str(), (CONST_STRPTR)to.c_str())) {
        error = "Rename failed: " + file_error_text();
        return false;
    }
#else
    const std::string local_from = resolve_local_path(from);
    const std::string local_to = resolve_local_path(to);
    if (std::rename(local_from.c_str(), local_to.c_str()) != 0) {
        error = "Rename failed: " + file_error_text();
        return false;
    }
#endif
    return true;
}

} // namespace ftp
