// SPDX-License-Identifier: AGPL-3.0-or-later
// Organiser un tournoi de club : les joueurs, les rondes et leurs résultats sont gardés dans
// les réglages ; les appariements et le classement viennent de libs/core/pairing.
#include "controller.h"
#include "pairing.h"
#include <QDate>
#include <QRegularExpression>
#include <QSaveFile>

namespace {
std::vector<t64::Entrant> entrants(const QVariantMap &t) {
    std::vector<t64::Entrant> out;
    for (const auto &v : t["players"].toList())
        out.push_back({v.toMap()["name"].toString().toStdString(), v.toMap()["rating"].toInt()});
    return out;
}
std::vector<t64::Round> rounds(const QVariantMap &t) {
    std::vector<t64::Round> out;
    for (const auto &r : t["pairings"].toList()) {
        t64::Round round;
        for (const auto &v : r.toList()) {
            const auto p = v.toMap();
            round.push_back({p["white"].toInt(), p["black"].toInt(), p["result"].toDouble()});
        }
        out.push_back(round);
    }
    return out;
}
QVariantList toVariant(const t64::Round &round) {
    QVariantList out;
    for (const auto &p : round)
        out << QVariantMap{{"white", p.white}, {"black", p.black}, {"result", p.result}};
    return out;
}
bool complete(const QVariantList &round) {
    return std::all_of(round.begin(), round.end(), [](const QVariant &v) { return v.toMap()["result"].toDouble() >= 0; });
}
// La ronde en cours : la première qui n'est pas terminée, sinon le nombre de rondes jouées.
int currentRound(const QVariantMap &t) {
    const auto all = t["pairings"].toList();
    for (int i = 0; i < all.size(); ++i)
        if (!complete(all[i].toList()))
            return i;
    return int(all.size());
}
} // namespace

QVariantList Controller::clubTournaments() const {
    QVariantList out;
    for (const auto &v : settings_.value("clubTournaments").toList()) {
        auto t = v.toMap();
        t["current"] = currentRound(t);
        t["finished"] = t["pairings"].toList().size() == t["rounds"].toInt() && currentRound(t) == t["rounds"].toInt();
        out << t;
    }
    return out;
}

QString Controller::createClubTournament(const QString &name, const QString &system, int roundCount,
                                         const QString &players) {
    QVariantList list;
    QStringList seen;
    static const QRegularExpression line(R"(^\s*(.+?)(?:\s+(\d{3,4}))?\s*$)");
    for (const auto &text : players.split('\n', Qt::SkipEmptyParts)) {
        const auto m = line.match(text);
        const auto player = m.captured(1).simplified().left(80);
        if (player.isEmpty())
            continue;
        if (seen.contains(player, Qt::CaseInsensitive))
            return tr("%1 est inscrit deux fois.").arg(player);
        seen << player;
        list << QVariantMap{{"name", player}, {"rating", std::clamp(m.captured(2).toInt(), 0, 3500)}};
    }
    if (name.simplified().isEmpty())
        return tr("Donnez un nom au tournoi.");
    if (list.size() < 3 || list.size() > 500)
        return tr("Il faut entre 3 et 500 joueurs.");
    const bool robin = system == "robin";
    if (robin && list.size() > 24)
        return tr("Un toutes-rondes se limite à 24 joueurs : choisissez le système suisse.");
    QVariantMap t{{"name", name.simplified().left(120)},
                  {"system", robin ? "robin" : "swiss"},
                  {"players", list},
                  {"date", QDate::currentDate().toString(Qt::ISODate)}};
    if (robin) {
        QVariantList all;
        for (const auto &round : t64::roundRobin(int(list.size())))
            all << QVariant(toVariant(round));
        t["pairings"] = all;
        t["rounds"] = int(all.size());
    } else {
        // Un suisse ne peut pas compter plus de rondes que d'adversaires possibles.
        t["rounds"] = std::clamp(roundCount, 1, int(list.size()) - 1);
        t["pairings"] = QVariantList{QVariant(toVariant(t64::swissRound(entrants(t), {})))};
    }
    auto all = settings_.value("clubTournaments").toList();
    all.prepend(t);
    settings_.setValue("clubTournaments", all);
    emit clubTournamentsChanged();
    return {};
}

QString Controller::pairClubRound(int index) {
    auto all = settings_.value("clubTournaments").toList();
    if (index < 0 || index >= all.size())
        return tr("Tournoi introuvable.");
    auto t = all[index].toMap();
    auto pairings = t["pairings"].toList();
    if (t["system"] != "swiss" || pairings.size() >= t["rounds"].toInt())
        return tr("Toutes les rondes sont appariées.");
    if (!pairings.isEmpty() && !complete(pairings.last().toList()))
        return tr("Saisissez d’abord tous les résultats de la ronde %1.").arg(pairings.size());
    pairings << QVariant(toVariant(t64::swissRound(entrants(t), rounds(t))));
    t["pairings"] = pairings;
    all[index] = t;
    settings_.setValue("clubTournaments", all);
    emit clubTournamentsChanged();
    return {};
}

