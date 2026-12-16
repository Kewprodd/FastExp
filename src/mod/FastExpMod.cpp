#include "mod/FastExpMod.hpp"

namespace fast_exp {

FastExpMod& FastExpMod::instance() {
    static FastExpMod mod;
    return mod;
}

FastExpMod::FastExpMod() : self(*ll::mod::NativeMod::current()) {}

bool FastExpMod::load() {
    self.getLogger().info("Fast Exp loaded (safe compatibility test).");
    return true;
}

bool FastExpMod::enable() {
    // Intentionally do not call pl::modmenu here.
    // The installed LeviLauncher 1.7.1 libpreloader crashes inside
    // pl::modmenu::registerModule when passed ModuleInfo built against
    // the SDK headers used by this project.
    self.getLogger().info("Fast Exp enabled (Mod Menu registration disabled).");
    return true;
}

bool FastExpMod::disable() {
    return true;
}

bool FastExpMod::unload() {
    return true;
}

}
