#pragma once

#include <pl/Mod.hpp>

namespace fast_exp {

class FastExpMod {
public:
    static FastExpMod& instance();
    FastExpMod();

    bool load();
    bool enable();
    bool disable();
    bool unload();

private:
    ll::mod::NativeMod& self;
};

}
