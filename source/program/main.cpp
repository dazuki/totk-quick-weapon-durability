// SPDX-License-Identifier: GPL-2.0-only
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

struct MaxLife {
    const char* name;
    uint32_t life;
};
constexpr MaxLife max_life[] = {
#include "max_life.inc"
};

int Compare(const char* a, const char* b) {
    while (*a && *a == *b) ++a, ++b;
    return int(static_cast<unsigned char>(*a)) - int(static_cast<unsigned char>(*b));
}

// Base durability from the game's GameActorInfo table; 0 for an actor it does not list.
uint32_t BaseMaxLife(const char* actor) {
    size_t lo = 0, hi = sizeof(max_life) / sizeof(max_life[0]);
    while (lo < hi) {
        const size_t mid = (lo + hi) / 2;
        const int c = Compare(actor, max_life[mid].name);
        if (!c) return max_life[mid].life;
        if (c < 0) hi = mid; else lo = mid + 1;
    }
    return 0;
}

template<class T> const T& Field(const void* p, ptrdiff_t offset) {
    return *reinterpret_cast<const T*>(static_cast<const char*>(p) + offset);
}
template<class Fn> Fn Game(uintptr_t offset) { return reinterpret_cast<Fn>(game_base + offset); }
void Log(const char* message) { svcOutputDebugString(message, std::strlen(message)); }

// Diagnostics while the fuse maximum is unknown: one log line per fused item whose fields changed,
// to learn whether RecordExtraLife holds what the fuse gave.
void AppendText(char*& out, const char* end, const char* text) {
    while (*text && out < end) *out++ = *text++;
}
void AppendInt(char*& out, const char* end, int64_t value) {
    if (value < 0) { AppendText(out, end, "-"); value = -value; }
    char digits[20];
    int count = 0;
    do { digits[count++] = char('0' + value % 10); value /= 10; } while (value);
    while (count && out < end) *out++ = digits[--count];
}
void LogFused(const char* actor, uint32_t base_max, const quick_durability::Readings& r) {
    static quick_durability::Readings last;
    static char last_actor[48];
    if (r.extra <= 0) return;
    size_t n = 0;
    while (n + 1 < sizeof(last_actor) && actor[n]) ++n;
    if (!std::memcmp(&last, &r, sizeof(r)) && !std::memcmp(last_actor, actor, n) && !last_actor[n]) return;
    last = r;
    std::memcpy(last_actor, actor, n);
    last_actor[n] = 0;
    char line[200];
    char* out = line;
    const char* end = line + sizeof(line) - 2;
    AppendText(out, end, "[QuickWeaponDurability] fused ");
    AppendText(out, end, actor);
    AppendText(out, end, " max ");
    AppendInt(out, end, base_max);
    AppendText(out, end, " life ");
    AppendInt(out, end, r.life);
    AppendText(out, end, " extra ");
    AppendInt(out, end, r.extra);
    AppendText(out, end, " record ");
    AppendInt(out, end, r.record_extra);
    AppendText(out, end, " effect ");
    AppendInt(out, end, r.effect_type);
    AppendText(out, end, " ");
    AppendInt(out, end, r.effect_value);
    *out++ = '\n';
    *out = 0;
    Log(line);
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
    quick_durability::Readings readings;
    if (!quick_durability::BuildLabel(mode, category, actor, base_max, read, read_effect, label, readings))
        return Game<SetName>(SetMessage)(layout, pane, original, update, options);
    LogFused(actor, base_max, readings);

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
                                    GetStructEnum, GetSubStruct};
    constexpr uint32_t instructions[] = {0x97a9ee5e, 0xd10343ff, 0x9101c3fd,
                                         0x910023e1, 0xd10083a1, 0xa9bd7bfd, 0xd10103ff,
                                         0xd10103ff, 0x340007e3};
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
