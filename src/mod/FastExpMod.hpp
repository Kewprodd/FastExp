#pragma once

// LeviLauncher Preloader SDK 0.2.2 exposes NativeMod through pl/Mod.hpp.
// ll::mod::NativeMod is an alias provided by that header.
#include <pl/Mod.hpp>

namespace fast_exp {
class FastExpMod {
public:
    static FastExpMod& instance();
    bool load();
    bool enable();
    bool disable();
    bool unload();

private:
    FastExpMod();
    ll::mod::NativeMod& self;
};
}
