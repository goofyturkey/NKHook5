#include "../log.hpp"

#include <fcntl.h>
#include <mutex>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <string>

namespace nkhook {

namespace {
int g_log_fd = -1;
std::string g_log_path;
std::mutex g_log_mutex;
} // namespace

void set_log_file(const char* path) {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (g_log_fd >= 0) {
        ::close(g_log_fd);
        g_log_fd = -1;
    }
    g_log_path.clear();
    if (path && *path) {
        g_log_fd = ::open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (g_log_fd >= 0) g_log_path = path;
    }
}

const char* log_file_path() { return g_log_path.c_str(); }

void log_emit(int level, const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    __android_log_print(level, NKH_TAG, "%s", buf);

    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (g_log_fd >= 0) {
        ::write(g_log_fd, buf, std::strlen(buf));
        ::write(g_log_fd, "\n", 1);
    }
}

void crash_log(const char* line) {
    if (g_log_fd < 0) {
        // The crash handler is the last resort: if no log file was ever opened,
        // try the app's external files dir before giving up.
        if (!set_default_log_file()) return;
    }
    ::write(g_log_fd, line, std::strlen(line));
    ::write(g_log_fd, "\n", 1);
}

bool set_default_log_file() {
    if (g_log_fd >= 0) return true;

    // /proc/self/cmdline starts with the package name, NUL-separated.
    char pkg[128] = {0};
    int fd = ::open("/proc/self/cmdline", O_RDONLY);
    if (fd < 0) return false;
    ssize_t n = ::read(fd, pkg, sizeof(pkg) - 1);
    ::close(fd);
    if (n <= 0) return false;
    pkg[n] = 0;
    // Keep only the first (package-name) token; cmdline is NUL-separated, but
    // be tolerant of a trailing newline.
    for (ssize_t i = 0; i < n; ++i) {
        if (pkg[i] == '\0' || pkg[i] == '\n' || pkg[i] == '\r') {
            pkg[i] = 0;
            break;
        }
    }

    // The external mount point varies between devices and Android versions.
    const char* roots[] = {
        "/storage/emulated/0/Android/data",
        "/sdcard/Android/data",
        "/data/media/0/Android/data",
    };
    for (const char* root : roots) {
        char dir[384];
        std::snprintf(dir, sizeof(dir), "%s/%s/files", root, pkg);
        // mkdir -p, one component at a time.
        for (char* p = dir + 1; *p; ++p) {
            if (*p != '/') continue;
            *p = 0;
            ::mkdir(dir, 0771);
            *p = '/';
        }
        ::mkdir(dir, 0771);

        char path[512];
        std::snprintf(path, sizeof(path), "%s/nkhook5.log", dir);
        set_log_file(path);
        if (g_log_fd >= 0) return true;
    }
    return false;
}

} // namespace nkhook
