#pragma once
// FactorySingletons.hpp -- the three factory constructor patches.
//
// Windows: Patches/CBloonFactory/Constructor.cpp, CTowerFactory/Constructor.cpp,
// CWeaponFactory/Constructor.cpp. Each one does nothing but record `this`, so
// the CFlagStringConvertor hooks can tell which factory is registering a name
// table. The bodies are layout-free, which makes them the safest patches to
// port first.

#include "IPatch.hpp"

namespace nkhook::patches {

class BloonFactoryConstructor : public IPatch {
public:
    BloonFactoryConstructor() : IPatch("CBloonFactory::Constructor") {}
    bool Apply() override;
};

class TowerFactoryConstructor : public IPatch {
public:
    TowerFactoryConstructor() : IPatch("CTowerFactory::Constructor") {}
    bool Apply() override;
};

class WeaponFactoryConstructor : public IPatch {
public:
    WeaponFactoryConstructor() : IPatch("CWeaponFactory::Constructor") {}
    bool Apply() override;
};

} // namespace nkhook::patches
