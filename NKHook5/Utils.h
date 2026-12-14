#pragma once

#include <string>

namespace NKHook5
{
	class Utils {
	public:
		static size_t GetModuleBase();
		static size_t GetBaseModuleSize();
		static size_t GetBaseModuleEnd();
		// Searches the executable's .text section for an IDA-style byte pattern
		static size_t FindPattern(std::string_view pattern);
		static size_t FindPattern(size_t rangeStart, size_t rangeEnd, std::string_view pattern);
		// Searches the whole module image (.text, .rdata, .data, ...) for an IDA-style byte pattern
		static size_t FindPatternAnywhere(std::string_view pattern);
		// Searches the whole module image for a plain ASCII string (used for RTTI type names)
		static size_t FindStringInModule(std::string_view text);
		static std::string GetTypeName(void* object);
	};
}