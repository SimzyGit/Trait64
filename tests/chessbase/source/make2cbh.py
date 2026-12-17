#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# Écrit la base 2CBH d'essai (tests/chessbase/essai2.*) d'après la spécification de cbvault
# (docs/format-spec.md, itshak/cbvault, MIT), sans rien partager avec le lecteur C++ :
# python-chess rejoue les coups, et la table des coups est vérifiée contre les bornes que
# cbvault publie dans ses tests. Usage : python3 make2cbh.py DOSSIER
import struct, sys, chess

K, Q, N, B, R, P = range(6)
NOTHING, EP = -1, 6
FIRST_CASTLE, FIRST_960, FIRST_PIECE = 0xB129, 0xB12D, 0xC02D

def table():
    t = [None]
    dirs = {K: [(-1,-1),(-1,0),(-1,1),(0,-1),(0,1),(1,-1),(1,0),(1,1)],
            Q: [(-1,-1),(1,-1),(1,1),(-1,1),(-1,0),(0,-1),(1,0),(0,1)],
            N: [(-2,-1),(-2,1),(2,-1),(2,1),(-1,-2),(-1,2),(1,-2),(1,2)],
            B: [(-1,-1),(1,-1),(1,1),(-1,1)], R: [(-1,0),(0,-1),(1,0),(0,1)]}
    for white in (True, False):
        for kind in (K, Q, N, B, R):
            for cb in range(64):
                f, r = divmod(cb, 8)
                for df, dr in dirs[kind]:
                    step = 1
                    while 0 <= f + df*step < 8 and 0 <= r + dr*step < 8:
                        for cap in (NOTHING, Q, N, B, R, P):
                            t.append((white, kind, r*8+f, (r+dr*step)*8+f+df*step, cap, None))
                        if kind in (K, N):
                            break
                        step += 1
    for white in (True, False):
        d, start, pre, ep = (1, 2, 7, 5) if white else (-1, 7, 2, 4)
        for f in range(8):
            for rank in range(2, 8):
                r = rank - 1
                src = r*8+f
                if rank == start:
                    t.append((white, P, src, (r+2*d)*8+f, NOTHING, None))
                if rank == pre:
                    t += [(white, P, src, (r+d)*8+f, NOTHING, p) for p in (Q, N, B, R)]
                else:
                    t.append((white, P, src, (r+d)*8+f, NOTHING, None))
                for nf in (f-1, f+1):
                    if not 0 <= nf < 8:
                        continue
                    to = (r+d)*8+nf
                    if rank == pre:
                        t += [(white, P, src, to, c, p) for c in (Q, N, B, R) for p in (Q, N, B, R)]
                    else:
                        t += [(white, P, src, to, c, None) for c in (Q, N, B, R, P)]
                        if rank == ep:
                            t.append((white, P, src, to, EP, None))
    assert len(t) == FIRST_CASTLE
    first = lambda w, k: next(i for i, e in enumerate(t) if e and e[0] == w and e[1] == k)
    assert [first(True, k) for k in (Q, N, B, R, P)] == [0x09D9, 0x2BF9, 0x33D9, 0x40F9, 0xABF1]
    assert [first(False, k) for k in (K, Q, N, B, R, P)] == [0x55F9, 0x5FD1, 0x81F1, 0x89D1, 0x96F1, 0xAE8D]
    return {e: i for i, e in enumerate(t) if e}

WORDS = table()
KIND = {chess.KING: K, chess.QUEEN: Q, chess.KNIGHT: N, chess.BISHOP: B, chess.ROOK: R, chess.PAWN: P}

def word(board, move, pos960=None):
    piece = board.piece_at(move.from_square)
    if board.is_castling(move):
        side = 1 if board.is_kingside_castling(move) else 0
        k = (0 if piece.color else 2) + side
        return (FIRST_960 + 4*pos960 + k) if pos960 is not None else FIRST_CASTLE + k
    target = board.piece_at(move.to_square)
    cap = EP if board.is_en_passant(move) else KIND[target.piece_type] if target else NOTHING
    promo = KIND[move.promotion] if move.promotion else None
    return WORDS[(piece.color, KIND[piece.piece_type], move.from_square, move.to_square, cap, promo)]

