#!/usr/bin/env python3
"""check_data.py -- verify a copied game data folder before booting the game.

The engine reads its assets from <name>.pak through the index in
<name>.header: the header's first uint32 is the entry count, and the pak is a
plain ZIP with exactly that many entries (the CRC-32s are checked when an
entry is read, so a truncated or half-copied pak fails mid-game). This does
both here, on the PC, where the answer is cheap:

  python3 tools/check_data.py [the data folder]

Default: gameloft/games/GloftBPHP/data. Exit 0 when the folder is usable.
"""
import os
import struct
import sys
import zipfile

REQUIRED = ["Constants.bin", "Res.array", "2d.header", "2d.pak", "3d.header", "3d.pak"]


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else "gameloft/games/GloftBPHP/data"
    if not os.path.isdir(root):
        sys.exit(f"{root}: not a directory")

    bad = 0
    for name in REQUIRED:
        p = os.path.join(root, name)
        size = os.path.getsize(p) if os.path.exists(p) else -1
        print(f"  {name:16} {'MISSING' if size < 0 else f'{size:>12} bytes'}")
        if size <= 0:
            bad += 1

    for stem in ("2d", "3d", "texts", "structs", "automat"):
        hp = os.path.join(root, f"{stem}.header")
        pp = os.path.join(root, f"{stem}.pak")
        if not (os.path.exists(hp) and os.path.exists(pp)):
            continue
        with open(hp, "rb") as f:
            head = f.read(8)
        count, = struct.unpack_from("<I", head, 0)
        try:
            with zipfile.ZipFile(pp) as z:
                names = z.namelist()
                if len(names) != count:
                    print(f"  {stem}: header says {count} entries, pak has {len(names)} -- MISMATCH")
                    bad += 1
                    continue
                broken = z.testzip()
                if broken is not None:
                    print(f"  {stem}: {broken} fails its CRC -- the copy is damaged")
                    bad += 1
                    continue
                print(f"  {stem}: {count} entries, CRC ok")
        except zipfile.BadZipFile as e:
            print(f"  {stem}.pak is not a readable zip: {e}")
            bad += 1

    if bad:
        sys.exit(f"{bad} problem(s) in {root}")
    print(f"{root}: ok")


if __name__ == "__main__":
    main()
