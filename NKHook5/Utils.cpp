#include "Utils.h"

#include "Logging/Logger.h"

#include <Windows.h>
#include <Psapi.h>

#include <magic_enum/magic_enum.hpp>

#include <libhat/Scanner.hpp>

#include <cassert>
#include <cstdio>
#include <vector>

#define INRANGE(x,a,b)	(x >= a && x <= b) 
#define getBits( x )	(INRANGE((x&(~0x20)),'A','F') ? ((x&(~0x20)) - 'A' + 0xa) : (INRANGE(x,'0','9') ? x - '0' : 0))
#define getByte( x )	(getBits(x[0]) << 4 | getBits(x[1]))


using namespace NKHook5;
using namespace Common::Logging::Logger;

size_t Utils::GetModuleBase()
{
	return (size_t)GetModuleHandle(nullptr);
}
size_t Utils::GetBaseModuleSize()
{
	MODULEINFO info;
	GetModuleInformation(GetCurrentProcess(), GetModuleHandle(nullptr), &info, sizeof(info));
	return info.SizeOfImage;
}
size_t Utils::GetBaseModuleEnd()
{
	return GetModuleBase() + GetBaseModuleSize();
}
size_t Utils::FindPattern(std::string_view pattern)
{
	auto sig = hat::parse_signature(pattern);
	if (sig.has_value()) {
		const auto result = hat::find_pattern(sig.value(), ".text");
		return result.has_result() ? reinterpret_cast<uintptr_t>(result.get()) : NULL;
	} else {
		Print(LogLevel::ERR, "Sig failed with '%s' (%s)", pattern.data(), magic_enum::enum_name<hat::signature_parse_error>(sig.error()).data());
	}
	return 0;
}

size_t Utils::FindPattern(size_t rangeStart, size_t rangeEnd, std::string_view pattern) {
	auto sig = hat::parse_signature(pattern);
	if (sig.has_value()) {
		const auto result = hat::find_pattern(
				reinterpret_cast<const std::byte *>(rangeStart),
				reinterpret_cast<const std::byte *>(rangeEnd),
				sig.value());
		return result.has_result() ? reinterpret_cast<uintptr_t>(result.get()) : NULL;
	} else {
		Print(LogLevel::ERR, "Sig failed with '%s' (%s)", pattern.data(), magic_enum::enum_name<hat::signature_parse_error>(sig.error()).data());
	}
	return 0;
}

size_t Utils::FindPatternAnywhere(std::string_view pattern) {
	return FindPattern(GetModuleBase(), GetBaseModuleEnd(), pattern);
}

size_t Utils::FindStringInModule(std::string_view text) {
	//Convert the raw string into an IDA-style byte pattern (RTTI type names
	//live in .rdata, so a whole-module scan is required to find them)
	std::string pattern;
	pattern.reserve(text.size() * 3);
	for (const unsigned char c : text) {
		char encoded[4];
		snprintf(encoded, sizeof(encoded), "%02x ", c);
		pattern += encoded;
	}
	return FindPatternAnywhere(pattern);
}

std::string Utils::GetTypeName(void* object)
{
	void* vtable = *(void**)object;
	void** metaPtr = (void**)((size_t)vtable-(size_t)sizeof(void*));
	void** typeDesc = (void**)((size_t)*metaPtr+(sizeof(void*)*3));
	char* name = (char*)((size_t)*typeDesc+(sizeof(void*)*3));
	return { name };
}