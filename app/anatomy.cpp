// SPDX-License-Identifier: AGPL-3.0-or-later
// Regarder avant de calculer : la radiographie de la position, et l'analyse que l'on fait
// soi-même avant d'ouvrir le moteur.
#include "controller.h"
#include "structure.h"
#include <algorithm>

using namespace t64;

QVariantMap Controller::radiography() const {
    const auto seen = t64::radiography(game_.boardAt(node_));
    QVariantMap squares, files;
    const auto put = [&](const Radiography::Square &square, const char *kind, const char *side) {
        squares[QString::fromStdString(square.name)] =
            QVariantMap{{"kind", kind}, {"side", side}, {"white", square.white}, {"black", square.black}};
    };
    for (const auto &square : seen.centre)
        put(square, "centre", "");
    const auto side = [&](const Radiography::Side &of, const char *name) {
        QStringList weak;
        int pressure = 0;
        for (const auto &square : of.weak) {
            weak << QString::fromStdString(square);
            put({square}, "weak", name);
        }
        for (const auto &square : of.kingZone) {
            pressure += name[0] == 'w' ? square.black : square.white;
            put(square, "king", name);
        }
        for (const auto &file : of.halfOpen)
            files[QString::fromStdString(file)] = name;
        return QVariantMap{{"weak", weak}, {"pressure", pressure}, {"shield", of.shield}};
    };
    const auto white = side(seen.white, "white"), black = side(seen.black, "black");
    int centreWhite = 0, centreBlack = 0;
    for (const auto &square : seen.centre)
        centreWhite += square.white, centreBlack += square.black;
    QStringList open;
    for (const auto &file : seen.openFiles) {
        open << QString::fromStdString(file);
        files[open.last()] = "open";
    }
    return {{"squares", squares}, {"files", files},           {"open", open},
            {"white", white},     {"black", black},           {"centreWhite", centreWhite},
            {"centreBlack", centreBlack}};
}

namespace {
// Le symbole posé sur le coup lui-même : ! ? !! ?? !? ?!, 0 sans symbole.
int moveNag(const Node &node) {
    const auto found = std::ranges::find_if(node.nags, [](int nag) { return nag >= 1 && nag <= 6; });
    return found == node.nags.end() ? 0 : *found;
}
// L'avis porté sur la position (=, ±, −+…), de −3 (les Noirs gagnent) à 3 ; 9 sans symbole.
int positionNag(const Node &node) {
    const auto found = std::ranges::find_if(node.nags, [](int nag) { return nag >= 10 && nag <= 19; });
    return found == node.nags.end() ? 0 : *found;
}
int verdictOf(int nag) {
    return nag == 10 ? 0 : nag >= 14 && nag <= 19 ? (nag % 2 ? -1 : 1) * (nag / 2 - 6) : 9;
}
int verdictOf(double score) {
    const double size = std::abs(score);
    return (score < 0 ? -1 : 1) * (size < .4 ? 0 : size < .9 ? 1 : size < 2 ? 2 : 3);
}
} // namespace

QVariantList Controller::ownLine() const {
    QVariantList line;
    for (const int at : game_.mainline()) {
        const auto &node = game_.nodes[size_t(at)];
        line << QVariantMap{{"node", at},
                            {"san", moveText(node.san)},
                            {"uci", QString::fromStdString(node.uci)},
                            {"fen", QString::fromStdString(node.fen)},
                            {"nag", moveNag(node)},
                            {"position", positionNag(node)},
                            {"comment", QString::fromStdString(node.comment)}};
    }
    return line;
}

// `reviewGame_` est la partie telle qu'elle était au lancement du bilan : les symboles que le
// bilan pose ensuite ne passent donc pas pour ceux du joueur.
QVariantList Controller::ownAnalysis(bool white) const {
    QVariantList rows;
    for (const auto &value : review_) {
        const auto row = value.toMap();
        const int at = row["node"].toInt();
        if (row["white"].toBool() != white || at <= 0 || at >= int(reviewGame_.nodes.size()))
            continue;
        const auto &node = reviewGame_.nodes[size_t(at)];
        const int nag = moveNag(node), loss = row["loss"].toInt();
        const bool doubted = nag == 2 || nag == 4 || nag == 6, proud = nag == 1 || nag == 3;
        // Ce que l'on a vu, ce que l'on a laissé passer, ce que l'on a craint pour rien.
        const char *verdict = doubted && loss >= 50                       ? "seen"
                              : doubted                                   ? "worry"
                              : proud && loss >= 50                       ? "overrated"
                              : loss >= 100                               ? "missed"
                              : proud                                     ? "good"
                                                                          : "";
        const int said = verdictOf(positionNag(node)), real = verdictOf(row["score"].toDouble());
        const bool judged = said != 9;
        if (!*verdict && judged)
            verdict = std::abs(said - real) >= 2 ? "misjudged" : "judged";
        if (*verdict)
            rows << QVariantMap{{"node", at},
                                {"ply", reviewNodes_.empty() ? 0 : int(std::ranges::find(reviewNodes_, at) - reviewNodes_.begin())},
                                {"move", moveText(node.san)},
                                {"nag", nag},
                                {"verdict", verdict},
                                {"judged", judged},
                                {"off", judged ? std::abs(said - real) : 0},
                                {"position", positionNag(node)},
                                {"comment", QString::fromStdString(node.comment)},
                                {"label", row["label"]},
                                {"loss", loss},
                                {"eval", row["eval"]}};
    }
    return rows;
}
