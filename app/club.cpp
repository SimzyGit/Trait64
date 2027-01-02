// SPDX-License-Identifier: AGPL-3.0-or-later
// Organiser un tournoi de club : les joueurs, les rondes et leurs résultats sont gardés dans
// les réglages ; les appariements et le classement viennent de libs/core/pairing.
#include "controller.h"
#include "pairing.h"
#include <QDate>
#include <cmath>
#include <QPageSize>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextDocument>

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
            round.push_back({p["white"].toInt(), p["black"].toInt(), p["result"].toDouble(), p["forfeit"].toBool()});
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
    for (const auto &entry : players.split('\n', Qt::SkipEmptyParts)) {
        // « Nom Elo ; Équipe » : l'équipe est facultative.
        const auto text = entry.section(';', 0, 0);
        const auto team = entry.section(';', 1).simplified().left(60);
        const auto m = line.match(text);
        const auto player = m.captured(1).simplified().left(80);
        if (player.isEmpty())
            continue;
        if (seen.contains(player, Qt::CaseInsensitive))
            return tr("%1 est inscrit deux fois.").arg(player);
        seen << player;
        QVariantMap row{{"name", player}, {"rating", std::clamp(m.captured(2).toInt(), 0, 3500)}};
        if (!team.isEmpty())
            row["team"] = team;
        list << row;
    }
    if (name.simplified().isEmpty())
        return tr("Donnez un nom au tournoi.");
    if (list.size() < 3 || list.size() > 500)
        return tr("Il faut entre 3 et 500 joueurs.");
    const bool robin = system == "robin";
    if (robin && list.size() > 24)
        return tr("Un toutes-rondes se limite à 24 joueurs : choisissez le système suisse.");
    const bool knockout = system == "knockout";
    QVariantMap t{{"name", name.simplified().left(120)},
                  {"system", robin ? "robin" : knockout ? "knockout" : "swiss"},
                  {"players", list},
                  {"date", QDate::currentDate().toString(Qt::ISODate)}};
    if (robin) {
        QVariantList all;
        for (const auto &round : t64::roundRobin(int(list.size())))
            all << QVariant(toVariant(round));
        t["pairings"] = all;
        t["rounds"] = int(all.size());
    } else if (knockout) {
        int depth = 1;
        while ((1 << depth) < list.size())
            ++depth;
        t["rounds"] = depth;
        t["pairings"] = QVariantList{QVariant(toVariant(t64::knockoutRound(entrants(t), {})))};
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
    if (t["system"] == "robin" || pairings.size() >= t["rounds"].toInt())
        return tr("Toutes les rondes sont appariées.");
    if (!pairings.isEmpty() && !complete(pairings.last().toList()))
        return tr("Saisissez d’abord tous les résultats de la ronde %1.").arg(pairings.size());
    if (t["system"] == "knockout")
        pairings << QVariant(toVariant(t64::knockoutRound(entrants(t), rounds(t))));
    else {
        std::vector<int> half, away;
        auto players = t["players"].toList();
        for (int i = 0; i < players.size(); ++i) {
            auto player = players[i].toMap();
            const auto kind = player["away"].toString();
            if (kind == "half")
                half.push_back(i);
            else if (!kind.isEmpty())
                away.push_back(i);
            if (kind == "half" || kind == "zero") { // pour cette ronde seulement
                player.remove("away");
                players[i] = player;
            }
        }
        if (players.size() - qsizetype(half.size() + away.size()) < 2)
            return tr("Il ne reste pas deux joueurs à apparier.");
        pairings << QVariant(toVariant(t64::swissRound(entrants(t), rounds(t), half, away)));
        t["players"] = players;
    }
    t["pairings"] = pairings;
    all[index] = t;
    settings_.setValue("clubTournaments", all);
    emit clubTournamentsChanged();
    return {};
}

void Controller::setClubAway(int index, int player, const QString &kind) {
    auto all = settings_.value("clubTournaments").toList();
    if (index < 0 || index >= all.size())
        return;
    auto t = all[index].toMap();
    auto players = t["players"].toList();
    if (player < 0 || player >= players.size() || t["system"] != "swiss")
        return;
    auto row = players[player].toMap();
    if (QStringList{"half", "zero", "out"}.contains(kind))
        row["away"] = kind;
    else
        row.remove("away");
    players[player] = row;
    t["players"] = players;
    all[index] = t;
    settings_.setValue("clubTournaments", all);
    emit clubTournamentsChanged();
}

