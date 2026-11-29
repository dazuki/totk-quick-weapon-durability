# SPDX-License-Identifier: GPL-2.0-only
# Added 2026-11-29 by dazuki: main.npdm for Switch hardware.
"""Write the main.npdm that real Switch hardware needs to load this module.

Atmosphere replaces the game's main.npdm with this one. It is the game's own 1.4.3 main.npdm with the syscall
permissions widened in both ACI0 and ACID: the game's set lacks the process-memory calls (svcMapProcessMemory
and friends) exlaunch uses to make .text writable for its patch. The set matches the one other TotK exlaunch
mods ship. Emulators and TotK Recomp grant these calls anyway and need no npdm.
"""
from pathlib import Path
import argparse, hashlib, struct

GAME_NPDM_SHA256 = '7e0158af046ccaacc5c00ea6236520718213ad668d647925a49afadeda634457'  # TotK 1.4.3
# svcUnknown ids, absent from the set other TotK exlaunch mods ship.
UNKNOWN_SVCS = {0x38, 0x3b, 0x3e, 0x3f, 0x6e}
SVCS = [i for i in range(0x80) if i not in UNKNOWN_SVCS]


def align(n, a=0x10):
    return (n + a - 1) & -a


def is_svc_descriptor(d):
    # Kernel capability type is the count of trailing ones; syscall masks have four (low bits 01111).
    return d & 0x1f == 0x0f


def widen_kac(kac):
    words = [w for (w,) in struct.iter_unpack('<I', kac)]
    first = next(i for i, w in enumerate(words) if is_svc_descriptor(w))
    svc = []
    for index in range(SVCS[-1] // 24 + 1):
        mask = sum(1 << (s - index * 24) for s in SVCS if s // 24 == index)
        svc.append((index << 29) | (mask << 5) | 0x0f)
    rest = [w for w in words if not is_svc_descriptor(w)]
    return struct.pack(f'<{len(rest) + len(svc)}I', *rest[:first], *svc, *rest[first:])


def rebuild(section, table_offset):
    """Re-lay out an ACI0 or ACID section with a widened KAC; the tables follow the header 0x10-aligned."""
    fac_off, fac_size, sac_off, sac_size, kac_off, kac_size = struct.unpack_from('<6I', section, table_offset)
    header = bytearray(section[:fac_off])
    body = bytearray(section[fac_off:fac_off + fac_size])
    new_sac = align(fac_off + len(body))
    body += bytes(new_sac - fac_off - len(body)) + section[sac_off:sac_off + sac_size]
    new_kac = align(fac_off + len(body))
    kac = widen_kac(section[kac_off:kac_off + kac_size])
    body += bytes(new_kac - fac_off - len(body)) + kac
    struct.pack_into('<6I', header, table_offset, fac_off, fac_size, new_sac, sac_size, new_kac, len(kac))
    return header + body


def make(game):
    assert game[:4] == b'META'
    aci_off, aci_size, acid_off, acid_size = struct.unpack_from('<4I', game, 0x70)
    assert acid_off == 0x80 and acid_off + acid_size <= aci_off, 'unexpected section order'
    acid = rebuild(game[acid_off:acid_off + acid_size], 0x220)
    struct.pack_into('<I', acid, 0x204, len(acid) - 0x100)  # signed region size
    aci = rebuild(game[aci_off:aci_off + aci_size], 0x20)
    new_aci = align(acid_off + len(acid))
    out = bytearray(game[:acid_off]) + acid
    out += bytes(new_aci - len(out)) + aci
    struct.pack_into('<4I', out, 0x70, new_aci, len(aci), acid_off, len(acid))
    return bytes(out)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description="Write main.npdm for Switch hardware from the game's 1.4.3 main.npdm.")
    parser.add_argument('game_npdm', type=Path, help="main.npdm from your own TotK 1.4.3 ExeFS dump")
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    game = args.game_npdm.read_bytes()
    if hashlib.sha256(game).hexdigest() != GAME_NPDM_SHA256:
        raise SystemExit(f'{args.game_npdm} is not the TotK 1.4.3 main.npdm')
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(make(game))
    print(f'Built {args.output}')
