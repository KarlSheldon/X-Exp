#ifndef AMIGAFTP60_FILES_HPP
#define AMIGAFTP60_FILES_HPP

#include <cstdint>
#include <string>
#include <vector>

namespace ftp {

struct FileEntry {
    std::string name;
    bool directory = false;
    std::uint32_t size = 0;
    long long modified = 0; // Seconds since the Unix epoch, UTC.
};

bool file_info(const std::string &path, FileEntry &entry);
bool path_is_directory(const std::string &path);
bool directory_entries(const std::string &path, std::vector<FileEntry> &entries,
                       std::string &error);
bool make_directory(const std::string &path, std::string &error);
bool delete_file(const std::string &path, std::string &error);
bool delete_directory(const std::string &path, std::string &error);
bool rename_file(const std::string &from, const std::string &to,
                 std::string &error);
std::string resolve_local_path(const std::string &path);
std::string file_error_text();

} // namespace ftp

#endif
