// SPDX-License-Identifier: GPL-2.0-only
#include "durability.hpp"
#include <cassert>
#include <string>
#include <cstdio>
using namespace quick_durability;

namespace {
const std::u16string Red = std::u16string(u"\x0e\x00\x03\x02", 4) + char16_t(0);
const std::u16string Reset = std::u16string(u"\x0e\x00\x03\x02\xffff", 5);
std::u16string Text(const Label& l) { return std::u16string(l.text, l.length); }
std::u16string Fmt(Readings r, uint32_t max) {
    Label l;
    assert(Format(r, max, l));
    assert(l.text[l.length] == 0);
    return Text(l);
}
auto no_effect = [](Readings&) {};
}

int main() {
    // Unfused, full and worn; low at 25 % of the maximum, the number alone in red.
    assert(Fmt({20, 0, -1, 0, 0}, 20) == u"20/20");
    assert(Fmt({6, 0, -1, 0, 0}, 20) == u"6/20");
    assert(Fmt({5, 0, -1, 0, 0}, 20) == Red + u"5" + Reset + u"/20");
    assert(Fmt({0, 0, -1, 0, 0}, 20) == Red + u"0" + Reset + u"/20");

    // Fused: the recorded bonus extends the maximum; without a record what is left bounds it.
    assert(Fmt({20, 25, 25, 0, 0}, 20) == u"45/45");
    assert(Fmt({20, 24, 25, 0, 0}, 20) == u"44/45");
    assert(Fmt({19, 0, 25, 0, 0}, 20) == u"19/20");
    assert(Fmt({20, 10, -1, 0, 0}, 20) == u"30/30");

    // Durability Up raises the maximum; other modifiers do not.
    assert(Fmt({30, 0, -1, DurabilityUp, 10}, 20) == u"30/30");
    assert(Fmt({30, 0, -1, DurabilityUpPlus, 15}, 20) == u"30/35");
    assert(Fmt({20, 0, -1, 0xa9384c6c /* AttackUp */, 10}, 20) == u"20/20");

    // Life above the known maximum (a mod, a table gap) widens the maximum instead of showing 30/20.
    assert(Fmt({30, 0, -1, 0, 0}, 20) == u"30/30");
    // Unknown actor: the number alone, never coloured.
    assert(Fmt({3, 0, -1, 0, 0}, 0) == u"3");
    assert(Fmt({2147483647, 2147483647, 2147483647, 0, 0}, 0) == u"4294967294");

    // Negative fields keep the game's caption.
    Label l;
    assert(!Format({-1, 0, -1, 0, 0}, 20, l));
    assert(!Format({5, -1, -1, 0, 0}, 20, l));

    // Bows read Life only; weapons and shields also ExtraLife and RecordExtraLife.
    int reads = 0;
    auto bow = [&](uint32_t hash, int32_t& out) {
        ++reads;
        if (hash != LifeHash) return false;
        out = 43;
        return true;
    };
    assert(BuildLabel(0, 1, "Weapon_Bow_001", 22, bow, no_effect, l) && Text(l) == u"43/43" && reads == 1);
    auto sword = [&](uint32_t hash, int32_t& out) {
        ++reads;
        out = hash == LifeHash ? 17 : hash == ExtraLifeHash ? 8 : 8;
        return hash != RecordExtraLifeHash;
    };
    reads = 0;
    assert(BuildLabel(0, 0, "Weapon_Sword_001", 20, sword, no_effect, l) && Text(l) == u"25/28" && reads == 3);
    auto effect = [](Readings& r) { r.effect_type = DurabilityUp; r.effect_value = 5; };
    assert(BuildLabel(0, 3, "Weapon_Shield_001", 12, sword, effect, l) && Text(l) == u"25/25");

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
    std::puts("PASS: current/max, low colour, fuse, modifiers, bows, excluded lists, boundaries");
}
