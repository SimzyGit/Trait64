// SPDX-License-Identifier: AGPL-3.0-or-later
// Précision d'une partie, selon la méthode de Lichess : une perte en centipions ne dit
// rien à elle seule — en céder cent quand on gagne déjà largement ne coûte presque rien,
// les céder dans une position égale coûte la partie. On passe donc par les chances de
// gain, puis on note chaque coup par ce qu'il en a fait perdre.
#pragma once
#include <optional>
#include <array>
#include "chess.hpp"
#include "game.h"
#include <utility>
#include <vector>

namespace t64 {

// Chances de gain en pourcentage, du point de vue du joueur au trait, pour une
// évaluation en centipions. Constante de Lichess, ajustée sur ses propres parties.
double winPercent(double centipawns);

// Note d'un coup sur 100, d'après les chances de gain avant et après. Un coup qui
// n'enlève rien vaut 100 ; la note décroît d'autant plus vite que la perte est grande.
// Ce que mérite une position au second passage du bilan, d'après les évaluations (en
// centipions, vues des Blancs) du premier : insister où ça bouge, passer vite quand rien ne
// change ou que la partie est décidée depuis longtemps.
enum class Effort { Quiet, Normal, Critical };
Effort searchEffort(std::optional<double> before, std::optional<double> here, std::optional<double> after);
double moveAccuracy(double winPercentBefore, double winPercentAfter);

// Note d'un ensemble de coups. Moyenne arithmétique et harmonique à parts égales : la
// seconde pèse les mauvais coups plus lourd, ce qui évite qu'une gaffe unique se dilue
// dans une longue partie par ailleurs correcte. Renvoie -1 si la liste est vide, ce qui
// se lit « pas mesurable » et jamais « nul ».
double aggregateAccuracy(const std::vector<double> &moveAccuracies);

// Catégorie d'un coup, pour le point coloré de l'analyse : « good », « ok »,
// « inaccuracy », « mistake », « blunder », ou « mate » quand un mat entre dans le
// compte et qu'une perte en centipions ne veut plus rien dire. `loss` est la perte en
// centipions du point de vue de celui qui joue, jamais négative. « good » se mérite :
// c'est le coup que le moteur jouait, ou un écart si petit qu'il ne départage rien —
// sans quoi un coup correct mais tiède passerait pour une trouvaille.
const char *moveQuality(double loss, bool lossKnown, bool playedBest);

enum class Phase { Opening = 0, Middlegame = 1, Endgame = 2 };

// Phase d'une position. Fondée sur le nombre de pièces lourdes et légères encore en jeu,
// comme chez Lichess, avec une borne de coups pour qu'une partie sans échange finisse
// quand même par quitter l'ouverture. Le matériel ne faisant que décroître, une partie ne
// revient jamais à une phase antérieure.
Phase phaseOf(const chess::Board &board, int ply);

// Évaluation d'une position, du point de vue des Blancs. `known` est faux pour une
// séquence de mat, qui ne se convertit pas en chances de gain.
struct NodeScore {
    bool known = false;
    double centipawns = 0;
    int mate = 0; // mat en n coups, positif si les Blancs matent, 0 sans mat annoncé
};

// Bilan chiffré d'une partie. Indice 0 pour les Blancs, 1 pour les Noirs ; les phases
// suivent l'ordre de Phase, et `all` porte la partie entière. Une note vaut -1 quand
// elle n'est pas mesurable, ce qui ne se confond pas avec un zéro.
// Domaines de jeu d'un camp, à la manière d'Aimchess ou des Insights de Chess.com, tirés
// des mêmes évaluations que la précision :
// - tactique : l'adversaire vient de céder au moins 10 % de chances (`chances`) ; le
//   coup suivant garde le gain (perte < 5 %) ou le laisse filer ;
// - stratégie : précision des coups joués en position calme et équilibrée (aucune faute
//   adverse à punir, chances entre 25 et 75 %) ;
// - conversion et défense : le camp a-t-il eu une position gagnante (≥ 75 %) ou perdue
//   (≤ 25 %) ? Le résultat de la partie dit ensuite s'il l'a convertie ou sauvée ;
// - sortie d'ouverture : chances du camp à la première position hors ouverture ;
// - temps : coups joués avec moins de 10 % du temps initial (ou moins de 30 s), et les
//   fautes (≥ 100 cp) commises alors ou le reste du temps, d'après les [%clk].
struct SkillSummary {
    int chances = 0, punished = 0;
    double quietSum = 0;
    int quietMoves = 0;
    bool winning = false, losing = false, endgame = false;
    double openingExit = -1;
    int clockedMoves = 0, pressureMoves = 0, pressureErrors = 0, calmErrors = 0;
};

struct AccuracySummary {
    double all[2]{-1, -1};
    double phase[2][3]{{-1, -1, -1}, {-1, -1, -1}};
    int moves[2][4]{};
    int blunders[2]{}, mistakes[2]{}, inaccuracies[2]{};
    SkillSummary skills[2];
};

// Moments clés d'une partie, pour son récit : les coups qui ont fait basculer les
// chances de gain d'au moins `threshold` points, les plus lourds d'abord, au plus `limit`.
// `index` est la position dans `nodes` du nœud atteint par le coup ; les chances sont
// celles du camp qui joue, avant et après.
struct KeyMoment {
    int index = 0, side = 0;
    double before = 0, after = 0;
};
std::vector<KeyMoment> keyMoments(const Game &game, const std::vector<int> &nodes,
                                  const std::vector<NodeScore> &scores, double threshold = 15, int limit = 4);

// La dernière position où ce camp (0 blanc, 1 noir) avait au moins 75 % de chances de gain,
// ou un mat annoncé : {indice, chances} ; {-1, 0} s'il n'a jamais été gagnant.
std::pair<int, double> lastWinning(const std::vector<NodeScore> &scores, int side);
// Sa pire position, si elle était perdue (un quart des chances au plus) ; {-1, 0} sinon.
std::pair<int, double> worstLosing(const std::vector<NodeScore> &scores, int side);

// Secondes restantes lues dans un commentaire « [%clk 0:03:12.4] », -1 sans pendule.
double clockSeconds(const std::string &comment);

// L'usage de la pendule par un camp, lu dans les [%clk] seuls, sans moteur :
// - `start` : temps initial (première pendule lue), -1 sans pendule ;
// - `spent`, `moves` : secondes passées et coups mesurés, par phase (ordre de Phase) ;
// - `zeitnot` : il est descendu sous 10 % du temps initial (au plus 30 s, au moins 10 s) ;
// - `flagged` : il a perdu au temps ;
// - `longThinks` : coups de plus de 10 % du temps initial, le plus long dans `longest`.
struct ClockUse {
    double start = -1;
    double spent[3]{};
    int moves[3]{};
    bool zeitnot = false, flagged = false;
    int longThinks = 0;
    double longest = 0;
};
std::array<ClockUse, 2> clockUse(const Game &game);
// Secondes passées sur chaque coup de la ligne principale, une par nœud ; -1 quand la pendule
// ne le dit pas (départ, premier coup de chaque camp, [%clk] absent).
std::vector<double> moveTimes(const Game &game);

// Note une partie à partir des évaluations de sa ligne principale. `nodes` est la ligne
// principale, `scores` porte une entrée par nœud dans le même ordre. Un coup n'est noté
// que si les positions d'avant et d'après sont toutes deux évaluées.
AccuracySummary summarize(const Game &game, const std::vector<int> &nodes,
                          const std::vector<NodeScore> &scores);

// Force estimée d'après la précision (« Elo des gaffes »). Aucune formule universelle ne
// relie l'une à l'autre : la précision dépend du moteur, de la profondeur et de la cadence.
// On s'étalonne donc sur la bibliothèque elle-même, par une droite des moindres carrés
// entre la précision de chaque camp et son Elo. `spread` est l'écart type des résidus :
// la marge honnête autour d'une estimation. `ok` est faux tant que l'échantillon ne
// permet pas de conclure (trop peu de parties, Elo trop resserrés, pente nulle ou
// négative).
struct StrengthFit {
    bool ok = false;
    int samples = 0;
    double slope = 0, intercept = 0, spread = 0;
};
StrengthFit fitStrength(const std::vector<std::pair<double, double>> &accuracyElo);
// Elo arrondi à la dizaine, borné à ce que l'échelle FIDE peut raisonnablement dire.
int estimateElo(const StrengthFit &fit, double accuracy);

// Adversaire « humain » : il choisit parmi les suites du moteur, chaque coup gardant
// une chance qui décroît avec les chances de gain perdues face au meilleur (`losses`, en
// points de pourcentage). La pente vaut humanTemperature(elo) : douce pour un débutant,
// raide pour un maître. `draw` est un tirage uniforme dans [0, 1).
double humanTemperature(int elo);
int humanChoice(const std::vector<double> &losses, int elo, double draw);
// Un indice tiré au prorata des poids (les coups d'un joueur selon leur fréquence).
int weightedChoice(const std::vector<double> &weights, double draw);
} // namespace t64
