#pragma once
// MergedDocument.hpp -- ported from Common/Util/Json/MergedDocument.h.

#include <nlohmann/json.hpp>
#include <vector>

namespace nkhook::util {

enum class MergeMode { INSERTIVE, SUBSTITUTIVE };

class MergedDocument {
    std::vector<nlohmann::ordered_json> documentsToMerge;
    nlohmann::ordered_json mergedDocument;
public:
    MergedDocument() = default;
    void Add(nlohmann::ordered_json doc);
    void Add(nlohmann::ordered_json doc, MergeMode mode);
    const nlohmann::ordered_json& GetMerged() const;
};

nlohmann::ordered_json Merge(nlohmann::ordered_json base,
                             nlohmann::ordered_json next,
                             MergeMode mode);

} // namespace nkhook::util
