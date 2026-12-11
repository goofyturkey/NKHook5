#include "../log.hpp"

#include <fcntl.h>
#include <mutex>
#include <unistd.h>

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
    if (g_log_fd < 0) return;
    ::write(g_log_fd, line, std::strlen(line));
    ::write(g_log_fd, "\n", 1);
}

} // namespace nkhook
