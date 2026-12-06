#include "stock.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#include <sys/stat.h>
#include <wchar.h>

static bool wide_path(const char *path, wchar_t output[PATH_SIZE])
{
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, output, PATH_SIZE) != 0;
}

static bool narrow_path(const wchar_t *path, char output[PATH_SIZE])
{
    return WideCharToMultiByte(CP_UTF8, 0, path, -1, output, PATH_SIZE, NULL, NULL) != 0;
}

static bool make_directory(const char *path)
{
    wchar_t wide[PATH_SIZE];
    if (!wide_path(path, wide)) return false;
    if (CreateDirectoryW(wide, NULL)) return true;
    DWORD attributes = GetFileAttributesW(wide);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

FILE *platform_open(const char *path, const char *mode)
{
    wchar_t wide[PATH_SIZE], wide_mode[8];
    if (!wide_path(path, wide) ||
        !MultiByteToWideChar(CP_UTF8, 0, mode, -1, wide_mode, 8)) {
        errno = EINVAL;
        return NULL;
    }
    return _wfopen(wide, wide_mode);
}

bool platform_remove(const char *path)
{
    wchar_t wide[PATH_SIZE];
    return wide_path(path, wide) && DeleteFileW(wide);
}

bool platform_rmdir(const char *path)
{
    wchar_t wide[PATH_SIZE];
    return wide_path(path, wide) && RemoveDirectoryW(wide);
}

bool platform_sync(FILE *file)
{
    return fflush(file) == 0 && _commit(_fileno(file)) == 0;
}

bool platform_replace(const char *source, const char *destination)
{
    wchar_t from[PATH_SIZE], to[PATH_SIZE];
    return wide_path(source, from) && wide_path(destination, to)
        && MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

bool platform_lock(Storage *storage)
{
    char path[PATH_SIZE];
    wchar_t wide[PATH_SIZE];
    if (!path_join(path, storage->directory, "stock.lock") || !wide_path(path, wide)) return false;
    HANDLE lock = CreateFileW(wide, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    if (lock == INVALID_HANDLE_VALUE) return false;
    storage->lock = (intptr_t)lock;
    return true;
}

void platform_unlock(Storage *storage)
{
    CloseHandle((HANDLE)storage->lock);
}

bool default_directory(char output[PATH_SIZE])
{
    wchar_t local[PATH_SIZE];
    DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", local, PATH_SIZE);
    char utf8[PATH_SIZE];
    return size && size < PATH_SIZE && narrow_path(local, utf8)
        && path_join(output, utf8, "StockManager");
}

bool temporary_directory(char output[PATH_SIZE])
{
    wchar_t temp[PATH_SIZE], candidate[PATH_SIZE];
    DWORD length = GetTempPathW(PATH_SIZE, temp);
    if (!length || length >= PATH_SIZE) return false;
    for (unsigned i = 0; i < 100; ++i) {
        int count = swprintf(candidate, PATH_SIZE, L"%lsStockManager-%lu-%llu-%u", temp,
                             (unsigned long)GetCurrentProcessId(),
                             (unsigned long long)GetTickCount64(), i);
        if (count < 0 || !narrow_path(candidate, output)) return false;
        if (CreateDirectoryW(candidate, NULL)) return true;
        if (GetLastError() != ERROR_ALREADY_EXISTS) return false;
    }
    return false;
}

void terminal_setup(void)
{
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);
    DWORD mode;
    if (GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode))
        SetConsoleTitleW(L"StockManager 0.1.0");
}

size_t terminal_width(void)
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) return 80;
    return (size_t)(info.srWindow.Right - info.srWindow.Left + 1);
}

