#include "Logger.h"

#include <mutex>
#include <stdio.h>
#include <iostream>
#include <Windows.h>

using namespace Common::Logging;

namespace {
	// Guards the log sink, which may be installed by one thread (the DevKit
	// GUI) and invoked from arbitrary feature threads.
	std::mutex g_sinkMutex;
	Logger::LogSink g_sink;

	Logger::LogSink GetSink() {
		std::lock_guard<std::mutex> lock(g_sinkMutex);
		return g_sink;
	}
}

void Logger::SetSink(LogSink sink)
{
    std::lock_guard<std::mutex> lock(g_sinkMutex);
    g_sink = std::move(sink);
}

void Logger::ClearSink()
{
    std::lock_guard<std::mutex> lock(g_sinkMutex);
    g_sink = nullptr;
}

size_t* Logger::GetCursor()
{
	size_t loc[2];
    HANDLE hOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO cbsi;
    GetConsoleScreenBufferInfo(hOutput, &cbsi);
    loc[0] = cbsi.dwCursorPosition.X;
    loc[1] = cbsi.dwCursorPosition.Y;
	return loc;
}

void Logger::SetCursor(size_t x, size_t y)
{
    HANDLE hOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    COORD coord;
    coord.X = x;
    coord.Y = y;
    SetConsoleCursorPosition(hOutput, coord);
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
    std::ostream* tgtStream = &std::cout;
    size_t required = vsnprintf(nullptr, 0, fmt, lst) + 1;
    if (required < 2) {
        return 0;
    }
    char* buffer = new char[required];
    vsprintf_s(buffer, required, fmt, lst);
    //If a sink is installed (e.g. the DevKit GUI), deliver the line to it
    //instead of the console
    if (const Logger::LogSink sink = GetSink()) {
        bool visible = true;
#ifndef _DEBUG
        visible = (level != LogLevel::DEBUG);
#endif
        if (visible) {
            sink(level, buffer);
        }
        delete[] buffer;
        return required;
    }
    HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
    switch (level) {
    case LogLevel::SUCCESS: {
        SetConsoleTextAttribute(hConsole, 10);
        break;
    }
    case LogLevel::DEBUG:
#ifndef _DEBUG
    {
        break;
    }
#endif
    case LogLevel::WARNING: {
        tgtStream = &std::cerr;
        SetConsoleTextAttribute(hConsole, 14);
        break;
    }
    case LogLevel::ERR: {
        tgtStream = &std::cerr;
        SetConsoleTextAttribute(hConsole, 12);
        break;
    }
    case LogLevel::INFO:
    default: {
        SetConsoleTextAttribute(hConsole, 7);
        break;
    }
    }
    *tgtStream << buffer << std::endl << std::flush;
    return required;
}

void Logger::Progress(size_t index, size_t max, const char* fmt, ...)
{
    //With a sink installed there is no console cursor to move around; emit a
    //normal log line carrying the same information instead
    if (GetSink()) {
        va_list lst;
        va_start(lst, fmt);
        char msg[2048]{};
        vsnprintf(msg, sizeof(msg), fmt, lst);
        va_end(lst);
        Logger::Print(LogLevel::INFO, "%s ( %zu / %zu )", msg, index, max);
        return;
    }
    size_t* pos = Logger::GetCursor();
    Logger::SetCursor(pos[0], pos[1] - 1);
    va_list lst;
    va_start(lst, fmt);
    size_t len = Logger::Print(LogLevel::INFO, fmt, lst);
    va_end(lst);
    pos = Logger::GetCursor();
    Logger::SetCursor(pos[0]+len-1, pos[1]-1);
    Logger::Print("( %d / %d )", index, max);
}
