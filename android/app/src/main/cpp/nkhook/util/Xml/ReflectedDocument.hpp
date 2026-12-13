#pragma once
// ReflectedDocument.hpp -- the .rxml patch format.
//
// Ported from Common/Util/Xml/ReflectedDocument.h. A mod does not have to
// replace a whole .xml file: it can ship a same-named .rxml next to it that
// says which nodes to select, delete, insert or rewrite, and AssetServer
// applies that patch to the vanilla document. Without this the game never sees
// the mod's text at all, which is the "the mod loads but its .rxml/.xml text
// does not" symptom.

#include <rapidxml.hpp>

#include <string>

namespace nkhook::xml {

class ReflectedDocument {
    rapidxml::xml_document<>* reflect_document = nullptr;
public:
    ReflectedDocument() = default;
    // `filter` is the .rxml text.
    explicit ReflectedDocument(const std::string& filter);
    ~ReflectedDocument();
    ReflectedDocument(const ReflectedDocument&) = delete;
    ReflectedDocument& operator=(const ReflectedDocument&) = delete;

    // Apply this patch to `victim` (parsed from the .xml).
    void Reflect(rapidxml::xml_document<>* victim);
};

} // namespace nkhook::xml