bool terminal_color(void)
{
    DWORD mode;
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    return !GetEnvironmentVariableW(L"NO_COLOR", NULL, 0) &&
        GetConsoleMode(output, &mode) && SetConsoleMode(output, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}

#else

#include <fcntl.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

static bool make_directory(const char *path)
{
    struct stat info;
    return mkdir(path, 0700) == 0 ||
        (errno == EEXIST && stat(path, &info) == 0 && S_ISDIR(info.st_mode));
}

FILE *platform_open(const char *path, const char *mode) { return fopen(path, mode); }
bool platform_remove(const char *path) { return unlink(path) == 0; }
bool platform_rmdir(const char *path) { return rmdir(path) == 0; }
bool platform_sync(FILE *file) { return fflush(file) == 0 && fsync(fileno(file)) == 0; }

bool platform_replace(const char *source, const char *destination)
{
    char parent[PATH_SIZE];
    strcpy(parent, destination);
    char *separator = strrchr(parent, '/');
    if (!separator) return false;
    *separator = 0;
    int directory = open(*parent ? parent : "/", O_RDONLY);
    if (directory < 0) return false;
    bool published = rename(source, destination) == 0;
    /* Once published, keep memory aligned with the visible snapshot even if
       this filesystem does not support directory synchronization. */
    if (published) (void)fsync(directory);
    (void)close(directory);
    return published;
}

bool platform_lock(Storage *storage)
{
    char path[PATH_SIZE];
    if (!path_join(path, storage->directory, "stock.lock")) return false;
    int lock = open(path, O_CREAT | O_RDWR, 0600);
    if (lock < 0) return false;
    if (flock(lock, LOCK_EX | LOCK_NB) != 0) {
        close(lock);
        return false;
    }
    storage->lock = lock;
    return true;
}

void platform_unlock(Storage *storage) { close((int)storage->lock); }

bool default_directory(char output[PATH_SIZE])
{
    const char *data = getenv("XDG_DATA_HOME");
    if (data && data[0] == '/') return path_join(output, data, "StockManager");
    const char *home = getenv("HOME");
    return home && home[0] == '/' && path_join(output, home, ".local/share/StockManager");
}

bool temporary_directory(char output[PATH_SIZE])
{
    const char *temp = getenv("TMPDIR");
    return path_join(output, temp && temp[0] == '/' ? temp : "/tmp", "StockManager-XXXXXX")
        && mkdtemp(output) != NULL;
}

void terminal_setup(void) {}
size_t terminal_width(void)
{
    struct winsize window;
    return ioctl(STDOUT_FILENO, TIOCGWINSZ, &window) == 0 && window.ws_col ? window.ws_col : 80;
}

bool terminal_color(void)
{
    const char *term = getenv("TERM");
    return !getenv("NO_COLOR") && isatty(STDOUT_FILENO) && term && strcmp(term, "dumb") != 0;
}
#endif

bool path_join(char output[PATH_SIZE], const char *directory, const char *name)
{
    size_t length = strlen(directory);
    if (!length) return false;
    char end = directory[length - 1];
    const char *separator = end == '/' ? "" : "/";
#ifdef _WIN32
    if (end == '\\') separator = "";
#endif
    int count = snprintf(output, PATH_SIZE, "%s%s%s", directory, separator, name);
    return count >= 0 && count < PATH_SIZE;
}

bool mkdir_tree(const char *path)
{
    if (!*path || strlen(path) >= PATH_SIZE) return false;
    char copy[PATH_SIZE];
    strcpy(copy, path);
#ifdef _WIN32
    for (char *ch = copy; *ch; ++ch) if (*ch == '\\') *ch = '/';
#endif
    char *segment = copy + (copy[0] == '/');
#ifdef _WIN32
    if (copy[0] && copy[1] == ':') segment = copy + 2 + (copy[2] == '/');
    else if (copy[0] == '/' && copy[1] == '/') {
        char *server_end = strchr(copy + 2, '/');
        char *share_end = server_end ? strchr(server_end + 1, '/') : NULL;
        if (!share_end) return make_directory(copy);
        segment = share_end + 1;
    }
#endif
    for (char *ch = segment; *ch; ++ch) {
        if (*ch != '/' || ch == segment || ch[-1] == '/') continue;
        *ch = 0;
        if (!make_directory(copy)) return false;
        *ch = '/';
    }
    return make_directory(copy);
}
