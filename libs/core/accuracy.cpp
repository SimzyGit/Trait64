// SPDX-License-Identifier: AGPL-3.0-or-later
#include "accuracy.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace t64 {
namespace {
// Nombre de pièces lourdes et légères encore en jeu : quatorze au départ, deux dames,
// quatre tours, quatre cavaliers, quatre fous. Pions et rois exclus, car ils restent.
int majorsAndMinors(const chess::Board &board) {
    int count = 0;
    for (int square = 0; square < 64; ++square) {
        const auto piece = board.at(chess::Square(square));
        if (piece == chess::Piece::NONE)
            continue;
        const auto type = piece.type();
        if (type != chess::PieceType::PAWN && type != chess::PieceType::KING)
            ++count;
    }
    return count;
}
} // namespace

double winPercent(double centipawns) {
    return 50 + 50 * (2 / (1 + std::exp(-0.00368208 * centipawns)) - 1);
}

Effort searchEffort(std::optional<double> before, std::optional<double> here, std::optional<double> after) {
    if (!here)
        return Effort::Normal;
    // En chances de gain : cent centipions pèsent lourd à l'égalité, presque rien à +8.
    const double now = winPercent(*here);
    const double swing = std::max(before ? std::abs(winPercent(*before) - now) : 0,
                                  after ? std::abs(winPercent(*after) - now) : 0);
    if (swing >= 6)
        return Effort::Critical;
    return swing < 2 && (before || after) ? Effort::Quiet : Effort::Normal;
}
double moveAccuracy(double winPercentBefore, double winPercentAfter) {
    // Améliorer sa position ne se punit pas : le moteur voyait simplement moins loin.
    if (winPercentAfter >= winPercentBefore)
        return 100;
    const double lost = winPercentBefore - winPercentAfter;
    const double raw = 103.1668100711649 * std::exp(-0.04354415386753951 * lost) - 3.166924740191411;
    // Le point ajouté est la marge d'incertitude de Lichess : elle évite qu'un coup
    // irréprochable soit noté 99 pour une broutille d'arrondi du moteur.
    return std::clamp(raw + 1, 0., 100.);
}

const char *moveQuality(double loss, bool lossKnown, bool playedBest) {
    if (!lossKnown)
        return "mate";
    if (loss >= 250)
        return "blunder";
    if (loss >= 100)
        return "mistake";
    if (loss >= 50)
        return "inaccuracy";
    return playedBest || loss < 10 ? "good" : "ok";
}
double aggregateAccuracy(const std::vector<double> &moveAccuracies) {
    if (moveAccuracies.empty())
        return -1;
    double sum = 0, inverseSum = 0;
    for (const double value : moveAccuracies) {
        const double bounded = std::clamp(value, 0., 100.);
        sum += bounded;
        // Un coup noté zéro annulerait la moyenne harmonique : on le plafonne par le bas
        // plutôt que de l'écarter, pour qu'une gaffe pèse lourd sans tout effacer.
        inverseSum += 1 / std::max(bounded, 1.);
    }
    const double count = double(moveAccuracies.size());
    const double arithmetic = sum / count, harmonic = count / inverseSum;
    return std::clamp((arithmetic + harmonic) / 2, 0., 100.);
}

double clockSeconds(const std::string &comment) {
    const auto at = comment.find("[%clk");
    if (at == std::string::npos)
        return -1;
    double total = 0, part = 0, decimal = 1;
    bool digits = false, fraction = false;
    for (size_t i = at + 5; i < comment.size() && comment[i] != ']'; ++i) {
        const char c = comment[i];
        if (c >= '0' && c <= '9') {
            if (fraction)
                part += (c - '0') * (decimal /= 10);
            else
                part = part * 10 + (c - '0');
            digits = true;
        } else if (c == ':' && !fraction) {
            total = (total + part) * 60;
            part = 0;
        } else if (c == '.' && !fraction) {
            fraction = true;
        } else if (c != ' ') {
            return -1;
        }
    }
    return digits ? total + part : -1;
}

