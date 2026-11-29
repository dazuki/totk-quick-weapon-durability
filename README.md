# Quick Weapon Durability (TotK 1.4.3, TotK Recomp PC)

Shows how much durability your weapons, bows and shields have left, right in the quick menu, for example `14/20`.

- The number turns **red** when the item is badly damaged, at the same point the game warns you.
- Fused items show the fuse bonus in **green** after it, for example `10/10 +8`. The bonus is used up first.
- Weapons with Durability Up get the higher max.

Works on game version **1.4.3** with [TotK Recomp](https://github.com/valentderah/totk-pc-recomp) **0.5.0 or later**.

## Install

Extract the release zip into the `mods` folder next to the game and start it. The first start rebuilds the game
code (a few minutes). Delete the folder to uninstall.

## Credits

Port of [Quick Weapon Durability](https://github.com/yun-wulian/totk-quick-weapon-durability) by **yun-wulian**
(made for TotK 1.2.1), updated for 1.4.3 with max durability and colours by dazuki. Built on the exlaunch framework
from MaxLastBreath's [TOTK-DFPS](https://github.com/MaxLastBreath/TOTK-DFPS). License: GPL-2.0.

## Building it yourself

You need Zig 0.14.1 and Python. The max durability table comes from your own game files:

```
python3.14 tools/gen_max_life.py <TotK Recomp romfs folder>
python tools/build.py --zig <zig 0.14.1>
```

The mod ends up in `dist/Quick Weapon Durability/exefs/subsdk6`.
