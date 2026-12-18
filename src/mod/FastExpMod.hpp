#pragma once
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