QVariantList Controller::clubRanking() const {
    std::vector<t64::ClubEvent> events;
    const auto all = settings_.value("clubTournaments").toList();
    for (auto it = all.crbegin(); it != all.crend(); ++it) // les plus récents sont en tête
        events.push_back({entrants(it->toMap()), rounds(it->toMap())});
    QVariantList out;
    for (const auto &m : t64::clubLadder(events))
        out << QVariantMap{{"rank", out.size() + 1}, {"name", QString::fromStdString(m.name)}, {"rating", int(std::lround(m.rating))},
                           {"start", m.start}, {"change", int(std::lround(m.change))}, {"games", m.games}, {"wins", m.wins},
                           {"draws", m.draws}, {"losses", m.losses}, {"events", m.events}};
    return out;
}

void Controller::setClubResult(int index, int round, int board, double result, bool forfeit) {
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
    if (t["system"] != "robin" && round + 1 < pairings.size())
        return;
    if (t["system"] == "knockout" && result == .5)
        return; // il faut un qualifié : la nulle se départage à la pendule
    game["result"] = result == 1 || result == 0.5 || result == 0 ? result : -1.0;
    game.remove("forfeit");
    if (forfeit && (result == 1 || result == 0))
        game["forfeit"] = true;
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
            if (g["black"].toInt() < 0 || result < 0 || g["forfeit"].toBool())
                continue;
            const auto white = players.value(g["white"].toInt()).toMap(), black = players.value(g["black"].toInt()).toMap();
            const QString score = result == 1 ? "1-0" : result == 0 ? "0-1" : "1/2-1/2";
            pgn += QString("[Event \"%1\"]\n[Site \"?\"]\n[Date \"%2\"]\n[Round \"%3.%4\"]\n[White \"%5\"]\n"
                           "[Black \"%6\"]\n[Result \"%7\"]\n")
                       // En un seul appel : un nom contenant « %3 » serait sinon remplacé à son tour.
                       .arg(esc(t["name"].toString()), date, QString::number(r + 1), QString::number(b + 1),
                            esc(white["name"].toString()), esc(black["name"].toString()), score);
            if (white["rating"].toInt() > 0)
                pgn += QString("[WhiteElo \"%1\"]\n").arg(white["rating"].toInt());
            if (black["rating"].toInt() > 0)
                pgn += QString("[BlackElo \"%1\"]\n").arg(black["rating"].toInt());
            pgn += "\n" + score + "\n\n";
        }
    }
    return pgn;
}

namespace {
void writeFile(const QString &path, const QByteArray &bytes) {
    QSaveFile file(path);
    file.setDirectWriteFallback(path.startsWith("content:")); // Android : pas de fichier voisin temporaire
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        throw std::runtime_error(file.errorString().toStdString());
}
} // namespace

