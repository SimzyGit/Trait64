# Base ChessBase d'essai

`essai.cbh` et ses fichiers ont été écrits par l'encodeur de fixtures de
[cbvault](https://github.com/itshak/cbvault) (MIT), qui suit la description du format
sans passer par le lecteur de Trait64 : les deux lectures se contrôlent l'une l'autre.

- `source/describe.py` décrit les parties de `../scid/essai.pgn` et de `source/extra.pgn`
  (python-chess) ;
- `source/t64.rs` est l'exemple ajouté à `crates/cbvault-fixtures/examples/` qui écrit la
  base à partir de cette description ;
- `essai.pgn` est l'export de cette base par la commande `cbvault pgn`, la référence du test.

On y trouve les modes d'encodage 0, 4 et 5, des coups sur deux octets, des positions de
départ, un troisième cavalier, des variantes imbriquées, des commentaires, des NAG, des
cases et des flèches, une partie effacée et un texte, que la lecture doit passer.

Pour la refaire :

    python3 source/describe.py ../scid/essai.pgn source/extra.pgn > /tmp/essai.txt
    cargo run --release -p cbvault-fixtures --example t64 -- "$PWD" < /tmp/essai.txt

## ChessBase 18 (2CBH) et archive .cbv

- `essai2.2cbh`, `.2cbg`, `.2cba` et `.2lid` sont écrits par `source/make2cbh.py`, qui suit
  la spécification de cbvault et rejoue les coups avec python-chess, sans rien partager
  avec le lecteur C++ ; sa table des coups est vérifiée contre les bornes publiées par
  cbvault. On y trouve des variantes, des NAG, des cases, des flèches, des textes avant et
  après le coup, une annotation de type inconnu, une position de départ, une partie
  Chess960 avec roques, une partie effacée et un texte. `essai2.pgn` est la relecture
  attendue, contrôlée à la main.
- `essai.cbv` est la base classique `essai.*` mise en archive par `source/makecbv.py` :
  les quatre modes de bloc (stocké, LZ, Huffman, Huffman puis LZ) mêlés dans un même
  fichier, des renvois d'un bloc à l'autre et une page jointe. Elle doit se relire comme
  la base d'origine.

Pour les refaire :

    python3 source/make2cbh.py .
    python3 source/makecbv.py .
