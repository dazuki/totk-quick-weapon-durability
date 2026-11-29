// SPDX-License-Identifier: GPL-2.0-only
// Modified 2026-11-29 by dazuki: ported to TotK 1.4.3; left/max (max from the game's GameActorInfo), low colour,
// fuse bonus and Durability Up.
// Exlaunch framework: MaxLastBreath/TOTK-DFPS, DFPS-1.1.0.
// Native ABI and callsite verified against TotK 1.4.3 main (277178B7...).
// Ported from the 1.2.1 release: same function shapes, 1.4.3 addresses.
#include "lib.hpp"
#include "durability.hpp"
#include <cstring>

namespace {
uintptr_t game_base;
constexpr uintptr_t NameCall = 0x02125db8;
constexpr uintptr_t SetMessage = 0x00ba1730;
constexpr uintptr_t GetStructInt = 0x0019f9d4;
constexpr uintptr_t GetStructEnum = 0x00735698;
constexpr uintptr_t GetSubStruct = 0x0016fac0;
// .bss global holding the GameDataMgr pointer (the GOT entry at 0x0395dff0 names it).
// In .bss, so no relocation has to be applied before the plugin reads it.
constexpr uintptr_t GameDataMgr = 0x03ad66b0;
constexpr uintptr_t BuildIdNote = 0x03568440;
// .bss global holding the RSDB table holder (also behind the GOT entry at 0x0395f900); its +8 is GameActorInfo,
// whose row lookup by name (0x00ae6e04) the game calls before reading a row's MaxLife at +0x78.
constexpr uintptr_t RsdbTables = 0x03a6f678;
constexpr ptrdiff_t GameActorInfoTable = 0x8;
constexpr uintptr_t GameActorInfoFind = 0x00ae6e04;
constexpr ptrdiff_t GameActorInfoMaxLife = 0x78;

struct MessageString {
    const char16_t* text;
    uint32_t length;
    uint32_t padding;
    uint64_t message_id;
};
static_assert(sizeof(MessageString) == 24);
static_assert(offsetof(MessageString, message_id) == 16);
using SetName = int(*)(void*, const char*, const MessageString*, uint32_t, void*);
using ReadInt = bool(*)(void*, int32_t*, const void*, uint32_t);
using ReadEnum = bool(*)(void*, uint32_t*, const void*, uint32_t);
// GameData struct handle, as the game zeroes it before GetSubStruct fills it.
struct DataHandle {
    uint64_t data;
    uint32_t index;
    uint8_t flag;
};
static_assert(sizeof(DataHandle) == 16);
using ReadStruct = bool(*)(void*, DataHandle*, const void*, uint32_t);

using FindRow = const void*(*)(const void*, const char* const*);

template<class T> const T& Field(const void* p, ptrdiff_t offset) {
    return *reinterpret_cast<const T*>(static_cast<const char*>(p) + offset);
}
template<class Fn> Fn Game(uintptr_t offset) { return reinterpret_cast<Fn>(game_base + offset); }
void Log(const char* message) { svcOutputDebugString(message, std::strlen(message)); }

// Base durability from the game's own GameActorInfo table (RSDB), as loaded at boot: a mod's table, with its new
// or changed equipment, is what this sees. 0 when the actor has no row or no durability.
uint32_t BaseMaxLife(const char* actor) {
    const auto holder = *reinterpret_cast<const char* const*>(game_base + RsdbTables);
    if (!holder) return 0;
    const auto table = *reinterpret_cast<const void* const*>(holder + GameActorInfoTable);
    if (!table) return 0;
    const auto row = Game<FindRow>(GameActorInfoFind)(table, &actor);
    if (!row) return 0;
    const auto life = *reinterpret_cast<const int32_t*>(static_cast<const char*>(row) + GameActorInfoMaxLife);
    return life > 0 ? uint32_t(life) : 0;
}

}

extern "C" void quick_durability_bridge();

