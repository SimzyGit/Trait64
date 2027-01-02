// Une extension de Trait64 : une fonction run(game), et ce qu'elle rend.
//
// game.fen    la position affichée
// game.moves  la partie : [{ply, uci, san, fen, comment}], le premier étant la position initiale
// game.tags   {White, Black, Event, Date…}
// game.legal  les coups possibles, en UCI
//
// game.games  les parties de la liste de la bibliothèque, si extension.json contient "games": 500
//
// À rendre, tout est facultatif :
//   text      un texte à montrer
//   comments  {ply: "commentaire"}, ajoutés à la partie (Ctrl+Z les retire)
//   arrows    [{from: "e2", to: "e4", color: "G"}] sur la position affichée (G, R, Y ou B)
//   chart     {title, kind: "bars" ou "line", rows: [{label, value}]}
function run(game) {
    var captures = game.moves.filter(function(m) { return m.san.indexOf("x") >= 0 })
    return {text: (game.moves.length - 1) + " coups, " + captures.length + " prises."}
}
