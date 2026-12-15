#include "mod/FastExpMod.hpp"
#include <pl/ModMenu.hpp>
#include <string>

namespace fast_exp {
namespace {
constexpr std::string_view kModuleId = "fast_exp.main";
}

FastExpMod& FastExpMod::instance() {
    static FastExpMod mod;
    return mod;
}

FastExpMod::FastExpMod() : self(*ll::mod::NativeMod::current()) {}

bool FastExpMod::load() {
    self.getLogger().info("Fast Exp loaded (crash-fix build).");
    return true;
}

bool FastExpMod::enable() {
    // IMPORTANT:
    // Do not register an onToggle std::function here.
    // The previous callback caused SIGSEGV inside libpreloader's
    // pl::modmenu::registerModule on this LeviLauncher build.
    const bool ok =
        pl::modmenu::ModuleBuilder(std::string(kModuleId), std::string("Fast Exp"))
            .modId(self.getId())
            .description("Fast Exp native test module")
            .defaultEnabled(true)
            .config("fast_exp_enabled", "Fast Exp enabled",
                    pl::modmenu::ConfigType::Toggle, "true")
            .registerModule();

    self.getLogger().info("Fast Exp Mod Menu registration: {}",
                          ok ? "OK" : "FAILED");
    return ok;
}

bool FastExpMod::disable() {
    pl::modmenu::unregisterModule(kModuleId);
    return true;
}

bool FastExpMod::unload() {
    pl::modmenu::unregisterModule(kModuleId);
    return true;
}
}