std::vector<double> moveTimes(const Game &game) {
    // L'incrément vient de la balise « 300+3 » ; sans elle, on le suppose nul.
    double increment = 0;
    if (const auto tag = game.tags.find("TimeControl"); tag != game.tags.end())
        if (const auto plus = tag->second.find('+'); plus != std::string::npos)
            increment = std::max(0., std::atof(tag->second.c_str() + plus + 1));
    const auto line = game.mainline();
    std::vector<double> times(line.size(), -1);
    double last[2]{-1, -1};
    for (size_t i = 1; i < line.size(); ++i) {
        const double clock = clockSeconds(game.nodes[size_t(line[i])].comment);
        if (clock < 0)
            continue;
        // Ce qu'il avait, plus l'incrément gagné, moins ce qui lui reste.
        if (last[i % 2] >= 0)
            times[i] = std::max(0., last[i % 2] + increment - clock);
        last[i % 2] = clock;
    }
    return times;
}

std::array<ClockUse, 2> clockUse(const Game &game) {
    std::array<ClockUse, 2> out;
    const auto line = game.mainline();
    const auto times = moveTimes(game);
    for (size_t i = 1; i < line.size(); ++i) {
        const double clock = clockSeconds(game.nodes[size_t(line[i])].comment);
        if (clock < 0)
            continue;
        const auto board = game.boardAt(line[i - 1]);
        auto &use = out[board.sideToMove() == chess::Color::WHITE ? 0 : 1];
        if (use.start < 0)
            use.start = clock;
        else if (times[i] >= 0) {
            const auto phase = size_t(phaseOf(board, int(i) - 1));
            use.spent[phase] += times[i];
            ++use.moves[phase];
            use.longest = std::max(use.longest, times[i]);
            if (use.start > 0 && times[i] > use.start * .1)
                ++use.longThinks;
        }
        if (use.start > 0 && clock < std::clamp(use.start * .1, 10., 30.))
            use.zeitnot = true;
    }
    // Perdu au temps : la terminaison le dit (« Time forfeit », « won on time »).
    const auto tag = [&](const char *name) {
        const auto it = game.tags.find(name);
        return it == game.tags.end() ? std::string() : it->second;
    };
    auto termination = tag("Termination");
    std::transform(termination.begin(), termination.end(), termination.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    const auto result = tag("Result");
    const int loser = result == "1-0" ? 1 : result == "0-1" ? 0 : -1;
    if (loser >= 0 && termination.find("time") != std::string::npos)
        out[size_t(loser)].flagged = true;
    return out;
}

AccuracySummary summarize(const Game &game, const std::vector<int> &nodes,
                          const std::vector<NodeScore> &scores) {
    AccuracySummary summary;
    std::vector<double> marks[2][4];
    const auto count = std::min(nodes.size(), scores.size());
    // Le temps initial est la première pendule lue de chaque camp : la balise TimeControl
    // manque souvent. Aucune pendule : pas de mesure du temps plutôt qu'une mesure fausse.
    double start[2]{-1, -1};
    bool leftOpening = false;
    for (size_t i = 1; i < count; ++i) {
        const int parent = nodes[i - 1];
        const auto &board = game.boardAt(parent);
        const bool white = board.sideToMove() == chess::Color::WHITE;
        const int side = white ? 0 : 1;
        auto &skill = summary.skills[side];
        // La phase se lit sur la position d'avant le coup : celle que le joueur avait
        // devant lui au moment de décider.
        const auto phase = phaseOf(board, int(i) - 1);
        if (phase == Phase::Endgame)
            summary.skills[0].endgame = summary.skills[1].endgame = true;
        // La pendule notée après un coup est celle de son auteur.
        const double clock = clockSeconds(game.nodes[size_t(nodes[i])].comment);
        if (clock >= 0 && start[side] < 0)
            start[side] = clock;
        const auto &before = scores[i - 1], &after = scores[i];
        if (!before.known || !after.known)
            continue;
        // Les évaluations sont comptées du point de vue des Blancs : on les retourne pour
        // celui qui joue, car ce sont ses chances de gain qui le notent.
        const double sign = white ? 1 : -1;
        const double winBefore = winPercent(before.centipawns * sign);
        const double winAfter = winPercent(after.centipawns * sign);
        if (!leftOpening && phase != Phase::Opening) {
            leftOpening = true;
            summary.skills[0].openingExit = winPercent(before.centipawns);
            summary.skills[1].openingExit = 100 - summary.skills[0].openingExit;
        }
        const double mark = moveAccuracy(winBefore, winAfter);
        marks[side][int(phase)].push_back(mark);
        marks[side][3].push_back(mark);
        // Mêmes seuils que les étiquettes du bilan, pour qu'un chiffre et un mot ne se
        // contredisent jamais à l'écran.
        const double loss = std::max(0., (before.centipawns - after.centipawns) * sign);
        if (loss >= 250)
            ++summary.blunders[side];
        else if (loss >= 100)
            ++summary.mistakes[side];
        else if (loss >= 50)
            ++summary.inaccuracies[side];
        // Ce que le coup adverse précédent a cédé : une occasion à punir, ou rien.
        const double gift = i >= 2 && scores[i - 2].known ? winBefore - winPercent(scores[i - 2].centipawns * sign) : 0;
        if (gift >= 10) {
            ++skill.chances;
            if (winBefore - winAfter < 5)
                ++skill.punished;
        } else if (gift < 5 && winBefore >= 25 && winBefore <= 75) {
            skill.quietSum += mark;
            ++skill.quietMoves;
        }
        skill.winning = skill.winning || winBefore >= 75;
        skill.losing = skill.losing || winBefore <= 25;
        if (clock >= 0 && start[side] > 0) {
            ++skill.clockedMoves;
            const bool pressure = clock < std::max(10., std::min(30., start[side] * .1));
            if (pressure)
                ++skill.pressureMoves;
            if (loss >= 100)
                ++(pressure ? skill.pressureErrors : skill.calmErrors);
        }
    }
    for (int side = 0; side < 2; ++side) {
        summary.all[side] = aggregateAccuracy(marks[side][3]);
        summary.moves[side][3] = int(marks[side][3].size());
        for (int part = 0; part < 3; ++part) {
            summary.phase[side][part] = aggregateAccuracy(marks[side][part]);
            summary.moves[side][part] = int(marks[side][part].size());
        }
    }
    return summary;
}

namespace {
double chancesOf(const NodeScore &score, int sign) {
    return score.known ? winPercent(score.centipawns * sign) : score.mate * sign > 0 ? 100 : 0;
}
} // namespace
std::pair<int, double> lastWinning(const std::vector<NodeScore> &scores, int side) {
    const int sign = side == 0 ? 1 : -1;
    for (int i = int(scores.size()) - 1; i >= 0; --i)
        if (const double chances = chancesOf(scores[size_t(i)], sign); chances >= 75)
            return {i, chances};
    return {-1, 0};
}
std::pair<int, double> worstLosing(const std::vector<NodeScore> &scores, int side) {
    const int sign = side == 0 ? 1 : -1;
    std::pair<int, double> worst{-1, 25.};
    for (size_t i = 0; i < scores.size(); ++i) {
        // Ni évaluation ni mat : rien n'est su de cette position.
        if (!scores[i].known && !scores[i].mate)
            continue;
        if (const double chances = chancesOf(scores[i], sign); chances <= worst.second)
            worst = {int(i), chances};
    }
    return worst.first < 0 ? std::pair{-1, 0.} : worst;
}
std::vector<KeyMoment> keyMoments(const Game &game, const std::vector<int> &nodes,
                                  const std::vector<NodeScore> &scores, double threshold, int limit) {
    std::vector<KeyMoment> found;
    const auto count = std::min(nodes.size(), scores.size());
    for (size_t i = 1; i < count; ++i) {
        if (!scores[i - 1].known || !scores[i].known)
            continue;
        const bool white = game.boardAt(nodes[i - 1]).sideToMove() == chess::Color::WHITE;
        const double sign = white ? 1 : -1;
        const KeyMoment moment{int(i), white ? 0 : 1, winPercent(scores[i - 1].centipawns * sign),
                               winPercent(scores[i].centipawns * sign)};
        if (moment.before - moment.after >= threshold)
            found.push_back(moment);
    }
    // Les plus lourds d'abord pour choisir, puis dans l'ordre de la partie pour raconter.
    std::stable_sort(found.begin(), found.end(), [](const KeyMoment &a, const KeyMoment &b) {
        return a.before - a.after > b.before - b.after;
    });
    if (int(found.size()) > limit)
        found.resize(size_t(std::max(0, limit)));
    std::sort(found.begin(), found.end(), [](const KeyMoment &a, const KeyMoment &b) { return a.index < b.index; });
    return found;
}

Phase phaseOf(const chess::Board &board, int ply) {
    const int pieces = majorsAndMinors(board);
    if (pieces <= 6)
        return Phase::Endgame;
    // Quatre pièces échangées, ou dix coups joués de part et d'autre : dans les deux cas
    // la théorie est derrière nous et le joueur décide seul.
    if (pieces <= 10 || ply >= 20)
        return Phase::Middlegame;
    return Phase::Opening;
}

StrengthFit fitStrength(const std::vector<std::pair<double, double>> &accuracyElo) {
    StrengthFit fit;
    fit.samples = int(accuracyElo.size());
    if (fit.samples < 30)
        return fit;
    double mx = 0, my = 0;
    for (const auto &[x, y] : accuracyElo)
        mx += x, my += y;
    mx /= fit.samples, my /= fit.samples;
    double sxx = 0, sxy = 0, syy = 0;
    for (const auto &[x, y] : accuracyElo)
        sxx += (x - mx) * (x - mx), sxy += (x - mx) * (y - my), syy += (y - my) * (y - my);
    // Des Elo tous voisins (moins de cent points d'écart type) ou des précisions toutes
    // égales ne disent rien de la pente : mieux vaut se taire que l'inventer.
    if (sxx <= 0 || std::sqrt(syy / fit.samples) < 100)
        return fit;
    fit.slope = sxy / sxx;
    fit.intercept = my - fit.slope * mx;
    double residuals = 0;
    for (const auto &[x, y] : accuracyElo) {
        const double r = y - (fit.intercept + fit.slope * x);
        residuals += r * r;
    }
    fit.spread = std::sqrt(residuals / (fit.samples - 2));
    fit.ok = fit.slope > 0;
    return fit;
}

int estimateElo(const StrengthFit &fit, double accuracy) {
    const double elo = std::clamp(fit.intercept + fit.slope * accuracy, 400.0, 3200.0);
    return int(std::lround(elo / 10)) * 10;
}

double humanTemperature(int elo) {
    return std::clamp((2900.0 - elo) / 90.0, 0.7, 25.0);
}
int humanChoice(const std::vector<double> &losses, int elo, double draw) {
    const double t = humanTemperature(elo);
    std::vector<double> weights;
    weights.reserve(losses.size());
    for (const double loss : losses)
        weights.push_back(std::exp(-std::max(0.0, loss) / t));
    return weightedChoice(weights, draw);
}
int weightedChoice(const std::vector<double> &weights, double draw) {
    double total = 0;
    for (const double w : weights)
        total += std::max(0.0, w);
    if (weights.empty() || total <= 0)
        return 0;
    double target = std::clamp(draw, 0.0, 1.0) * total;
    for (size_t i = 0; i < weights.size(); ++i) {
        target -= std::max(0.0, weights[i]);
        if (target < 0)
            return int(i);
    }
    return int(weights.size()) - 1;
}

} // namespace t64
