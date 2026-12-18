#include "mod/FastExpMod.hpp"

#include <pl/memory/Hook.hpp>
#include <pl/memory/Signature.hpp>

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <mutex>

namespace fast_exp {
namespace {

using UseItemFn = bool (*)(void*, void*, std::uint32_t);

UseItemFn gameModeUseItemOriginal = nullptr;
UseItemFn survivalModeUseItemOriginal = nullptr;
std::uintptr_t gameModeUseItemAddress = 0;
std::uintptr_t survivalModeUseItemAddress = 0;
std::atomic<unsigned> loggedCalls{0};
std::mutex fileMutex;
std::filesystem::path diagnosticFile;

constexpr std::string_view kGameModeUseItemPattern =
    "? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? D1 57 D0 3B D5 F4 03 00 AA E0 03 00 91";
constexpr std::string_view kSurvivalModeUseItemPattern =
    "? ? ? 39 ? ? ? 34 ? ? ? ? ? ? ? 39 ? ? ? 34 ? ? ? A9 FD 03 00 91 E1 03 1F 2A ? ? ? ? E0 03 1F 2A ? ? ? A8 C0 03 5F D6 ? ? ? ? ? ? ? 39";

void writeItemSnapshot(const char* hookName, void* item, std::uint32_t mode) {
    const unsigned index = loggedCalls.fetch_add(1, std::memory_order_relaxed);
    if (index >= 100 || !item) return;

    // ItemStack is the second argument of both verified useItem functions.
    // Capture only a short prefix for offline layout identification.
    std::array<std::uint8_t, 64> bytes{};
    const auto* source = reinterpret_cast<const volatile std::uint8_t*>(item);
    for (std::size_t i = 0; i < bytes.size(); ++i) bytes[i] = source[i];

    std::lock_guard<std::mutex> lock(fileMutex);
    std::ofstream out(diagnosticFile, std::ios::app);
    if (!out) return;
    out << "call=" << index << " hook=" << hookName
        << " item=0x" << std::hex << reinterpret_cast<std::uintptr_t>(item)
        << " mode=0x" << mode << " bytes=";
    for (const auto byte : bytes) {
        out << std::setw(2) << std::setfill('0') << std::hex
            << static_cast<unsigned>(byte);
    }
    out << std::dec << '\n';
    out.flush();
}

bool gameModeUseItemDetour(void* gameMode, void* item, std::uint32_t mode) {
    writeItemSnapshot("GameMode::useItem", item, mode);
    return gameModeUseItemOriginal
        ? gameModeUseItemOriginal(gameMode, item, mode)
        : false;
}

bool survivalModeUseItemDetour(void* gameMode, void* item, std::uint32_t mode) {
    writeItemSnapshot("SurvivalMode::useItem", item, mode);
    return survivalModeUseItemOriginal
        ? survivalModeUseItemOriginal(gameMode, item, mode)
        : false;
}

bool installUseItemHook(std::uintptr_t address, void* detour, void** original,
                        const char* name, pl::log::Logger& logger) {
    if (!address) {
        logger.warn("Fast Exp diagnostic: {} signature not found", name);
        return false;
    }
    const int result = pl::memory::hook(reinterpret_cast<void*>(address), detour, original);
    if (result != 0) {
        logger.error("Fast Exp diagnostic: hook failed for {} (code {})", name, result);
        return false;
    }
    logger.info("Fast Exp diagnostic: hooked {} at 0x{:x}", name, address);
    return true;
}

} // namespace

FastExpMod& FastExpMod::instance() {
    static FastExpMod mod;
    return mod;
}

FastExpMod::FastExpMod() : self(*ll::mod::NativeMod::current()) {}

bool FastExpMod::load() {
    self.getLogger().info("Fast Exp diagnostic build loaded.");
    return true;
}

bool FastExpMod::enable() {
    std::error_code ec;
    std::filesystem::create_directories(self.getDataDir(), ec);
    diagnosticFile = self.getDataDir() / "fast_exp_item_dump.txt";
    {
        std::lock_guard<std::mutex> lock(fileMutex);
        std::ofstream out(diagnosticFile, std::ios::trunc);
        if (out) out << "Fast Exp ItemStack diagnostic; first 100 useItem calls\n";
    }

    gameModeUseItemAddress = pl::memory::resolveSignature(kGameModeUseItemPattern, "libminecraftpe.so");
    survivalModeUseItemAddress = pl::memory::resolveSignature(kSurvivalModeUseItemPattern, "libminecraftpe.so");

    bool installed = false;
    installed |= installUseItemHook(
        gameModeUseItemAddress,
        reinterpret_cast<void*>(&gameModeUseItemDetour),
        reinterpret_cast<void**>(&gameModeUseItemOriginal),
        "GameMode::useItem", self.getLogger());
    installed |= installUseItemHook(
        survivalModeUseItemAddress,
        reinterpret_cast<void*>(&survivalModeUseItemDetour),
        reinterpret_cast<void**>(&survivalModeUseItemOriginal),
        "SurvivalMode::useItem", self.getLogger());

    self.getLogger().info("Fast Exp diagnostic enabled; item dump: {}", diagnosticFile.string());
    return installed;
}

bool FastExpMod::disable() {
    if (gameModeUseItemAddress && gameModeUseItemOriginal) {
        pl::memory::unhook(reinterpret_cast<void*>(gameModeUseItemAddress),
                           reinterpret_cast<void*>(&gameModeUseItemDetour));
    }
    if (survivalModeUseItemAddress && survivalModeUseItemOriginal) {
        pl::memory::unhook(reinterpret_cast<void*>(survivalModeUseItemAddress),
                           reinterpret_cast<void*>(&survivalModeUseItemDetour));
    }
    gameModeUseItemOriginal = nullptr;
    survivalModeUseItemOriginal = nullptr;
    gameModeUseItemAddress = 0;
    survivalModeUseItemAddress = 0;
    return true;
}

bool FastExpMod::unload() {
    return disable();
}

}
