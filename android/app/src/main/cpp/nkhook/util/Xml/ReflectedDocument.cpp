#include "ReflectedDocument.hpp"

#include "../../../log.hpp"

#include <utility>
#include <vector>

namespace nkhook::xml {

namespace {

// Apply every operation below `reflectNode` to `victim`, descending into
// `current_selection` (null = the document root). Ported verbatim from
// Common/Util/Xml/ReflectedDocument.cpp, including the "the node may have been
// deleted by a nested <Delete/>" re-check.
void ExecuteReflect(rapidxml::xml_node<>* reflectNode,
                    rapidxml::xml_document<>* victim,
                    rapidxml::xml_node<>* current_selection) {
    rapidxml::xml_node<>* curOp = reflectNode->first_node();
    while (curOp) {
        std::string opName(curOp->name());

        if (opName == "Select") {
            std::string node;
            std::string match;
            std::string with;

            rapidxml::xml_attribute<>* opParam = curOp->first_attribute();
            while (opParam) {
                std::string paramName(opParam->name());
                if (paramName == "node") node = opParam->value();
                if (paramName == "match") match = opParam->value();
                if (paramName == "with") with = opParam->value();
                opParam = opParam->next_attribute();
            }

            if (match.empty() && !with.empty() || !match.empty() && with.empty()) {
                NKH_LOGW("rxml: \"match\" requires a corresponding \"with\" "
                         "and vice-versa");
                curOp = curOp->next_sibling();
                continue;
            }

            rapidxml::xml_node<>* victimNode =
                current_selection ? current_selection->first_node()
                                  : victim->first_node();
            while (victimNode) {
                std::string victimNodeName(victimNode->name());

                bool matches = match.empty();
                if (!match.empty()) {
                    rapidxml::xml_attribute<>* victimAttrib =
                        victimNode->first_attribute();
                    while (victimAttrib) {
                        if (std::string(victimAttrib->name()) == match &&
                            std::string(victimAttrib->value()) == with)
                            matches = true;
                        victimAttrib = victimAttrib->next_attribute();
                    }
                }

                if (victimNodeName == node && matches)
                    ExecuteReflect(curOp, victim, victimNode);

                // A nested <Delete/> can remove the node we were holding.
                if (victimNode == nullptr || victimNode->parent() == nullptr)
                    break;
                victimNode = victimNode->next_sibling();
            }
        }

        if (opName == "Delete") {
            if (current_selection == nullptr) {
                NKH_LOGW("rxml: Please <Select/> before deleting an element!");
                curOp = curOp->next_sibling();
                continue;
            }
            if (victim == current_selection) {
                NKH_LOGW("rxml: Do not <Delete/> the entire document!");
                curOp = curOp->next_sibling();
                continue;
            }
            current_selection->parent()->remove_node(current_selection);
        }

        if (opName == "Insert") {
            std::string node;
            std::vector<std::pair<std::string, std::string>> attribCopies;

            rapidxml::xml_attribute<>* opParam = curOp->first_attribute();
            if (opParam == nullptr) {
                NKH_LOGE("rxml: Insert operation must have 'node' as the "
                         "first attribute");
                curOp = curOp->next_sibling();
                continue;
            }
            if (std::string(opParam->name()) == "node") {
                node = opParam->value();
                opParam = opParam->next_attribute();
            } else {
                NKH_LOGE("rxml: Insert operation must have 'node' as the "
                         "first attribute, not '%s'", opParam->name());
                curOp = curOp->next_sibling();
                continue;
            }
            while (opParam) {
                attribCopies.emplace_back(opParam->name(), opParam->value());
                opParam = opParam->next_attribute();
            }

            rapidxml::xml_node<>* newNode = victim->allocate_node(
                rapidxml::node_element,
                victim->allocate_string(node.c_str()),
                victim->allocate_string(curOp->value()),
                node.size(),
                curOp->value_size());
            for (const auto& [key, value] : attribCopies) {
                newNode->append_attribute(victim->allocate_attribute(
                    victim->allocate_string(key.c_str()),
                    victim->allocate_string(value.c_str()),
                    key.size(),
                    value.size()));
            }
            ExecuteReflect(curOp, victim, newNode);
            if (current_selection)
                current_selection->append_node(newNode);
            else
                victim->append_node(newNode);
        }

        if (opName == "Replace") {
            std::string match;
            std::string with;

            rapidxml::xml_attribute<>* opParam = curOp->first_attribute();
            while (opParam) {
                std::string paramName(opParam->name());
                if (paramName == "match") match = opParam->value();
                if (paramName == "with") with = opParam->value();
                opParam = opParam->next_attribute();
            }

            if (match.empty() && !with.empty() || !match.empty() && with.empty()) {
                NKH_LOGW("rxml: \"match\" requires a corresponding \"with\" "
                         "and vice-versa");
                curOp = curOp->next_sibling();
                continue;
            }

            if (current_selection) {
                rapidxml::xml_attribute<>* victimAttrib =
                    current_selection->first_attribute();
                while (victimAttrib) {
                    std::string attribName(victimAttrib->name());
                    if (attribName == match) {
                        current_selection->remove_attribute(victimAttrib);
                        current_selection->append_attribute(
                            victim->allocate_attribute(
                                victim->allocate_string(attribName.c_str()),
                                victim->allocate_string(with.c_str()),
                                attribName.size(),
                                with.size()));
                    }
                    victimAttrib = victimAttrib->next_attribute();
                }
            }
        }

        curOp = curOp->next_sibling();
    }
}

} // namespace

ReflectedDocument::ReflectedDocument(const std::string& filter) {
    rapidxml::xml_document<>* filterDoc = new rapidxml::xml_document<>();
    char* allocated = filterDoc->allocate_string(filter.c_str(), filter.size() + 1);
    allocated[filter.size()] = 0;
    filterDoc->parse<0>(allocated);
    reflect_document = filterDoc;
}

ReflectedDocument::~ReflectedDocument() {
    delete reflect_document;
}

void ReflectedDocument::Reflect(rapidxml::xml_document<>* victim) {
    if (!reflect_document) return;
    rapidxml::xml_node<>* reflectNode = reflect_document->first_node();
    while (reflectNode) {
        if (std::string(reflectNode->name()) == "Reflect") {
            ExecuteReflect(reflectNode, victim, nullptr);
            break;
        }
        reflectNode = reflectNode->next_sibling();
    }
}

} // namespace nkhook::xml
