# Quick Weapon Durability (TotK 1.4.3, TotK Recomp PC)

Shows weapon, bow and shield durability instead of their names in the quick menu, as `left/max`. Inventory names
are unchanged.

- `left` turns red when the game would call the item badly damaged: a quarter of the max, but never below 2. The
  Master Sword turns red at half, when it warns of low energy.
- A fused item shows its fuse bonus after it in the game's effect colour, for example `10/10 +8`. The game spends
  the bonus first and does not store how much the fuse gave, so the bonus has no max.
- Durability Up and Durability Up+ raise the max by the modifier's amount.
- The max comes from the game's GameActorInfo table. An item it does not list shows the numbers left only.

For TotK **1.4.3** on [TotK Recomp](https://github.com/valentderah/totk-pc-recomp) **0.5.0 or later** (the first
release that runs exlaunch `subsdk` plugins). Uses the `subsdk6` slot. Not tested on a Switch or an emulator.

This branch (`totk-1.4.3`) is a port of [Quick Weapon Durability](https://github.com/yun-wulian/totk-quick-weapon-durability)
by **yun-wulian** for TotK 1.2.1. The exlaunch framework comes from MaxLastBreath's
[TOTK-DFPS](https://github.com/MaxLastBreath/TOTK-DFPS) (see `THIRD_PARTY_NOTICES.txt`). License: GPL-2.0 (`LICENSE`).

## Build

Needs Zig **0.14.1** (newer Zig's libc++ rejects the framework), Python 3.12+ with `lz4` and `pyelftools`, and
Python 3.14 for the table generator (`compression.zstd`).

1. Generate the max durability table from your own game files (the TotK Recomp setup's `romfs` folder, holding
   `romfs.bin` and `index.json`). The table is game data, so it is not in this repository:

   ```
   python3.14 tools/gen_max_life.py <romfs folder>
   ```

2. Build and check against your game's ExeFS (`main.nso`, `sdk.nso` and `rtld.nso`; TotK Recomp's `exefs` files
   under those names):

   ```
   python tools/build.py --zig <zig 0.14.1>
   python tools/verify.py --game-exefs <exefs folder>
   ```

The plugin lands in `dist/Quick Weapon Durability/exefs/subsdk6`.

## Changes from the 1.2.1 release

- 1.4.3 addresses: the quick menu's name call, `setMessageString`, the GameData int getter and the GameDataMgr
  global; the selected item's handle moved from `sp` to `sp+8`.
- `left/max` with the max from GameActorInfo plus Durability Up; the fuse bonus shown apart; colour tags for low
  durability and the bonus.
- Also reads the enum getter and the struct handle getter (for the modifier), checked at start like the rest.
