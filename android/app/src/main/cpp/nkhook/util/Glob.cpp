#include "Glob.hpp"

#include <algorithm>

namespace nkhook::util {

namespace {

std::string Sanitize(std::string p) {
    std::replace(p.begin(), p.end(), '\\', '/');
    return p;
}

bool MatchPart(const std::string& pathPart, const std::string& globPart) {
    if (globPart == "*") return true;
    if (globPart.find('.') != std::string::npos && pathPart.find('.') != std::string::npos) {
        auto gdot = globPart.find('.');
        auto pdot = pathPart.find('.');
        return MatchPart(pathPart.substr(0, pdot), globPart.substr(0, gdot)) &&
               MatchPart(pathPart.substr(pdot + 1), globPart.substr(gdot + 1));
    }
    return pathPart == globPart;
}

} // namespace

Glob::Glob(std::string globStr) {
    std::string s = Sanitize(std::move(globStr));
    size_t pos;
    while ((pos = s.find('/')) != std::string::npos) {
        globParts.push_back(s.substr(0, pos));
        s = s.substr(pos + 1);
    }
    if (!s.empty()) globParts.push_back(s);
}

bool Glob::Match(std::string filePath) const {
    std::string s = Sanitize(std::move(filePath));
    std::vector<std::string> parts;
    size_t pos;
    while ((pos = s.find('/')) != std::string::npos) {
        parts.push_back(s.substr(0, pos));
        s = s.substr(pos + 1);
    }
    if (!s.empty()) parts.push_back(s);
    if (parts.size() != globParts.size()) return false;
    for (size_t i = 0; i < parts.size(); ++i)
        if (!MatchPart(parts[i], globParts[i])) return false;
    return true;
}

} // namespace nkhook::util