void Controller::setClubResult(int index, int round, int board, double result) {
    auto all = settings_.value("clubTournaments").toList();
    if (index < 0 || index >= all.size())
        return;
    auto t = all[index].toMap();
    auto pairings = t["pairings"].toList();
    if (round < 0 || round >= pairings.size())
        return;
    auto games = pairings[round].toList();
    if (board < 0 || board >= games.size())
        return;
    auto game = games[board].toMap();
    if (game["black"].toInt() < 0)
        return; // l'exempt a son point d'office
    // Un suisse apparie d'après les résultats : une ronde déjà suivie d'une autre est figée.
    if (t["system"] == "swiss" && round + 1 < pairings.size())
        return;
    game["result"] = result == 1 || result == 0.5 || result == 0 ? result : -1.0;
    games[board] = game;
    pairings[round] = games;
    t["pairings"] = pairings;
    all[index] = t;
    settings_.setValue("clubTournaments", all);
    emit clubTournamentsChanged();
}

void Controller::removeClubTournament(int index) {
    auto all = settings_.value("clubTournaments").toList();
    if (index < 0 || index >= all.size())
        return;
    all.removeAt(index);
    settings_.setValue("clubTournaments", all);
    emit clubTournamentsChanged();
}

QVariantList Controller::clubStandings(int index) const {
    const auto all = settings_.value("clubTournaments").toList();
    if (index < 0 || index >= all.size())
        return {};
    const auto t = all[index].toMap();
    const auto players = t["players"].toList();
    QVariantList out;
    for (const auto &s : t64::standings(entrants(t), rounds(t))) {
        const auto player = players.value(s.player).toMap();
        out << QVariantMap{{"rank", s.rank},           {"name", player["name"]},
                           {"rating", player["rating"]}, {"score", s.score},
                           {"buchholz", s.buchholz},   {"sonneborn", s.sonneborn},
                           {"wins", s.wins},           {"games", s.games},
                           {"performance", s.performance}};
    }
    return out;
}

QString Controller::clubPgn(int index) const {
    const auto all = settings_.value("clubTournaments").toList();
    if (index < 0 || index >= all.size())
        return {};
    const auto t = all[index].toMap();
    const auto players = t["players"].toList();
    const auto esc = [](QString text) { return text.replace('\\', "\\\\").replace('"', "\\\""); };
    const auto date = t["date"].toString().replace('-', '.');
    QString pgn;
    const auto pairings = t["pairings"].toList();
    for (int r = 0; r < pairings.size(); ++r) {
        const auto games = pairings[r].toList();
        for (int b = 0; b < games.size(); ++b) {
            const auto g = games[b].toMap();
            const double result = g["result"].toDouble();
            if (g["black"].toInt() < 0 || result < 0)
                continue;
            const auto white = players.value(g["white"].toInt()).toMap(), black = players.value(g["black"].toInt()).toMap();
            const QString score = result == 1 ? "1-0" : result == 0 ? "0-1" : "1/2-1/2";
            pgn += QString("[Event \"%1\"]\n[Site \"?\"]\n[Date \"%2\"]\n[Round \"%3.%4\"]\n[White \"%5\"]\n"
                           "[Black \"%6\"]\n[Result \"%7\"]\n")
                       .arg(esc(t["name"].toString()), date)
                       .arg(r + 1)
                       .arg(b + 1)
                       .arg(esc(white["name"].toString()), esc(black["name"].toString()), score);
            if (white["rating"].toInt() > 0)
                pgn += QString("[WhiteElo \"%1\"]\n").arg(white["rating"].toInt());
            if (black["rating"].toInt() > 0)
                pgn += QString("[BlackElo \"%1\"]\n").arg(black["rating"].toInt());
            pgn += "\n" + score + "\n\n";
        }
    }
    return pgn;
}

void Controller::exportClubTournament(int index, const QString &url) {
    try {
        const auto pgn = clubPgn(index).toUtf8();
        if (pgn.isEmpty()) {
            emit message(tr("Aucun résultat à exporter pour l’instant."), true);
            return;
        }
        db_->validateOutputPath(localPath(url));
        QSaveFile file(localPath(url));
        if (!file.open(QIODevice::WriteOnly) || file.write(pgn) != pgn.size() || !file.commit())
            throw std::runtime_error(file.errorString().toStdString());
        emit message(tr("Résultats du tournoi exportés en PGN."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
