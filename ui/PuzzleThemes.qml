// SPDX-License-Identifier: AGPL-3.0-or-later
// Les thèmes des puzzles de Lichess et leurs noms. La première ligne les veut tous.
import QtQuick

QtObject {
    readonly property var list: [
        {tag: "", label: qsTr("Tous les thèmes")},
        {tag: "mateIn1", label: qsTr("Mat en 1")}, {tag: "mateIn2", label: qsTr("Mat en 2")},
        {tag: "mateIn3", label: qsTr("Mat en 3")}, {tag: "mateIn4", label: qsTr("Mat en 4")},
        {tag: "mateIn5", label: qsTr("Mat en 5 ou plus")}, {tag: "mate", label: qsTr("Mat")},
        {tag: "backRankMate", label: qsTr("Mat du couloir")}, {tag: "smotheredMate", label: qsTr("Mat étouffé")},
        {tag: "anastasiaMate", label: qsTr("Mat d’Anastasia")}, {tag: "arabianMate", label: qsTr("Mat arabe")},
        {tag: "bodenMate", label: qsTr("Mat de Boden")}, {tag: "doubleBishopMate", label: qsTr("Mat des deux fous")},
        {tag: "dovetailMate", label: qsTr("Mat en queue d’aronde")}, {tag: "hookMate", label: qsTr("Mat de l’hameçon")},
        {tag: "fork", label: qsTr("Fourchette")}, {tag: "pin", label: qsTr("Clouage")},
        {tag: "skewer", label: qsTr("Enfilade")}, {tag: "discoveredAttack", label: qsTr("Attaque à la découverte")},
        {tag: "doubleCheck", label: qsTr("Échec double")}, {tag: "sacrifice", label: qsTr("Sacrifice")},
        {tag: "deflection", label: qsTr("Déviation")}, {tag: "attraction", label: qsTr("Attraction")},
        {tag: "clearance", label: qsTr("Dégagement")}, {tag: "interference", label: qsTr("Interception")},
        {tag: "intermezzo", label: qsTr("Coup intermédiaire")}, {tag: "xRayAttack", label: qsTr("Rayons X")},
        {tag: "capturingDefender", label: qsTr("Élimination du défenseur")}, {tag: "hangingPiece", label: qsTr("Pièce en prise")},
        {tag: "trappedPiece", label: qsTr("Pièce piégée")}, {tag: "exposedKing", label: qsTr("Roi exposé")},
        {tag: "kingsideAttack", label: qsTr("Attaque à l’aile roi")}, {tag: "queensideAttack", label: qsTr("Attaque à l’aile dame")},
        {tag: "attackingF2F7", label: qsTr("Attaque sur f2/f7")}, {tag: "quietMove", label: qsTr("Coup tranquille")},
        {tag: "defensiveMove", label: qsTr("Coup défensif")}, {tag: "zugzwang", label: qsTr("Zugzwang")},
        {tag: "advancedPawn", label: qsTr("Pion avancé")}, {tag: "promotion", label: qsTr("Promotion")},
        {tag: "underPromotion", label: qsTr("Sous-promotion")}, {tag: "enPassant", label: qsTr("Prise en passant")},
        {tag: "castling", label: qsTr("Roque")}, {tag: "opening", label: qsTr("Ouverture")},
        {tag: "middlegame", label: qsTr("Milieu de partie")}, {tag: "endgame", label: qsTr("Finale")},
        {tag: "pawnEndgame", label: qsTr("Finale de pions")}, {tag: "rookEndgame", label: qsTr("Finale de tours")},
        {tag: "bishopEndgame", label: qsTr("Finale de fous")}, {tag: "knightEndgame", label: qsTr("Finale de cavaliers")},
        {tag: "queenEndgame", label: qsTr("Finale de dames")}, {tag: "queenRookEndgame", label: qsTr("Finale dame et tour")},
        {tag: "crushing", label: qsTr("Écrasant")}, {tag: "advantage", label: qsTr("Avantage")},
        {tag: "equality", label: qsTr("Égalité")}, {tag: "oneMove", label: qsTr("En un coup")},
        {tag: "short", label: qsTr("Court")}, {tag: "long", label: qsTr("Long")}, {tag: "veryLong", label: qsTr("Très long")},
        {tag: "master", label: qsTr("Partie de maître")}, {tag: "masterVsMaster", label: qsTr("Maître contre maître")},
        {tag: "superGM", label: qsTr("Super-GM")}]
    function label(tag) { for (const t of list) if (t.tag === tag) return t.label; return tag }
}
