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
#include <string_view>

namespace fast_exp {
namespace {
using UseItemFn = std::uint64_t (*)(void*, void*, std::uint32_t);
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

// Android ARM64 may use the top byte for a memory tag (TBI/MTE).
// Validate the address with the tag removed, but keep the original tagged
// pointer for the actual read so that a valid MTE tag is preserved.
bool plausibleTaggedPointer(std::uintptr_t tagged) {
    const std::uintptr_t address = tagged & 0x00FFFFFFFFFFFFFFULL;
    return address >= 0x10000 &&
           address <= 0x0000FFFFFFFFFFFFULL &&
           (address % alignof(void*) == 0);
}

void dumpBytes(std::ostream& out, const volatile std::uint8_t* p, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i)
        out << std::setw(2) << std::setfill('0') << std::hex
            << static_cast<unsigned>(p[i]);
}

void writeItemSnapshot(const char* hookName, void* item, std::uint32_t mode) {
    const unsigned index = loggedCalls.fetch_add(1, std::memory_order_relaxed);
    if (index >= 100 || !item) return;

    const auto* stack = reinterpret_cast<const volatile std::uint8_t*>(item);
    // ItemStackBase::mItem is a shared-counter pointer at +0x08.
    // The actual Item* is the first pointer stored inside that counter.
    const auto counterRaw = reinterpret_cast<std::uintptr_t>(
        *reinterpret_cast<void* const volatile*>(
            reinterpret_cast<const volatile std::uint8_t*>(item) + 0x08));
    std::uintptr_t itemObjectRaw = 0;
    if (plausibleTaggedPointer(counterRaw)) {
        itemObjectRaw = reinterpret_cast<std::uintptr_t>(
            *reinterpret_cast<void* const volatile*>(counterRaw));
    }

    std::lock_guard<std::mutex> lock(fileMutex);
    std::ofstream out(diagnosticFile, std::ios::app);
    if (!out) return;

    out << "call=" << std::dec << index << " hook=" << hookName
        << " stack=0x" << std::hex << reinterpret_cast<std::uintptr_t>(item)
        << " mode=0x" << mode << " stack_bytes=";
    dumpBytes(out, stack, 64);

    out << " shared_counter=0x" << counterRaw << " counter_bytes=";
    if (plausibleTaggedPointer(counterRaw)) {
        const auto* counter = reinterpret_cast<const volatile std::uint8_t*>(counterRaw);
        dumpBytes(out, counter, 16);
    } else {
        out << "INVALID_OR_NULL";
    }
    out << " item_object=0x" << itemObjectRaw << " item_bytes=";
    std::uintptr_t vtableRaw = 0;
    if (plausibleTaggedPointer(itemObjectRaw)) {
        // The item pointer is read from SharedCounterPointer (+0x00).
        // Keep its original ARM64 top-byte tag for the memory access.
        const auto* object = reinterpret_cast<const volatile std::uint8_t*>(itemObjectRaw);
        dumpBytes(out, object, 128);
        vtableRaw = reinterpret_cast<std::uintptr_t>(
            *reinterpret_cast<void* const volatile*>(object));
    } else {
        out << "INVALID_OR_NULL";
    }

    // Read-only vtable snapshot around Item's cooldown virtuals. No entries
    // are called or modified in this diagnostic build.
    out << " vtable=0x" << vtableRaw;
    if (plausibleTaggedPointer(vtableRaw)) {
        const auto* vtable = reinterpret_cast<const volatile std::uintptr_t*>(vtableRaw);
        for (std::size_t offset = 0x330; offset <= 0x370; offset += sizeof(void*)) {
            out << " vt[0x" << offset << "]=0x" << std::hex
                << vtable[offset / sizeof(void*)];
        }
    } else {
        out << " vtable_entries=INVALID_OR_NULL";
    }
    out << '\n';
    out.flush();
}

std::uint64_t gameModeUseItemDetour(void* gameMode, void* item, std::uint32_t mode) {
    writeItemSnapshot("GameMode::useItem", item, mode);
    return gameModeUseItemOriginal ? gameModeUseItemOriginal(gameMode, item, mode) : 0;
}
std::uint64_t survivalModeUseItemDetour(void* gameMode, void* item, std::uint32_t mode) {
    writeItemSnapshot("SurvivalMode::useItem", item, mode);
    return survivalModeUseItemOriginal ? survivalModeUseItemOriginal(gameMode, item, mode) : 0;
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
    self.getLogger().info("Fast Exp item-object diagnostic build loaded.");
    return true;
}
bool FastExpMod::enable() {
    std::error_code ec;
    std::filesystem::create_directories(self.getDataDir(), ec);
    diagnosticFile = self.getDataDir() / "fast_exp_item_dump.txt";
    {
        std::lock_guard<std::mutex> lock(fileMutex);
        std::ofstream out(diagnosticFile, std::ios::trunc);
        if (out) out << "Fast Exp ItemStack and Item vtable diagnostic; read-only slots 0x330..0x370; first 100 calls\n";
    }
    loggedCalls.store(0, std::memory_order_relaxed);

    gameModeUseItemAddress = pl::memory::resolveSignature(kGameModeUseItemPattern, "libminecraftpe.so");
    survivalModeUseItemAddress = pl::memory::resolveSignature(kSurvivalModeUseItemPattern, "libminecraftpe.so");

    bool installed = false;
    installed |= installUseItemHook(gameModeUseItemAddress,
        reinterpret_cast<void*>(&gameModeUseItemDetour),
        reinterpret_cast<void**>(&gameModeUseItemOriginal), "GameMode::useItem", self.getLogger());
    installed |= installUseItemHook(survivalModeUseItemAddress,
        reinterpret_cast<void*>(&survivalModeUseItemDetour),
        reinterpret_cast<void**>(&survivalModeUseItemOriginal), "SurvivalMode::useItem", self.getLogger());

    self.getLogger().info("Fast Exp ItemStack shared-counter dereference diagnostic enabled; dump: {}", diagnosticFile.string());
    return installed;
}
bool FastExpMod::disable() {
    if (gameModeUseItemAddress && gameModeUseItemOriginal)
        pl::memory::unhook(reinterpret_cast<void*>(gameModeUseItemAddress), reinterpret_cast<void*>(&gameModeUseItemDetour));
    if (survivalModeUseItemAddress && survivalModeUseItemOriginal)
        pl::memory::unhook(reinterpret_cast<void*>(survivalModeUseItemAddress), reinterpret_cast<void*>(&survivalModeUseItemDetour));
    gameModeUseItemOriginal = nullptr;
    survivalModeUseItemOriginal = nullptr;
    gameModeUseItemAddress = 0;
    survivalModeUseItemAddress = 0;
    return true;
}
bool FastExpMod::unload() { return disable(); }
}
