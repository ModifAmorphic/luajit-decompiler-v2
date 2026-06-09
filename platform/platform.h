/*
Cross-platform abstraction layer for LuaJIT Decompiler v2.
Provides unified interfaces for Windows and POSIX (Linux/macOS) platforms.
*/

#ifndef PLATFORM_H
#define PLATFORM_H

#include <string>
#include <vector>
#include <cstdint>

#if defined(_WIN32) || defined(_WIN64)
    #define PLATFORM_WINDOWS
    #include <windows.h>
    #include <io.h>
#else
    #define PLATFORM_POSIX
    #include <unistd.h>
    #include <sys/stat.h>
    #include <sys/types.h>
#endif

// Path separator for the current platform
#ifdef PLATFORM_WINDOWS
    constexpr char PATH_SEPARATOR = '\\';
#else
    constexpr char PATH_SEPARATOR = '/';
#endif

// Maximum path length
constexpr uint32_t MAX_PATH_LEN = 4096;

/* ======================== Path Utilities ======================== */

namespace platform {

/**
 * Get the file extension including the dot (e.g., ".bc").
 */
std::string path_get_extension(const std::string& path);

/**
 * Get the file name from a path (e.g., "file.bc" from "/dir/file.bc").
 */
std::string path_get_filename(const std::string& path);

/**
 * Remove the extension from a file name (e.g., "file" from "file.bc").
 */
std::string path_remove_extension(const std::string& path);

/**
 * Get the directory portion of a path.
 */
std::string path_get_directory(const std::string& path);

/**
 * Join path components with the correct separator.
 */
std::string path_join(const std::string& a, const std::string& b);

/**
 * Ensure the path ends with a separator.
 */
std::string path_ensure_trailing_separator(std::string path);

/**
 * Get the directory containing the current executable.
 */
std::string get_executable_directory();

/* ======================== File I/O =============================== */

#ifdef PLATFORM_WINDOWS
    using FileHandle = HANDLE;
    const FileHandle INVALID_FILE_HANDLE = INVALID_HANDLE_VALUE;
#else // PLATFORM_POSIX
    using FileHandle = int;
    constexpr FileHandle INVALID_FILE_HANDLE = -1;
#endif

enum class FileAccess {
    Read,
    Write
};

FileHandle file_open(const char* path, FileAccess access);
void file_close(FileHandle handle);
uint32_t file_get_size(FileHandle handle);
void file_read(FileHandle handle, void* buffer, uint32_t size, size_t& bytesRead);
void file_write(FileHandle handle, const void* buffer, uint32_t size, size_t& bytesWritten);

// Legacy aliases (for backward compatibility)
inline FileHandle open_file(const char* path, FileAccess access) { return file_open(path, access); }
inline void close_file(FileHandle handle) { file_close(handle); }
inline uint32_t get_file_size(FileHandle handle) { return file_get_size(handle); }
inline void read_file(FileHandle handle, void* buffer, uint32_t size, size_t& bytesRead) { file_read(handle, buffer, size, bytesRead); }

/* ======================== File/Directory Utilities =============== */

/**
 * Check if a path exists.
 */
bool path_exists(const std::string& path);

/**
 * Check if a path is a directory (alias: is_directory).
 */
bool path_is_directory(const std::string& path);
bool is_directory(const std::string& path);

/**
 * Get all entries (files and folders) in a directory.
 */
void get_directory_entries(const std::string& dirPath, std::vector<std::string>& entries);

/**
 * Create a directory (and parents if needed). Returns true on success or if already exists.
 */
bool create_directories(const std::string& path);

/**
 * Recursively find files in a directory.
 */
struct DirectoryEntry {
    std::string path;           // relative path prefix
    std::vector<DirectoryEntry> folders;
    std::vector<std::string> files;
};

void find_files_recursively(DirectoryEntry& directory, const std::string& baseDir, 
                            const std::string& extensionFilter);

/* ======================== Console I/O =========================== */

/**
 * Initialize console output. Call once at program start.
 */
void console_init();

/**
 * Print a message to the console (appends newline).
 */
void console_print(const std::string& message);

/**
 * Print a progress bar [====    ] style overlay.
 */
void console_print_progress_bar(const double& progress, const double& total = 100.0);

/**
 * Erase the progress bar.
 */
void console_erase_progress_bar();

/**
 * Check if a key is waiting to be pressed (non-blocking).
 */
bool console_key_available();

/**
 * Wait for any key press (blocking).
 */
void console_wait_for_key();

/**
 * Set the console window title.
 */
void console_set_title(const std::string& title);

/**
 * Yield the current thread briefly.
 */
void console_yield();

/* ======================== UI / Dialogs ========================== */

/**
 * Show an error message. On Windows shows a MessageBox; on POSIX prints to stderr.
 * Returns: 0 = cancel/fail, 1 = retry, 2 = skip/continue
 */
enum class ErrorAction {
    Cancel = 0,
    Retry = 1,
    Skip = 2
};

ErrorAction ui_show_error(const std::string& message, const std::string& title);

/**
 * Show a simple info message (non-blocking print on POSIX).
 */
void ui_show_info(const std::string& message);

/* ======================== Misc ================================== */

/**
 * Sleep/yield for a brief moment.
 */
void platform_yield();

} // namespace platform

/* ======================== File Handle (Global Alias) ============= */

using platform::FileHandle;
using platform::INVALID_FILE_HANDLE;

#endif // PLATFORM_H