def line(board, ucis, pos960=None):
    out = []
    for uci in ucis.split():
        move = board.parse_uci(uci)
        out.append(word(board, move, pos960))
        board.push(move)
    return out

def piece_word(color, kind, square):
    cb = chess.square_file(square)*8 + chess.square_rank(square)
    if kind != P:
        return FIRST_PIECE + (0 if color else 320) + kind*64 + cb
    f, r = divmod(cb, 8)
    return FIRST_PIECE + 640 + (0 if color else 48) + f*6 + r - 1

def frame(tag, content, spare=0):
    a = len(content)
    m = a // 8
    if m == 0:
        csum = int.from_bytes(content.ljust(8, b"\0"), "little")
    else:
        csum = sum((sum(content[i*m:(i+1)*m]) & 0xFF) << (8*i) for i in range(8))
    return (bytes([0x88,0x77,0x66,0x55,0x44,0x33,0x22,0x11]) + struct.pack("<ii", a, spare) +
            struct.pack(">Q", csum) + struct.pack("<H", tag) + content + bytes(spare) +
            struct.pack("<q", a + spare + 34))

def words(ws):
    return b"".join(struct.pack("<H", w) for w in ws)

def text(before, s):
    b = s.encode()
    return struct.pack("<HHHi", 0x82 if before else 0x02, 0, 0, len(b)) + b

def cbsq(name):
    s = chess.parse_square(name)
    return chess.square_file(s)*8 + chess.square_rank(s) + 1

def annotations(blocks):
    out = b""
    for pos, items in blocks:
        out += struct.pack("<ii", pos, len(items)) + b"".join(items)
    return out + struct.pack("<i", 0x7FFFFFFF)

squares = lambda items: struct.pack("<Hi", 4, 2*len(items)) + bytes(x for c, s in items for x in (c, cbsq(s)))
arrows = lambda items: struct.pack("<Hi", 5, 3*len(items)) + bytes(x for c, a, b in items for x in (c, cbsq(a), cbsq(b)))
symbols = lambda move, pos=0, pre=0: struct.pack("<HBBB", 3, move, pos, pre)
unknown = struct.pack("<H", 0x99) + b"\x01\x02"  # type inconnu : la lecture s'arrête là

