# SPDX-License-Identifier: AGPL-3.0-or-later
"""Écrit à côté d'un paquet la liste de ses blocs : Trait64 reprend de l'ancienne version ceux
qu'elle a déjà, et ne télécharge que les autres. Format lu par libs/updates/delta.cpp."""
import hashlib
from pathlib import Path
import struct
import sys
import zlib

BLOCK = 8192


def blocks(path, block=BLOCK):
    data = Path(path).read_bytes()
    out = [b"T64BLOC1", struct.pack(">qi", len(data), block)]
    for at in range(0, len(data), block):
        part = data[at:at + block]
        out.append(struct.pack(">I", zlib.adler32(part)) + hashlib.sha256(part).digest()[:16])
    return b"".join(out)


if __name__ == "__main__":
    for name in sys.argv[1:]:
        Path(name + ".blocks").write_bytes(blocks(name))
