#pragma once

#include <cstdarg>
#include <cstddef>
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

            // A sink receives complete messages, including progress. An empty
            // sink restores console output. Invocation is serialized by Logger.
            using Sink = std::function<void(LogLevel, const std::string&)>;
            void SetSink(Sink sink);

			size_t* GetCursor();
			void SetCursor(size_t x, size_t y);
			size_t Print(const char* fmt, ...);
			size_t Print(LogLevel level, const char* fmt, ...);
			size_t VPrint(LogLevel level, const char* fmt, va_list lst);
			void Progress(size_t index, size_t max, const char* fmt, ...);
		}
	}
}