#pragma once

#include <cstdarg>
#include <functional>
#include <string>

namespace Common {
	namespace Logging {
		namespace Logger {
			enum class LogLevel {
				INFO,
				ERR,
				SUCCESS,
				DEBUG,
				WARNING
			};

			// Receives fully formatted log lines. When a sink is installed, log
			// lines are delivered to it instead of the console (used by the
			// DevKit GUI to capture output).
			using LogSink = std::function<void(LogLevel, const std::string&)>;
			void SetSink(LogSink sink);
			void ClearSink();

			size_t* GetCursor();
			void SetCursor(size_t x, size_t y);
			size_t Print(const char* fmt, ...);
			size_t Print(LogLevel level, const char* fmt, ...);
			size_t VPrint(LogLevel level, const char* fmt, va_list lst);
			void Progress(size_t index, size_t max, const char* fmt, ...);
		}
	}
}