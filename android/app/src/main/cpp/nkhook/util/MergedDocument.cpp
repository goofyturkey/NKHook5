#include "MergedDocument.hpp"

#include "../../log.hpp"

namespace nkhook::util {

nlohmann::ordered_json Merge(nlohmann::ordered_json base,
                             nlohmann::ordered_json next,
                             MergeMode mode) {
    nlohmann::ordered_json result = base;
    if (next.is_null()) return base;
    if (result.is_null()) return next;
    if (result.type() != next.type()) {
        NKH_LOGW("merge: differing types; taking the newer document");
        return next;
    }
    if (result.is_array() && next.is_array()) {
        for (std::size_t i = 0; i < next.size(); ++i) {
            if (next[i].is_null()) continue;
            if (mode == MergeMode::INSERTIVE) { result.push_back(next[i]); continue; }
            if (result.size() <= i) { result.push_back(next[i]); continue; }
            if (result[i].is_primitive() && next[i].is_primitive()) result[i] = next[i];
            if (result[i].is_array() && next[i].is_array())
                result[i] = Merge(result[i], next[i], mode);
            if (result[i].is_object() && next[i].is_object())
                result[i] = Merge(result[i], next[i], mode);
            if (result[i].type() != next[i].type()) result[i] = next[i];
        }
    }
    if (result.is_object() && next.is_object()) {
        if (next.contains("MERGE_MODE")) {
            if (next["MERGE_MODE"] == "INSERTIVE") mode = MergeMode::INSERTIVE;
            if (next["MERGE_MODE"] == "SUBSTITUTIVE") mode = MergeMode::SUBSTITUTIVE;
        }
        for (const auto& [key, value] : next.items()) {
            if (!result.contains(key)) { result[key] = value; continue; }
            result[key] = Merge(result[key], value, mode);
        }
    }
    if (result.is_primitive() && next.is_primitive()) result = next;
    return result;
}

void MergedDocument::Add(nlohmann::ordered_json doc) {
    if (doc.is_null()) return;
    documentsToMerge.push_back(doc);
    MergeMode mode = MergeMode::SUBSTITUTIVE;
    if (doc.contains("MERGE_MODE")) {
        if (doc["MERGE_MODE"] == "INSERTIVE") mode = MergeMode::INSERTIVE;
        if (doc["MERGE_MODE"] == "SUBSTITUTIVE") mode = MergeMode::SUBSTITUTIVE;
    }
    mergedDocument = Merge(mergedDocument, doc, mode);
}

void MergedDocument::Add(nlohmann::ordered_json doc, MergeMode mode) {
    if (doc.is_null()) return;
    documentsToMerge.push_back(doc);
    mergedDocument = Merge(mergedDocument, doc, mode);
}

const nlohmann::ordered_json& MergedDocument::GetMerged() const {
    return mergedDocument;
}

} // namespace nkhook::util