void Controller::exportClubTournament(int index, const QString &url) {
    try {
        const auto pgn = clubPgn(index).toUtf8();
        if (pgn.isEmpty()) {
            emit message(tr("Aucun résultat à exporter pour l’instant."), true);
            return;
        }
        db_->validateOutputPath(localPath(url));
        writeFile(localPath(url), pgn);
        emit message(tr("Résultats du tournoi exportés en PGN."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::playClubGame(int index, int round, int board) {
    const auto all = settings_.value("clubTournaments").toList();
    const auto t = all.value(index).toMap();
    const auto game = t["pairings"].toList().value(round).toList().value(board).toMap();
    if (game.isEmpty() || game["black"].toInt() < 0)
        return;
    const auto players = t["players"].toList();
    const auto white = players.value(game["white"].toInt()).toMap(), black = players.value(game["black"].toInt()).toMap();
    newGame();
    QVariantMap tags{{"Event", t["name"]},
                     {"Date", QDate::currentDate().toString("yyyy.MM.dd")},
                     {"Round", QString("%1.%2").arg(round + 1).arg(board + 1)},
                     {"White", white["name"]},
                     {"Black", black["name"]}};
    if (white["rating"].toInt() > 0)
        tags["WhiteElo"] = white["rating"].toString();
    if (black["rating"].toInt() > 0)
        tags["BlackElo"] = black["rating"].toString();
    setTags(tags);
}

void Controller::linkClubResult() {
    const auto tag = [&](const char *name) {
        const auto it = game_.tags.find(name);
        return it == game_.tags.end() ? QString() : QString::fromStdString(it->second);
    };
    const QHash<QString, double> scores{{"1-0", 1}, {"0-1", 0}, {"1/2-1/2", 0.5}};
    const auto round = tag("Round").split('.');
    if (!scores.contains(tag("Result")) || round.size() != 2)
        return;
    const auto all = settings_.value("clubTournaments").toList();
    for (int i = 0; i < all.size(); ++i) {
        const auto t = all[i].toMap();
        if (t["name"].toString() != tag("Event"))
            continue;
        const int r = round[0].toInt() - 1, b = round[1].toInt() - 1;
        const auto game = t["pairings"].toList().value(r).toList().value(b).toMap();
        const auto players = t["players"].toList();
        if (game.isEmpty() || players.value(game["white"].toInt()).toMap()["name"] != tag("White") ||
            players.value(game["black"].toInt()).toMap()["name"] != tag("Black"))
            continue;
        // Une ronde suisse suivie d'une autre est figée : ne pas annoncer un report qui n'a pas lieu.
        if (t["system"] != "robin" && r + 1 < t["pairings"].toList().size())
            return;
        if (game["result"].toDouble() == scores[tag("Result")])
            return; // déjà inscrit : enregistrer de nouveau ne le redit pas
        setClubResult(i, r, b, scores[tag("Result")]);
        emit message(tr("Résultat reporté dans « %1 », ronde %2.").arg(t["name"].toString(), QString::number(r + 1)));
        return;
    }
}

// TRF16 : colonnes fixes, une ligne 001 par joueur puis un bloc de dix caractères par
// ronde (adversaire, couleur, résultat). Les numéros de départ suivent l'inscription.
QString Controller::clubTrf(int index) const {
    const auto all = settings_.value("clubTournaments").toList();
    if (index < 0 || index >= all.size())
        return {};
    const auto t = all[index].toMap();
    const auto players = t["players"].toList();
    const auto pairings = t["pairings"].toList();
    const auto table = t64::standings(entrants(t), rounds(t));
    QHash<int, std::pair<double, int>> rank;
    for (const auto &s : table)
        rank[s.player] = {s.score, s.rank};
    const auto date = t["date"].toString().replace('-', '/');
    QString out = "012 " + t["name"].toString() + "\n042 " + date + "\n062 " + QString::number(players.size()) +
                  "\n092 " + (t["system"] == "robin" ? "Round robin" : t["system"] == "knockout" ? "Knockout" : "Swiss") + "\nXXR " + t["rounds"].toString() + "\n";
    for (int p = 0; p < players.size(); ++p) {
        const auto player = players[p].toMap();
        // Assemblé bout à bout : un nom contenant « %1 » fausserait des arg() en chaîne.
        QString line = "001 " + QString::number(p + 1).rightJustified(4) + "      " +
                       player["name"].toString().left(33).leftJustified(33) + ' ' +
                       (player["rating"].toInt() > 0 ? player["rating"].toString() : QString()).rightJustified(4);
        line += QString(" %1 %2 %3 %4 %5").arg(QString(), 3).arg(QString(), 11).arg(QString(), 10)
                    .arg(QString::number(rank[p].first, 'f', 1), 4).arg(rank[p].second, 4);
        for (const auto &r : pairings) {
            QString block = "  0000 - Z";
            for (const auto &v : r.toList()) {
                const auto g = v.toMap();
                const int w = g["white"].toInt(), b = g["black"].toInt();
                const double res = g["result"].toDouble();
                if (w == p && b < 0)
                    block = res == .5 ? "  0000 - H" : "  0000 - U"; // demi-point demandé, ou exempt d'office
                else if (w == p || b == p) {
                    const bool white = w == p;
                    const double mine = res < 0 ? -1 : white ? res : 1 - res;
                    block = QString("  %1 %2 %3").arg((white ? b : w) + 1, 4).arg(white ? 'w' : 'b')
                                .arg(mine < 0 ? QChar(' ') : g["forfeit"].toBool() ? QChar(mine == 1 ? '+' : '-') : mine == 1 ? QChar('1') : mine == 0 ? QChar('0') : QChar('='));
                }
            }
            line += block;
        }
        out += line + "\n";
    }
    return out;
}

void Controller::exportClubTrf(int index, const QString &url) {
    try {
        db_->validateOutputPath(localPath(url));
        writeFile(localPath(url), clubTrf(index).toUtf8());
        emit message(tr("Tournoi exporté au format FIDE TRF."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

QVariantList Controller::clubTeams(int index) const {
    const auto t = settings_.value("clubTournaments").toList().value(index).toMap();
    const auto players = t["players"].toList();
    QMap<QString, std::pair<double, int>> teams;
    for (const auto &s : t64::standings(entrants(t), rounds(t))) {
        const auto team = players.value(s.player).toMap()["team"].toString();
        if (team.isEmpty())
            continue;
        teams[team].first += s.score;
        ++teams[team].second;
    }
    QVariantList out;
    for (auto it = teams.cbegin(); it != teams.cend(); ++it)
        out << QVariantMap{{"team", it.key()}, {"score", it->first}, {"players", it->second}};
    std::stable_sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["score"].toDouble() > b.toMap()["score"].toDouble();
    });
    for (int i = 0; i < out.size(); ++i) {
        auto row = out[i].toMap();
        row["rank"] = i + 1;
        out[i] = row;
    }
    return out;
}

QVariantList Controller::clubPlayerHistory(const QString &name) const {
    QVariantList out;
    const auto all = clubTournaments();
    for (int i = 0; i < all.size(); ++i)
        for (const auto &s : clubStandings(i))
            if (s.toMap()["name"].toString().compare(name, Qt::CaseInsensitive) == 0) {
                auto row = s.toMap();
                row["tournament"] = all[i].toMap()["name"];
                row["date"] = all[i].toMap()["date"];
                row["entrants"] = all[i].toMap()["players"].toList().size();
                out << row;
            }
    return out;
}

void Controller::exportClubPdf(int index, int round, const QString &url) {
    try {
        const auto all = settings_.value("clubTournaments").toList();
        if (index < 0 || index >= all.size())
            throw std::runtime_error(tr("Tournoi introuvable.").toStdString());
        const auto t = all[index].toMap();
        const auto players = t["players"].toList();
        const auto name = [&](int i) {
            const auto p = players.value(i).toMap();
            return (p["name"].toString() + (p["rating"].toInt() > 0 ? " (" + p["rating"].toString() + ")" : QString()))
                .toHtmlEscaped();
        };
        const auto score = [](double s) { return QString::number(int(s)) + (s - int(s) > 0 ? "½" : ""); };
        QString html = "<h1>" + t["name"].toString().toHtmlEscaped() + "</h1>";
        const auto games = t["pairings"].toList().value(round).toList();
        if (!games.isEmpty()) {
            html += "<h2>" + tr("Ronde %1").arg(round + 1).toHtmlEscaped() +
                    "</h2><table width='100%' cellpadding='5' border='1' cellspacing='0'><tr><th>" +
                    tr("Éch.").toHtmlEscaped() + "</th><th>" + tr("Blancs").toHtmlEscaped() + "</th><th>" +
                    tr("Résultat").toHtmlEscaped() + "</th><th>" + tr("Noirs").toHtmlEscaped() + "</th></tr>";
            for (int b = 0; b < games.size(); ++b) {
                const auto g = games[b].toMap();
                const double r = g["result"].toDouble();
                const bool bye = g["black"].toInt() < 0;
                html += QString("<tr><td align='center'>%1</td><td>%2</td><td align='center'>%3</td><td>%4</td></tr>")
                            .arg(b + 1)
                            .arg(name(g["white"].toInt()),
                                 bye ? (r == .5 ? "½" : "1") : g["forfeit"].toBool() ? (r == 1 ? "+ / –" : "– / +") : r < 0 ? "" : r == 1 ? "1-0" : r == 0 ? "0-1" : "½-½",
                                 bye ? (r == .5 ? tr("absent") : tr("exempt")).toHtmlEscaped() : name(g["black"].toInt()));
            }
            html += "</table>";
        }
        html += "<h2>" + tr("Classement du tournoi").toHtmlEscaped() +
                "</h2><table width='100%' cellpadding='4' border='1' cellspacing='0'><tr><th>#</th><th>" +
                tr("Joueur").toHtmlEscaped() + "</th><th>" + tr("Points").toHtmlEscaped() +
                "</th><th>Buchholz</th><th>S.-B.</th><th>" + tr("Perf.").toHtmlEscaped() + "</th></tr>";
        for (const auto &v : clubStandings(index)) {
            const auto s = v.toMap();
            html += QString("<tr><td align='center'>%1</td><td>%2</td><td align='center'><b>%3</b></td><td "
                            "align='center'>%4</td><td align='center'>%5</td><td align='center'>%6</td></tr>")
                        .arg(s["rank"].toInt())
                        .arg(s["name"].toString().toHtmlEscaped(), score(s["score"].toDouble()),
                             score(s["buchholz"].toDouble()), QString::number(s["sonneborn"].toDouble(), 'f', 2),
                             s["performance"].toInt() > 0 ? s["performance"].toString() : QString());
        }
        html += "</table>";
        db_->validateOutputPath(localPath(url));
        QSaveFile file(localPath(url));
        file.setDirectWriteFallback(url.startsWith("content:"));
        if (!file.open(QIODevice::WriteOnly))
            throw std::runtime_error(file.errorString().toStdString());
        {
            QPdfWriter writer(&file);
            writer.setResolution(96);
            writer.setPageSize(QPageSize(QPageSize::A4));
            writer.setTitle(t["name"].toString());
            QTextDocument doc;
            doc.setDefaultFont(QFont("DejaVu Sans", 11));
            doc.setHtml(html);
            doc.setPageSize(QSizeF(writer.width(), writer.height()));
            doc.print(&writer);
        }
        if (!file.commit())
            throw std::runtime_error(file.errorString().toStdString());
        emit message(tr("Appariements et classement prêts à imprimer."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
