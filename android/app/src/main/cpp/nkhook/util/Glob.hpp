#pragma once
// Glob.hpp -- ported from Common/Util/Glob.h.

#include <string>
#include <vector>

namespace nkhook::util {

class Glob {
    std::vector<std::string> globParts;
public:
    Glob() = default;
    Glob(std::string globStr);
    bool Match(std::string path) const;
};

} // namespace nkhook::util