extern "C" int quick_durability_set_name(void* layout, const char* pane,
        const MessageString* original, uint32_t update, void* options,
        const void* slide, const void* frame) {
    quick_durability::Label label;
    const auto mode = Field<uint32_t>(slide, 0x88);
    const auto category = Field<uint32_t>(slide, 0x8c);
    const char* actor = Field<const char*>(frame, -0x20);

    auto manager = *reinterpret_cast<void**>(game_base + GameDataMgr);
    // The native selector already resolved ordering, empty slots and the
    // Master Sword. Reuse its selected item handle at SP+8 (FP-0x68 on 1.4.3).
    // Do not derive a pouch index from the visible slot number.
    const auto handle = static_cast<const char*>(frame) - 0x68;
    auto read = [manager, handle](uint32_t hash, int32_t& value) {
        return manager && Game<ReadInt>(GetStructInt)(manager, &value, handle, hash);
    };
    auto read_effect = [manager, handle](quick_durability::Readings& r) {
        DataHandle effect{};
        if (!manager || !Game<ReadStruct>(GetSubStruct)(manager, &effect, handle, quick_durability::EffectHash))
            return;
        uint32_t type = 0;
        int32_t value = 0;
        if (Game<ReadEnum>(GetStructEnum)(manager, &type, &effect, quick_durability::EffectTypeHash) &&
            Game<ReadInt>(GetStructInt)(manager, &value, &effect, quick_durability::EffectValueHash)) {
            r.effect_type = type;
            r.effect_value = value;
        }
    };
    const uint32_t base_max = quick_durability::IsEquipmentEntry(mode, category, actor) ? BaseMaxLife(actor) : 0;
    if (!quick_durability::BuildLabel(mode, category, actor, base_max, read, read_effect, label))
        return Game<SetName>(SetMessage)(layout, pane, original, update, options);

    // LayoutEx synchronously copies text to the textbox. Both this buffer and
    // MessageString remain alive until that native call has returned.
    const MessageString replacement{label.text, label.length, 0, UINT64_MAX};
    return Game<SetName>(SetMessage)(layout, pane, &replacement, update, options);
}

extern "C" void exl_main(void*, void*) {
    game_base = exl::util::modules::GetTargetStart();
    constexpr unsigned char build_id[] = {
        0x27,0x71,0x78,0xb7,0xdb,0xa1,0xb6,0xd4,0x94,0x9a,
        0x84,0x77,0x8d,0x4a,0xbc,0x58,0xb3,0x1b,0x34,0xf5};
    if (exl::util::GetMainModuleInfo().m_Total.m_Size < GameDataMgr + sizeof(void*) ||
        std::memcmp(reinterpret_cast<void*>(game_base + BuildIdNote), build_id, sizeof(build_id))) {
        Log("[QuickWeaponDurability] Only TotK 1.4.3 is supported; disabled\n");
        return;
    }
    // Verify the patch and the frame/handle ABI we read, including other mods'
    // potential edits. The global naming and inventory functions stay intact.
    // Name call, frame setup (sub sp #0xd0; add x29, sp #0x70), the handle
    // (add x1, sp, #8) and actor (sub x1, x29, #0x20) outputs, both callees.
    constexpr uintptr_t offsets[] = {NameCall, 0x02125c3c, 0x02125c58,
                                    0x021261e0, 0x02126204, SetMessage, GetStructInt,
                                    GetStructEnum, GetSubStruct, GameActorInfoFind};
    constexpr uint32_t instructions[] = {0x97a9ee5e, 0xd10343ff, 0x9101c3fd,
                                         0x910023e1, 0xd10083a1, 0xa9bd7bfd, 0xd10103ff,
                                         0xd10103ff, 0x340007e3, 0xa9be7bfd};
    for (unsigned i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        if (*reinterpret_cast<const uint32_t*>(game_base + offsets[i]) != instructions[i]) {
            Log("[QuickWeaponDurability] Executable or callsite conflict; disabled\n");
            return;
        }
    }
    const auto displacement = reinterpret_cast<intptr_t>(&quick_durability_bridge)
                            - intptr_t(game_base + NameCall);
    if ((displacement & 3) || displacement < -(1LL << 27) || displacement >= (1LL << 27)) {
        Log("[QuickWeaponDurability] Module outside ARM64 BL range; disabled\n");
        return;
    }
    {
        exl::patch::CodePatcher patch(NameCall);
        patch.BranchLinkInst(reinterpret_cast<void*>(&quick_durability_bridge));
    }
    Log("[QuickWeaponDurability] 1.4.3 initialized; weapon, bow and shield captions enabled\n");
}

extern "C" NORETURN void exl_exception_entry() {
    EXL_ABORT(0xffff, "QuickWeaponDurability exception");
}
