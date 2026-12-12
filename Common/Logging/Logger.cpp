#include "Logger.h"

#include <cstdio>
#include <iostream>
#include <mutex>
#include <vector>
#ifdef _WIN32
#include <Windows.h>
#else
#include <unistd.h>
#endif

using namespace Common::Logging;

namespace {
    std::recursive_mutex outputMutex;
    Logger::Sink outputSink;
}

void Logger::SetSink(Sink sink) {
    std::lock_guard<std::recursive_mutex> guard(outputMutex);
    outputSink = std::move(sink);
}

size_t* Logger::GetCursor()
{
    // Retain the existing pointer API without returning a dangling stack pointer.
    static thread_local size_t loc[2] = {};
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO cbsi{};
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &cbsi)) {
        loc[0] = cbsi.dwCursorPosition.X;
        loc[1] = cbsi.dwCursorPosition.Y;
    }
#endif
    // POSIX terminals do not expose a synchronous cursor query. Progress uses
    // carriage returns there, so no terminal input needs to be consumed.
    return loc;
}

void Logger::SetCursor(size_t x, size_t y)
{
    std::lock_guard<std::recursive_mutex> guard(outputMutex);
#ifdef _WIN32
    COORD coord{static_cast<SHORT>(x), static_cast<SHORT>(y)};
    SetConsoleCursorPosition(GetStdHandle(STD_OUTPUT_HANDLE), coord);
#else
    if (isatty(STDOUT_FILENO))
        std::cout << "\033[" << y + 1 << ';' << x + 1 << 'H' << std::flush;
#endif
}

size_t Logger::Print(const char* fmt, ...)
{
    va_list lst;
    va_start(lst, fmt);
    size_t len = Logger::VPrint(LogLevel::INFO, fmt, lst);
    va_end(lst);
    return len;
}

size_t Logger::Print(LogLevel level, const char* fmt, ...)
{
    va_list lst;
    va_start(lst, fmt);
    size_t len = Logger::VPrint(level, fmt, lst);
    va_end(lst);
    return len;
}

size_t Logger::VPrint(LogLevel level, const char* fmt, va_list lst)
{
    std::lock_guard<std::recursive_mutex> guard(outputMutex);
    // ARM va_list implementations may be consumed by vsnprintf. Never reuse
    // the same list for sizing and formatting (even on platforms where it works).
    va_list sizing;
    va_copy(sizing, lst);
    int length = std::vsnprintf(nullptr, 0, fmt, sizing);
    va_end(sizing);
    if (length <= 0)
        return 0;
    std::vector<char> buffer(static_cast<size_t>(length) + 1);
    va_list formatting;
    va_copy(formatting, lst);
    std::vsnprintf(buffer.data(), buffer.size(), fmt, formatting);
    va_end(formatting);

    if (outputSink) {
        outputSink(level, std::string(buffer.data(), static_cast<size_t>(length)));
        return buffer.size();
    }

    bool errorStream = level == LogLevel::ERR || level == LogLevel::WARNING;
#ifdef _DEBUG
    errorStream = errorStream || level == LogLevel::DEBUG;
#endif
    std::ostream& stream = errorStream ? std::cerr : std::cout;
#ifdef _WIN32
    HANDLE console = GetStdHandle(errorStream ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    WORD color = level == LogLevel::SUCCESS ? 10 :
        level == LogLevel::ERR ? 12 : errorStream ? 14 : 7;
    SetConsoleTextAttribute(console, color);
#endif
    stream << buffer.data() << std::endl;
#ifdef _WIN32
    SetConsoleTextAttribute(console, 7);
#endif
    return buffer.size();
}

void Logger::Progress(size_t index, size_t max, const char* fmt, ...)
{
    std::lock_guard<std::recursive_mutex> guard(outputMutex);
    if (outputSink) {
        va_list args, sizing;
        va_start(args, fmt);
        va_copy(sizing, args);
        int length = std::vsnprintf(nullptr, 0, fmt, sizing);
        va_end(sizing);
        if (length >= 0) {
            std::vector<char> text(static_cast<size_t>(length) + 1);
            std::vsnprintf(text.data(), text.size(), fmt, args);
            outputSink(LogLevel::INFO, std::string(text.data()) + "( " +
                std::to_string(index) + " / " + std::to_string(max) + " )");
        }
        va_end(args);
        return;
    }

#ifdef _WIN32
    size_t* pos = Logger::GetCursor();
    Logger::SetCursor(0, pos[1] == 0 ? 0 : pos[1] - 1);
#else
    // Redirected output stays plain text; interactive terminals update in place.
    if (isatty(STDOUT_FILENO))
        std::cout << '\r';
#endif
    va_list lst;
    va_start(lst, fmt);
    std::vprintf(fmt, lst);
    va_end(lst);
    std::printf("( %zu / %zu )", index, max);
#ifdef _WIN32
    std::printf("\n");
#else
    if (!isatty(STDOUT_FILENO) || index >= max)
        std::printf("\n");
#endif
    std::fflush(stdout);
}