def main(folder):
    cbg, cba, records = bytearray(12), bytearray(12), []
    def record(moves, notes=None, kind=1, flags=0, white=-1, black=-1, event=-1, annotator=-1, result=2,
               round_=0, elo=(0, 0), eco=0, date=0):
        r = bytearray(192)
        r[0], r[2], r[3] = flags, kind, 1
        struct.pack_into("<qq", r, 8, moves, notes if notes is not None else 0)
        struct.pack_into("<8q", r, 0x18, white, black, event, annotator, -1, -1, -1, -1)
        r[0x58] = result
        struct.pack_into("<h", r, 0x5a, round_)
        struct.pack_into("<h", r, 0x60, elo[0]); struct.pack_into("<h", r, 0x70, elo[1])
        struct.pack_into("<H", r, 0x80, eco)
        struct.pack_into("<i", r, 0xbc, date)
        records.append(r)
    def add_moves(tag, ws):
        at = len(cbg); cbg.extend(frame(tag, words(ws))); return at
    def add_notes(content):
        at = len(cba); cba.extend(frame(0x2000, content, spare=6)); return at

    # 1. e4 e5 (1... c5 2. Nf3 (2. c3) d6) 2. Nf3 Nc6 3. Bb5 a6 4. O-O
    b = chess.Board()
    ws = [0xFFFC] + line(b, "e2e4 e7e5") + [0xFFFD] + line(b, "g1f3 b8c6 f1b5 a7a6 e1g1") + [0xFFFF]
    b = chess.Board(); b.push_uci("e2e4")
    ws += line(b, "c7c5 g1f3") + [0xFFFD] + line(b, "d7d6") + [0xFFFF]
    b = chess.Board(); b.push_uci("e2e4"); b.push_uci("c7c5")
    ws += line(b, "c2c3") + [0xFFFF, 0xFFFF]
    # ordre lu : 0 e4, 1 e5, 2 Nf3, 3 Nc6, 4 Bb5, 5 a6, 6 O-O, 7 c5, 8 Nf3, 9 d6, 10 c3
    notes = annotations([
        (-1, [text(False, "Partie d'essai")]),
        (0, [symbols(1), text(False, "Le {meilleur} coup")]),
        (4, [squares([(4, "c6"), (2, "e5")]), arrows([(4, "b5", "c6")]), text(True, "La Ruy Lopez")]),
        (7, [text(False, "La sicilienne")]),
        (10, [symbols(6), unknown, text(False, "jamais lu")]),
    ])
    record(add_moves(1, ws), add_notes(notes), white=0, black=1, event=0, annotator=2, result=1, round_=3,
           elo=(2830, 2780), eco=(260 + 1) * 128, date=2026 << 9 | 4 << 5 | 12)
    # Une partie effacée, puis un texte.
    record(add_moves(1, [0xFFFC] + line(chess.Board(), "d2d4") + [0xFFFF]), flags=0x80)
    record(0, kind=3, flags=3)
    # Une position de départ : Noirs au trait, grand roque blanc et petit roque noir.
    fen = "4k2r/1P6/8/8/8/8/8/R3K3 b Qk - 0 40"
    b = chess.Board(fen)
    setup = [0xFFFB, 40, 1 | 0b1001 << 8, 0] + [piece_word(p.color, KIND[p.piece_type], s) for s, p in b.piece_map().items()]
    record(add_moves(1, setup + [0xFFFC] + line(b, "e8g8 b7b8q f8b8 e1d2") + [0xFFFF]), white=1, black=0, event=0)
    # Chess960, position 96 (BBQNRNKR), roques compris.
    b = chess.Board.from_chess960_pos(96)
    record(add_moves(2, [0xFFFB, 96, 0xFFFC] + line(b, "f1e3 f8e6 g1h1 g8h8", 96) + [0xFFFF]),
           white=0, black=1, event=0, result=3)

    head = bytearray(192)
    struct.pack_into("<H", head, 0x0a, 192)
    head[0x0d] = 5
    struct.pack_into("<I", head, 0x10, len(records) + 1)
    for data in (cbg, cba):
        struct.pack_into("<qH", data, 0, len(data), 12)
    # Les noms, en-tête gros-boutiste comme ceux qu'écrit ChessBase.
    container = 128
    names = [[("Carlsen", "Magnus"), ("Gukesh", "D"), ("Trait64", "")], [("Paris", "Essai 2CBH")]]
    lid = bytearray(struct.pack(">ii", 184, 2) + struct.pack(">iqq", container, 3, -1) + struct.pack(">iqq", container, 1, -1))
    lid += bytes(184 - len(lid))
    for i in range(3):
        for kind in (0, 1):
            payload = b""
            if i < len(names[kind]):
                for s in names[kind][i]:
                    payload += struct.pack("<i", len(s.encode())) + s.encode()
                if kind == 1:
                    payload += struct.pack("<i", 0) + b"\0"
            lid += (struct.pack("<i", len(payload)) + payload).ljust(container, b"\0")
    for suffix, data in ((".2cbh", head + b"".join(records)), (".2cbg", cbg), (".2cba", cba), (".2lid", lid)):
        with open(f"{folder}/essai2{suffix}", "wb") as out:
            out.write(data)

main(sys.argv[1])
