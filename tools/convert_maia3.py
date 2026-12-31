#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Convertit un réseau Maia-3 officiel (.pt) au format lu par libs/engine/maia.cpp.

    python3 -I tools/convert_maia3.py maia3-5m.pt assets/maia/maia3-5m.bin

Source : https://huggingface.co/UofTCSSLab/Maia3-5M (AGPL-3.0). Aucun code du fichier n'est
exécuté : seuls les tableaux de nombres sont lus. Les poids passent en demi-précision.
"""
import collections
import pickle
import struct
import sys
import zipfile

import numpy as np

HISTORY = 8


class Reader(pickle.Unpickler):
    """Un .pt est un pickle : on n'y admet que les tableaux."""

    def __init__(self, archive, root):
        super().__init__(archive.open(root + "data.pkl"))
        self.archive, self.root = archive, root

    def find_class(self, module, name):
        if (module, name) == ("collections", "OrderedDict"):
            return collections.OrderedDict
        if (module, name) == ("torch._utils", "_rebuild_tensor_v2"):
            return self.tensor
        if module == "torch" and name.endswith("Storage"):
            return name
        raise pickle.UnpicklingError(f"objet refusé : {module}.{name}")

    def persistent_load(self, key):
        _, kind, name, _, _ = key
        if kind != "FloatStorage":
            raise pickle.UnpicklingError(f"type inattendu : {kind}")
        return np.frombuffer(self.archive.read(f"{self.root}data/{name}"), "<f4")

    @staticmethod
    def tensor(storage, offset, size, stride, *_):
        return np.lib.stride_tricks.as_strided(storage[offset:], size, [4 * s for s in stride]).copy()


def load(path):
    with zipfile.ZipFile(path) as archive:
        root = next(n for n in archive.namelist() if n.endswith("data.pkl"))[:-len("data.pkl")]
        found = Reader(archive, root).load()
    found = found.get("model_state_dict", found)
    return {name.replace("smolgen", "gab"): value for name, value in found.items()}


def main(source, target):
    state = load(source)
    used = set()

    def take(name):
        used.add(name)
        return state[name]

    def linear(name):  # entrée × sortie : chaque entrée ajoute sa ligne à la sortie
        return [take(name + ".weight").T] + ([take(name + ".bias")] if name + ".bias" in state else [])

    blocks = 1 + max(int(n.split(".")[2]) for n in state if n.startswith("transformer.layers."))
    projection, bias = linear("token_projection")
    width = projection.shape[1]
    # La position est répétée à la place des coups précédents : autant additionner ses poids.
    squares = projection[:12 * HISTORY].reshape(HISTORY, 12, width).sum(axis=0)
    tensors = [squares, projection[12 * HISTORY:], bias, take("elo_embedding_low.weight"),
               take("elo_embedding_high.weight"), take("gab_shared_weight")]
    for i in range(blocks):
        at = f"transformer.layers.{i}."
        tensors += [take(at + "self_attn.mha.in_proj_weight").T]
        for name in ("self_attn.mha.out_proj", "self_attn.sm2", "self_attn.ln1", "self_attn.sm3",
                     "self_attn.ln2", "norm1", "linear1", "linear2", "norm2"):
            tensors += linear(at + name)
    for name in ("transformer.norm", "proj_sq_from", "proj_sq_to", "promo_bias_proj", "last_ln",
                 "fc_value_hid", "fc_value"):
        tensors += linear(name)

    left = {n for n in state if n not in used and "ponder" not in n and not n.endswith("self_attn.gab_weight")}
    if left:
        sys.exit(f"Poids ignorés : {sorted(left)}")
    gab = state["gab_shared_weight"].shape[1]
    heads = state["transformer.layers.0.self_attn.sm3.weight"].shape[0] // gab
    with open(target, "wb") as out:
        out.write(b"T64MAIA3" + struct.pack("<6I", width, heads, blocks, gab, state["elo_embedding_low.weight"].shape[1],
                                            state["transformer.layers.0.self_attn.sm2.weight"].shape[0]))
        for tensor in tensors:
            out.write(tensor.astype("<f2").tobytes())
    print(f"{len(tensors)} tableaux, {sum(t.size for t in tensors)} nombres, {blocks} couches de {width}")


if __name__ == "__main__":
    main(*sys.argv[1:3])
