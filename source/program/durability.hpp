// SPDX-License-Identifier: GPL-2.0-only
// Modified 2026-11-29 by dazuki: left/max label, low and fuse-bonus colours, Durability Up.
#pragma once
#include <cstddef>
#include <cstdint>

namespace quick_durability {
// Field and enum hashes: murmur3 (seed 0) of the GameData names.
constexpr uint32_t LifeHash = 0x0355c603;            // Life
constexpr uint32_t ExtraLifeHash = 0x054dedbe;       // ExtraLife: fuse bonus left
constexpr uint32_t RecordExtraLifeHash = 0xee199c3a; // RecordExtraLife: fuse bonus at fuse time, -1 if none
constexpr uint32_t EffectHash = 0xecff4f2a;          // Effect {Type, Value}: the weapon's modifier
constexpr uint32_t EffectTypeHash = 0x746585e5;      // Type
constexpr uint32_t EffectValueHash = 0x446d8c20;     // Value
constexpr uint32_t DurabilityUp = 0xd5cad39b;
constexpr uint32_t DurabilityUpPlus = 0xb2c943ee;

// Matches the game's "badly damaged" message, seen at 3/12 (Wooden Stick) and 2/4 (Tree Branch):
// a quarter of the maximum, but never below 2. The Master Sword warns of low energy at half.
constexpr uint32_t LowDivisor = 4;
constexpr uint32_t LowMinimum = 2;
constexpr uint32_t EnergyDivisor = 2;
// Text colour tag (group 0, tag 3, one u16 parameter): 0 is the game's red highlight, 0xffff resets.
constexpr char16_t LowColor = 0;
// Index 1 highlights effects in item descriptions ("spin", "Instantly re-create"); light green in BotW's palette.
constexpr char16_t BonusColor = 1;

struct Label {
    char16_t text[64]{};
    uint32_t length{};
};

// What the pouch entry holds; a field the entry does not have stays at its default.
struct Readings {
    int32_t life = -1;
    int32_t extra = 0;
    int32_t record_extra = -1;
    uint32_t effect_type = 0;
    int32_t effect_value = 0;
};

// UIShortCutSlideListPartsScreen: melee weapons (0), bows (1), shields (3).
constexpr bool IsEquipmentEntry(uint32_t mode, uint32_t category, const char* actor) {
    return mode == 0 && (category == 0 || category == 1 || category == 3)
           && actor && actor[0];
}

inline void Append(Label& label, char16_t c) {
    if (label.length + 1 < sizeof(label.text) / sizeof(label.text[0])) label.text[label.length++] = c;
}

inline void AppendNumber(Label& label, uint64_t value) {
    char16_t digits[20];
    unsigned count = 0;
    do {
        digits[count++] = char16_t(u'0' + value % 10);
        value /= 10;
    } while (value);
    while (count) Append(label, digits[--count]);
}

inline void AppendColor(Label& label, char16_t color) {
    const char16_t tag[] = {0x0e, 0, 3, 2, color};
    for (char16_t c : tag) Append(label, c);
}

constexpr bool IsMasterSword(const char* actor) {
    const char name[] = "Weapon_Sword_070";
    for (size_t i = 0; i + 1 < sizeof(name); ++i)
        if (actor[i] != name[i]) return false;
    return actor[sizeof(name) - 1] == 0 || actor[sizeof(name) - 1] == '_';
}

// "<life>/<max>", plus " +<bonus>" while a fuse bonus is left (the game spends it first; how much the fuse
// gave is not stored, so the bonus is not folded into the maximum). <life> is red when low.
// base_max is the actor's MaxLife, 0 when unknown: then only the numbers left.
inline bool Format(const Readings& r, uint32_t base_max, bool energy, Label& label) {
    // Negative values are not a finite durability; retain the native caption.
    if (r.life < 0 || r.extra < 0) return false;
    uint64_t max = 0;
    if (base_max) {
        max = base_max;
        if ((r.effect_type == DurabilityUp || r.effect_type == DurabilityUpPlus) && r.effect_value > 0)
            max += uint64_t(r.effect_value);
        if (max < uint64_t(r.life)) max = uint64_t(r.life);
    }
    uint64_t low_at = energy ? max / EnergyDivisor : max / LowDivisor;
    if (!energy && low_at < LowMinimum) low_at = LowMinimum;
    const bool low = max && uint64_t(r.life) + uint64_t(r.extra) <= low_at;
    label.length = 0;
    if (low) AppendColor(label, LowColor);
    AppendNumber(label, uint64_t(r.life));
    if (low) AppendColor(label, 0xffff);
    if (max) {
        Append(label, u'/');
        AppendNumber(label, max);
    }
    if (r.extra > 0) {
        Append(label, u' ');
        AppendColor(label, BonusColor);
        Append(label, u'+');
        AppendNumber(label, uint64_t(r.extra));
        AppendColor(label, 0xffff);
    }
    label.text[label.length] = 0;
    return true;
}

// read(hash, int32_t&) reads an int of the entry, read_effect(Readings&) its modifier.
template<class ReadInt, class ReadEffect>
bool BuildLabel(uint32_t mode, uint32_t category, const char* actor, uint32_t base_max,
                ReadInt read, ReadEffect read_effect, Label& label) {
    if (!IsEquipmentEntry(mode, category, actor)) return false;
    Readings r;
    if (!read(LifeHash, r.life)) return false;
    // The bow pouch stores Life only. Weapons and shields also store ExtraLife.
    if (category != 1) {
        if (!read(ExtraLifeHash, r.extra)) return false;
        if (!read(RecordExtraLifeHash, r.record_extra)) r.record_extra = -1;
    }
    read_effect(r);
    return Format(r, base_max, IsMasterSword(actor), label);
}
}
