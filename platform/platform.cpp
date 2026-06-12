#include "platform/platform.h"

#ifdef PLATFORM_WINDOWS
#include <windows.h>
#include <direct.h>
#include <io.h>
#include <conio.h>
#else // PLATFORM_POSIX
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#include <cstring>
#endif

#include <iostream>
#include <sstream>
#include <algorithm>
#include <cstring>
#include <limits.h>

#ifndef MAXPATHLEN
#ifdef PATH_MAX
#define MAXPATHLEN PATH_MAX
#else
#define MAXPATHLEN 4096
#endif
#endif

namespace platform {

/* ======================== Path Utilities ======================== */

std::string path_get_extension(const std::string& path) {
    size_t pos = path.find_last_of('.');
    if (pos == std::string::npos) return "";
    return path.substr(pos);
}

std::string path_get_filename(const std::string& path) {
    size_t pos = path.find_last_of("/\\");
    if (pos == std::string::npos) return path;
    return path.substr(pos + 1);
}

std::string path_remove_extension(const std::string& path) {
    size_t pos = path.find_last_of('.');
    if (pos == std::string::npos) return path;
    return path.substr(0, pos);
}

std::string path_get_directory(const std::string& path) {
    size_t pos = path.find_last_of("/\\");
    if (pos == std::string::npos) return ".";
    return path.substr(0, pos);
}

std::string path_join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    
    std::string result = a;
    if (result.back() != '/' && result.back() != '\\') {
        result += PATH_SEPARATOR;
    }
    result += b;
    return result;
}

std::string path_ensure_trailing_separator(std::string path) {
    if (path.empty()) return std::string(1, PATH_SEPARATOR);
    if (path.back() != '/' && path.back() != '\\') {
        path += PATH_SEPARATOR;
    }
    return path;
}

std::string get_executable_directory() {
#ifdef PLATFORM_WINDOWS
    char path[MAX_PATH];
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    std::string result(path);
    size_t pos = result.find_last_of("\\/");
    return (pos == std::string::npos) ? "." : result.substr(0, pos);
#else // PLATFORM_POSIX
    char path[MAXPATHLEN];
    ssize_t len = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (len == -1) {
        // Fallback to argv[0] style or pwd
        return ".";
    }
    path[len] = '\0';
    std::string result(path);
    size_t pos = result.find_last_of("/\\");
    return (pos == std::string::npos) ? "." : result.substr(0, pos);
#endif
}

/* ======================== File I/O =============================== */

