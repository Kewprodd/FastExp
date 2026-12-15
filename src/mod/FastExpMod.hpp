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
    bool enabled = true;
    static void onToggle(std::string_view moduleId, bool state);
    void setEnabled(bool state);
};
}
