#include "mod/FastExpMod.hpp"
#include <pl/ModMenu.hpp>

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
    self.getLogger().info("Fast Exp test mod loaded.");
    return true;
}
bool FastExpMod::enable() {
    const bool ok = pl::modmenu::ModuleBuilder(std::string(kModuleId), "Fast Exp")
        .modId(self.getId())
        .description("Native test build for Minecraft Bedrock 1.26.60.x")
        .defaultEnabled(true)
        .config("fast_exp_enabled", "Fast Exp enabled",
                pl::modmenu::ConfigType::Toggle, "true")
        .onToggle(onToggle)
        .registerModule();
    self.getLogger().info("Fast Exp Mod Menu registration: {}", ok ? "OK" : "FAILED");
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
void FastExpMod::onToggle(std::string_view moduleId, bool state) {
    if (moduleId == kModuleId) instance().setEnabled(state);
}
void FastExpMod::setEnabled(bool state) {
    enabled = state;
    self.getLogger().info("Fast Exp toggle: {}", enabled ? "ON" : "OFF");
}
}
