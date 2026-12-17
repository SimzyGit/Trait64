#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# Écrit tests/chessbase/essai.cbv : la base classique essai.* mise en archive comme le fait
# ChessBase, d'après docs/cbv-reference.md de cbvault (MIT). Les quatre modes de bloc y
# sont, mêlés dans un même fichier, avec des renvois LZ qui franchissent les blocs et se
# chevauchent. Usage : python3 makecbv.py DOSSIER
import heapq, os, struct, sys

def lz(data, start, end):
    """Les octets data[start:end] en jetons LZ ; les renvois peuvent remonter avant start."""
    out, tokens, i = bytearray(), [], start
    while i < end:
        run = 1
        while i + run < end and data[i + run] == data[i] and run < 4098:
            run += 1
        best, where = 0, 0
        for back in range(3, min(4098, i) + 1):
            n = 0
            while i + n < end and n < 271 and data[i + n] == data[i - back + n]:
                n += 1
            if n > best:
                best, where = n, back
        if run >= 3 and run >= best:
            if run <= 18:
                tokens.append((1, bytes([run - 3, data[i]])))
            else:
                n = run - 0x13
                tokens.append((1, bytes([0x10 | n & 15, n >> 4, data[i]])))
            i += run
        elif best >= 3:
            off = where - 3
            if best <= 15:
                tokens.append((1, bytes([best << 4 | off & 15, off >> 4])))
            else:
                tokens.append((1, bytes([0x20 | off & 15, off >> 4, best - 16])))
            i += best
        else:
            tokens.append((0, bytes([data[i]])))
            i += 1
    for g in range(0, len(tokens), 16):
        group = tokens[g:g + 16]
        control = sum(bit << (15 - k) for k, (bit, _) in enumerate(group))
        out += struct.pack("<H", control) + b"".join(t for _, t in group)
    return bytes(out)

def huffman(data):
    weight = {}
    for b in data:
        weight[b] = weight.get(b, 0) + 1
    if len(weight) < 2:
        return None
    heap = [(w, [s]) for s, w in sorted(weight.items())]
    heapq.heapify(heap)
    length = dict.fromkeys(weight, 0)
    while len(heap) > 1:
        w1, a = heapq.heappop(heap)
        w2, b = heapq.heappop(heap)
        for s in a + b:
            length[s] += 1
        heapq.heappush(heap, (w1 + w2, a + b))
    if max(length.values()) > 15:
        return None
    code, prev, paths = 0, 0, {}
    for s in sorted(weight, key=lambda s: (length[s], s)):
        code <<= length[s] - prev
        paths[s], prev = code, length[s]
        code += 1
    bits = [(len(data), 16)]
    for s in range(256):
        bits += [(length[s], 4), (paths[s], length[s])] if s in weight else [(0, 4)]
    bits += [(paths[b], length[b]) for b in data]
    acc, n = 0, 0
    for value, width in bits:
        acc, n = acc << width | value, n + width
    n8 = (n + 7) // 8 * 8
    return (acc << (n8 - n)).to_bytes(n8 // 8, "big")

def block(mode, body):
    return struct.pack("<HH", len(body) + 1, 0xA5A5) + bytes([mode]) + body

def stream(data, modes, chunk=96):
    out, at, k = bytearray(), 0, 0
    while at < len(data):
        end = min(at + chunk, len(data))
        mode = modes[k % len(modes)]
        k += 1
        piece = data[at:end]
        if mode == 1:
            body = lz(data, at, end)
        elif mode == 2:
            body = huffman(piece)
        elif mode == 3:
            body = huffman(lz(data, at, end))
        if mode == 0 or body is None:
            mode, body = 0, piece
        out += block(mode, body)
        at = end
    return bytes(out)

def main(folder):
    plan = {".cbh": [3], ".cbg": [1, 0, 3, 2], ".cba": [2, 3], ".cbp": [1], ".cbt": [3, 0], ".cbc": [0], ".cbs": [2]}
    members = []
    for suffix, modes in plan.items():
        with open(os.path.join(folder, "essai" + suffix), "rb") as f:
            data = f.read()
        members.append(("essai" + suffix, data, stream(data, modes)))
    html = b"<html>une page jointe</html>" * 3
    members.append(("essai.cbh\\notes.html", html, stream(html, [1])))
    head = struct.pack("<2sHB3s", b"\x08\x00", len(members), 173, b"\x00\x03\x00")
    offset = len(head) + 173 * len(members)
    table, pool = bytearray(), bytearray()
    for name, data, packed in members:
        field = name.encode() + b"\0"
        field += data[:128 - len(field)]
        table += field.ljust(128, b"\0")
        table += struct.pack("<III", offset, len(packed), len(data)) + bytes([1, 0, 0, 0x34, 1, 0, 0, 0, 0])
        table += struct.pack("<IIQQ", offset, 0, len(packed), len(data))
        pool += packed
        offset += len(packed)
    with open(os.path.join(folder, "essai.cbv"), "wb") as f:
        f.write(head + table + pool)

main(sys.argv[1])
