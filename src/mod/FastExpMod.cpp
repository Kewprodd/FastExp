#include "mod/FastExpMod.hpp"

#include <pl/memory/Hook.hpp>
#include <pl/memory/Signature.hpp>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>

namespace fast_exp {
namespace {
// ItemStackBase::startCooldown(Player&, SharedTypes::ItemCooldownType) const
// ItemCooldownType has uint8_t underlying type in the Bedrock SDK.
using StartCooldownFn = void (*)(const void*, void*, std::uint8_t);
using GetRawNameIdFn = std::string (*)(const void*);

StartCooldownFn startCooldownOriginal = nullptr;
GetRawNameIdFn getRawNameId = nullptr;
std::uintptr_t startCooldownAddress = 0;
std::filesystem::path diagnosticFile;
std::mutex logMutex;
std::atomic<unsigned> logged{0};

// Verified against the supplied Minecraft 1.26.60.4 arm64-v8a libminecraftpe.so.
// ItemStackBase::startCooldown entry: file/RVA 0x1077088c, unique exact match.
constexpr std::string_view kStartCooldownPattern =
    "FD 7B BD A9 F5 0B 00 F9 F4 4F 02 A9 FD 03 00 91 "
    "08 04 40 F9 F4 03 00 AA E8 01 00 B4 00 01 40 F9 "
    "A0 01 00 B4 08 00 40 F9 F3 03 02 2A F5 03 01 AA "
    "08 A9 41 F9 00 01 3F D6 1F 1C 00 72 61 01 00 54";

// ItemStackBase::getRawNameId() -> std::string, unique match at 0x10775aac.
constexpr std::string_view kGetRawNameIdPattern =
    "? ? ? A9 ? ? ? A9 FD 03 00 91 F3 03 08 AA "
    "? ? ? F9 ? ? ? A9 ? ? ? F9 ? ? ? B4 ? ? ? F9";

void logLine(const std::string& line) {
    const unsigned n = logged.fetch_add(1, std::memory_order_relaxed);
    if (n >= 40 || diagnosticFile.empty()) return;
    std::lock_guard<std::mutex> lock(logMutex);
    std::ofstream out(diagnosticFile, std::ios::app);
    if (out) out << line << '\n';
}

bool isExperienceBottle(const void* stack, std::string& name) {
    if (!stack || !getRawNameId) return false;
    name = getRawNameId(stack);
    return name == "minecraft:experience_bottle" || name == "experience_bottle";
}

void startCooldownDetour(const void* stack, void* player, std::uint8_t type) {
    std::string name;
    if (isExperienceBottle(stack, name)) {
        logLine("SKIPPED cooldown for " + name + " type=" + std::to_string(type));
        return;
    }

    if (!name.empty())
        logLine("PASSED cooldown for " + name + " type=" + std::to_string(type));

    if (startCooldownOriginal)
        startCooldownOriginal(stack, player, type);
}
} // namespace

FastExpMod& FastExpMod::instance() {
    static FastExpMod mod;
    return mod;
}

FastExpMod::FastExpMod() : self(*ll::mod::NativeMod::current()) {}

bool FastExpMod::load() {
    self.getLogger().info("Fast Exp cooldown hook test loaded.");
    return true;
}

bool FastExpMod::enable() {
    std::error_code ec;
    std::filesystem::create_directories(self.getDataDir(), ec);
    diagnosticFile = self.getDataDir() / "fast_exp_cooldown_test.txt";
    {
        std::lock_guard<std::mutex> lock(logMutex);
        std::ofstream out(diagnosticFile, std::ios::trunc);
        if (out) out << "Fast Exp: XP bottle cooldown hook test\n";
    }
    logged.store(0, std::memory_order_relaxed);

    const auto nameAddress = pl::memory::resolveSignature(kGetRawNameIdPattern, "libminecraftpe.so");
    startCooldownAddress = pl::memory::resolveSignature(kStartCooldownPattern, "libminecraftpe.so");

    if (!nameAddress) {
        self.getLogger().error("Fast Exp: ItemStackBase::getRawNameId signature not found; hook not installed.");
        return false;
    }
    if (!startCooldownAddress) {
        self.getLogger().error("Fast Exp: ItemStackBase::startCooldown signature not found; hook not installed.");
        return false;
    }

    getRawNameId = reinterpret_cast<GetRawNameIdFn>(nameAddress);
    const int result = pl::memory::hook(
        reinterpret_cast<void*>(startCooldownAddress),
        reinterpret_cast<void*>(&startCooldownDetour),
        reinterpret_cast<void**>(&startCooldownOriginal));

    if (result != 0) {
        self.getLogger().error("Fast Exp: startCooldown hook failed (code {}).", result);
        startCooldownAddress = 0;
        startCooldownOriginal = nullptr;
        return false;
    }

    self.getLogger().info(
        "Fast Exp: XP bottle cooldown hook installed (startCooldown=0x{:x}, getRawNameId=0x{:x}).",
        startCooldownAddress, nameAddress);
    return true;
}

bool FastExpMod::disable() {
    if (startCooldownAddress && startCooldownOriginal) {
        pl::memory::unhook(
            reinterpret_cast<void*>(startCooldownAddress),
            reinterpret_cast<void*>(&startCooldownDetour));
    }
    startCooldownOriginal = nullptr;
    getRawNameId = nullptr;
    startCooldownAddress = 0;
    return true;
}

bool FastExpMod::unload() { return disable(); }
} // namespace fast_exp
