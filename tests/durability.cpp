// SPDX-License-Identifier: GPL-2.0-only
// Modified 2026-11-29 by dazuki: tests for the 1.4.3 label format.
#include "durability.hpp"
#include <cassert>
#include <string>
#include <cstdio>
using namespace quick_durability;

namespace {
const std::u16string Red = std::u16string(u"\x0e\x00\x03\x02", 4) + char16_t(0);
const std::u16string Reset = std::u16string(u"\x0e\x00\x03\x02\xffff", 5);
const std::u16string Green = std::u16string(u"\x0e\x00\x03\x02\x01", 5);
std::u16string Text(const Label& l) { return std::u16string(l.text, l.length); }
std::u16string Fmt(Readings r, uint32_t max, bool energy = false) {
    Label l;
    assert(Format(r, max, energy, l));
    assert(l.text[l.length] == 0);
    return Text(l);
}
auto no_effect = [](Readings&) {};
}

int main() {
    // Low at a quarter of the maximum, never below 2 (game's message: Wooden Stick 3/12, Tree Branch 2/4).
    assert(Fmt({12, 0, -1, 0, 0}, 12) == u"12/12");
    assert(Fmt({4, 0, -1, 0, 0}, 12) == u"4/12");
    assert(Fmt({3, 0, -1, 0, 0}, 12) == Red + u"3" + Reset + u"/12");
    assert(Fmt({3, 0, -1, 0, 0}, 4) == u"3/4");
    assert(Fmt({2, 0, -1, 0, 0}, 4) == Red + u"2" + Reset + u"/4");
    assert(Fmt({0, 0, -1, 0, 0}, 20) == Red + u"0" + Reset + u"/20");
    assert(Fmt({6, 0, -1, 0, 0}, 20) == u"6/20");
    assert(Fmt({5, 0, -1, 0, 0}, 20) == Red + u"5" + Reset + u"/20");

    // Master Sword: low energy at half (seen at 3/6), no minimum.
    assert(Fmt({4, 0, -1, 0, 0}, 6, true) == u"4/6");
    assert(Fmt({3, 0, -1, 0, 0}, 6, true) == Red + u"3" + Reset + u"/6");
    assert(IsMasterSword("Weapon_Sword_070") && IsMasterSword("Weapon_Sword_070_Broken"));
    assert(!IsMasterSword("Weapon_Sword_07") && !IsMasterSword("Weapon_Sword_0701") && !IsMasterSword("Weapon_Sword_001"));

    // Fused: the bonus left follows the weapon's own durability and counts towards the low check.
    assert(Fmt({10, 10, -1, 0, 0}, 10) == u"10/10 " + Green + u"+10" + Reset);
    assert(Fmt({10, 8, -1, 0, 0}, 10) == u"10/10 " + Green + u"+8" + Reset);
    assert(Fmt({1, 1, -1, 0, 0}, 12) == Red + u"1" + Reset + u"/12 " + Green + u"+1" + Reset);
    assert(Fmt({2, 2, -1, 0, 0}, 12) == u"2/12 " + Green + u"+2" + Reset);

    // Durability Up raises the maximum; other modifiers do not.
    assert(Fmt({30, 0, -1, DurabilityUp, 10}, 20) == u"30/30");
    assert(Fmt({30, 0, -1, DurabilityUpPlus, 15}, 20) == u"30/35");
    assert(Fmt({20, 0, -1, 0xa9384c6c /* AttackUp */, 10}, 20) == u"20/20");

    // Life above the known maximum (a mod, a table gap) widens the maximum instead of showing 30/20.
    assert(Fmt({30, 0, -1, 0, 0}, 20) == u"30/30");
    // Unknown actor: the numbers alone, never coloured.
    assert(Fmt({1, 0, -1, 0, 0}, 0) == u"1");
    assert(Fmt({2147483647, 2147483647, -1, 0, 0}, 0) == u"2147483647 " + Green + u"+2147483647" + Reset);

    // Negative fields keep the game's caption.
    Label l;
    assert(!Format({-1, 0, -1, 0, 0}, 20, false, l));
    assert(!Format({5, -1, -1, 0, 0}, 20, false, l));

    // Bows read Life only; weapons and shields also ExtraLife and RecordExtraLife.
    int reads = 0;
    auto bow = [&](uint32_t hash, int32_t& value) {
        ++reads;
        if (hash != LifeHash) return false;
        value = 43;
        return true;
    };
    assert(BuildLabel(0, 1, "Weapon_Bow_001", 22, bow, no_effect, l) && Text(l) == u"43/43" && reads == 1);
    auto sword = [&](uint32_t hash, int32_t& value) {
        ++reads;
        value = hash == LifeHash ? 17 : 8;
        return hash != RecordExtraLifeHash;
    };
    reads = 0;
    assert(BuildLabel(0, 0, "Weapon_Sword_001", 20, sword, no_effect, l) && Text(l) == u"17/20 " + Green + u"+8" + Reset && reads == 3);
    auto effect = [](Readings& r) { r.effect_type = DurabilityUp; r.effect_value = 5; };
    assert(BuildLabel(0, 3, "Weapon_Shield_001", 12, sword, effect, l) && Text(l) == u"17/17 " + Green + u"+8" + Reset);
    assert(BuildLabel(0, 0, "Weapon_Sword_070_Broken", 6, sword, no_effect, l) && Text(l) == u"17/17 " + Green + u"+8" + Reset);

    // Non-equipment lists and unequip slots keep their native captions.
    reads = 0;
    for (unsigned category : {2u, 4u, 5u, 6u})
        assert(!BuildLabel(0, category, "Item", 20, sword, no_effect, l));
    for (unsigned category : {0u, 1u, 3u}) {
        assert(!BuildLabel(1, category, "Item", 20, sword, no_effect, l));
        assert(!BuildLabel(0, category, "", 20, sword, no_effect, l));
        assert(!BuildLabel(0, category, nullptr, 20, sword, no_effect, l));
    }
    assert(reads == 0);
    auto unavailable = [](uint32_t, int32_t&) { return false; };
    assert(!BuildLabel(0, 0, "Weapon_Sword_001", 20, unavailable, no_effect, l));
    std::puts("PASS: low thresholds, Master Sword energy, fuse bonus, modifiers, bows, excluded lists, boundaries");
}
