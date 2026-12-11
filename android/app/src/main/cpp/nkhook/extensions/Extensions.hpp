#pragma once
// Extensions.hpp -- the extension system, ported from Common/Extensions.
//
// The Windows tree registers six extensions (Bloon/Tower/Weapon/Status flags,
// MergeIgnore, Sheets) plus StatusDefinitions. All are ported; StatusDefinitions
// stays a stand-in because the consuming class is not in the NKHook5 tree.

#include <nlohmann/json.hpp>

#include <memory>
#include <string>
#include <vector>

namespace nkhook::ext {

class Extension {
    std::string name;
    std::string target;
public:
    Extension(std::string name, std::string target)
        : name(std::move(name)), target(std::move(target)) {}
    virtual ~Extension() = default;

    virtual const std::string& GetName() const { return name; }
    virtual const std::string& GetTarget() const { return target; }
    virtual bool IsCustomDocument() const { return false; }
    virtual void UseData(void* content, std::size_t contentLen) {
        (void)content; (void)contentLen;
    }
};

class JsonExtension : public Extension {
public:
    using Extension::Extension;
    void UseData(void* content, std::size_t contentLen) override;
    virtual void UseJsonData(nlohmann::json content) { (void)content; }
};

class FlagsExtension : public JsonExtension {
    std::vector<std::string> registeredFlags;
public:
    FlagsExtension(std::string name, std::string target)
        : JsonExtension(std::move(name), std::move(target)) {}
    bool IsCustomDocument() const override { return true; }
    void UseJsonData(nlohmann::json content) override;
    const std::vector<std::string>& GetFlags() const { return registeredFlags; }
    virtual void UseFlagData(const std::vector<std::string>& flags) { (void)flags; }
};

class MergeIgnoreExtension : public JsonExtension {
    std::vector<std::string> ignoreGlobs;
public:
    MergeIgnoreExtension();
    bool IsCustomDocument() const override { return true; }
    void UseJsonData(nlohmann::json content) override;
    const std::vector<std::string>& GetIgnores() const { return ignoreGlobs; }
};

class SheetsExtension : public JsonExtension {
    std::vector<std::string> sheetNames;
public:
    SheetsExtension();
    bool IsCustomDocument() const override { return true; }
    void UseJsonData(nlohmann::json content) override;
    const std::vector<std::string>& GetSheetNames() const { return sheetNames; }
};

class StatusDefinitionsExt : public Extension {
public:
    StatusDefinitionsExt();
    bool IsCustomDocument() const override { return false; }
    void UseData(void* content, std::size_t contentLen) override;
};

class ExtensionManager {
    std::vector<Extension*> extensions;
    ExtensionManager();
public:
    static ExtensionManager& get();

    void add(Extension* e) { extensions.push_back(e); }
    Extension* GetByName(const std::string& name);
    std::vector<Extension*> GetByTarget(const std::string& target);
    std::vector<Extension*> GetCustomDocuments();
    template <typename T> T* get() {
        for (auto* e : extensions) {
            if (auto* t = dynamic_cast<T*>(e)) return t;
        }
        return nullptr;
    }
};

} // namespace nkhook::ext