FileHandle file_open(const char* path, FileAccess access) {
#ifdef PLATFORM_WINDOWS
    DWORD desiredAccess = (access == FileAccess::Read) ? GENERIC_READ : GENERIC_WRITE;
    return CreateFileA(path, desiredAccess, FILE_SHARE_READ, nullptr, 
                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
#else // PLATFORM_POSIX
    int flags = (access == FileAccess::Read) ? O_RDONLY : O_WRONLY | O_CREAT | O_TRUNC;
    return open(path, flags, 0644);
#endif
}

void file_close(FileHandle handle) {
#ifdef PLATFORM_WINDOWS
    CloseHandle(handle);
#else // PLATFORM_POSIX
    close(handle);
#endif
}

uint32_t file_get_size(FileHandle handle) {
#ifdef PLATFORM_WINDOWS
    return GetFileSize(handle, nullptr);
#else // PLATFORM_POSIX
    uint32_t size = static_cast<uint32_t>(lseek(handle, 0, SEEK_END));
    lseek(handle, 0, SEEK_SET);
    return size;
#endif
}

void file_read(FileHandle handle, void* buffer, uint32_t size, size_t& bytesRead) {
#ifdef PLATFORM_WINDOWS
    DWORD read = 0;
    ReadFile(handle, buffer, size, &read, nullptr);
    bytesRead = read;
#else // PLATFORM_POSIX
    bytesRead = read(handle, buffer, size);
#endif
}

void file_write(FileHandle handle, const void* buffer, uint32_t size, size_t& bytesWritten) {
#ifdef PLATFORM_WINDOWS
    DWORD written = 0;
    WriteFile(handle, buffer, size, &written, nullptr);
    bytesWritten = written;
#else // PLATFORM_POSIX
    bytesWritten = write(handle, buffer, size);
#endif
}

/* ======================== File/Directory Utilities =============== */

bool path_exists(const std::string& path) {
#ifdef PLATFORM_WINDOWS
    DWORD attrs = GetFileAttributesA(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES;
#else // PLATFORM_POSIX
    return access(path.c_str(), F_OK) == 0;
#endif
}

bool path_is_directory(const std::string& path) {
#ifdef PLATFORM_WINDOWS
    DWORD attrs = GetFileAttributesA(path.c_str());
    return (attrs != INVALID_FILE_ATTRIBUTES) && (attrs & FILE_ATTRIBUTE_DIRECTORY);
#else // PLATFORM_POSIX
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

bool is_directory(const std::string& path) {
    return path_is_directory(path);
}

void get_directory_entries(const std::string& dirPath, std::vector<std::string>& entries) {
#ifdef PLATFORM_WINDOWS
    WIN32_FIND_DATAA findData;
    std::string searchPath = path_ensure_trailing_separator(dirPath) + "*";
    HANDLE hFind = FindFirstFileA(searchPath.c_str(), &findData);
    if (hFind == INVALID_HANDLE_VALUE) return;
    
    do {
        std::string name(findData.cFileName);
        if (name != "." && name != "..") {
            entries.push_back(name);
        }
    } while (FindNextFileA(hFind, &findData));
    
    FindClose(hFind);
#else // PLATFORM_POSIX
    DIR* dir = opendir(dirPath.c_str());
    if (!dir) return;
    
    struct dirent* entry;
    while ((entry = readdir(dir)) != nullptr) {
        std::string name(entry->d_name);
        if (name != "." && name != "..") {
            entries.push_back(name);
        }
    }
    
    closedir(dir);
#endif
}

bool create_directories(const std::string& path) {
    if (path_exists(path) && path_is_directory(path)) {
        return true; // Already exists
    }
    
    // Find the last separator to create parent first
    size_t pos = path.find_last_of("/\\");
    if (pos != std::string::npos) {
        std::string parent = path.substr(0, pos);
        if (!path_exists(parent)) {
            if (!create_directories(parent)) {
                return false;
            }
        }
    }
    
#ifdef PLATFORM_WINDOWS
    return _mkdir(path.c_str()) == 0;
#else // PLATFORM_POSIX
    return mkdir(path.c_str(), 0755) == 0;
#endif
}

void find_files_recursively(DirectoryEntry& directory, const std::string& baseDir, 
                            const std::string& extensionFilter) {
    std::vector<std::string> entries;
    get_directory_entries(baseDir, entries);
    
    for (const auto& entry : entries) {
        std::string fullPath = path_join(baseDir, entry);
        
        if (path_is_directory(fullPath)) {
            DirectoryEntry newDir;
            newDir.path = entry;
            find_files_recursively(newDir, fullPath, extensionFilter);
            if (!newDir.files.empty() || !newDir.folders.empty()) {
                directory.folders.push_back(std::move(newDir));
            }
        } else {
            if (extensionFilter.empty() || 
                path_get_extension(entry) == extensionFilter) {
                directory.files.push_back(entry);
            }
        }
    }
}

/* ======================== Console I/O =========================== */

void console_init() {
    // Nothing special needed on POSIX
}

void console_print(const std::string& message) {
    std::cout << message << std::endl;
}

void console_print_progress_bar(const double& progress, const double& total) {
    int barWidth = 40;
    double percentage = (progress / total) * 100.0;
    int progressChars = static_cast<int>(barWidth * (progress / total));
    
    std::cout << "[";
    for (int i = 0; i < barWidth; ++i) {
        if (i < progressChars) std::cout << "=";
        else std::cout << " ";
    }
    std::cout << "] " << static_cast<int>(percentage) << "%\r";
    std::cout.flush();
}

void console_erase_progress_bar() {
    // Clear the line and move to next line
    std::cout << "\r" << std::string(80, ' ') << "\r";
    std::cout.flush();
}

bool console_key_available() {
#ifdef PLATFORM_WINDOWS
    return _kbhit() != 0;
#else // PLATFORM_POSIX
    struct termios oldt, newt;
    tcgetattr(STDIN_FILENO, &oldt);
    newt = oldt;
    newt.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);
    
    struct timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 0;
    
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(STDIN_FILENO, &fds);
    
    select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &tv);
    
    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    
    return FD_ISSET(STDIN_FILENO, &fds);
#endif
}

void console_wait_for_key() {
#ifdef PLATFORM_WINDOWS
    _getch();
#else // PLATFORM_POSIX
    char c;
    struct termios oldt, newt;
    tcgetattr(STDIN_FILENO, &oldt);
    newt = oldt;
    newt.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);
    
    read(STDIN_FILENO, &c, 1);
    
    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
#endif
}

void console_set_title(const std::string& title) {
#ifdef PLATFORM_WINDOWS
    SetConsoleTitleA(title.c_str());
#else // PLATFORM_POSIX
    // Print ANSI escape sequence to set terminal title
    std::cout << "\033]0;" << title << "\007";
    std::cout.flush();
#endif
}

void console_yield() {
#ifdef PLATFORM_WINDOWS
    Sleep(0);
#else // PLATFORM_POSIX
    sched_yield();
#endif
}

/* ======================== UI / Dialogs ========================== */

ErrorAction ui_show_error(const std::string& message, const std::string& title) {
#ifdef PLATFORM_WINDOWS
    int result = MessageBoxA(nullptr, message.c_str(), title.c_str(), 
                             MB_ICONERROR | MB_RETRYCANCEL | MB_SETFOREGROUND);
    switch (result) {
        case IDRETRY: return ErrorAction::Retry;
        case IDCANCEL: return ErrorAction::Cancel;
        default: return ErrorAction::Cancel;
    }
#else // PLATFORM_POSIX
    std::cerr << "\n[" << title << "] " << message << std::endl;
    std::cerr << "Retry (r) / Cancel (c): ";
    std::string input;
    std::cin >> input;
    if (input == "r" || input == "R") return ErrorAction::Retry;
    return ErrorAction::Cancel;
#endif
}

void ui_show_info(const std::string& message) {
    std::cout << "[Info] " << message << std::endl;
}

/* ======================== Misc ================================== */

void platform_yield() {
#ifdef PLATFORM_WINDOWS
    Sleep(0);
#else // PLATFORM_POSIX
    sched_yield();
#endif
}

} // namespace platform