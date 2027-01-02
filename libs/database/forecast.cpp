// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce qu'un adversaire jouera probablement contre vous, où il perd plus de points que son Elo
// ne le voudrait, et la ligne qui en profite. Chaque partie n'est lue qu'une fois.
#include "database.h"
#include "rating.h"
#include "writing.h"
#include <QDate>
#include <QRegularExpression>
#include <QSqlQuery>
#include <algorithm>
#include <cmath>
#include <functional>

namespace t64 {
namespace {
constexpr int depth = 12;       // demi-coups suivis
constexpr double branch = .10;  // une suite moins probable ne fait pas un scénario
constexpr double caution = 8;   // parties fictives au niveau attendu : trois gains ne prouvent rien
constexpr double enough = 8;    // en dessous, les habitudes de son niveau complètent

// Des points comparés à ceux que l'écart d'Elo promettait.
struct Tally {
    int games = 0;
    double weight = 0, squares = 0, points = 0, excess = 0;
    void add(double w, double score, double expected) {
        ++games;
        weight += w;
        squares += w * w;
        points += w * score;
        excess += w * (score - expected);
    }
    // Le nombre de parties de même poids qui porteraient autant d'information.
    double effective() const { return squares > 0 ? weight * weight / squares : 0; }
    double gap() const { return weight > 0 ? excess / weight : 0; }
    double prudentGap() const { return gap() * effective() / (effective() + caution); }
    // La demi-largeur de l'intervalle à 90 %, d'après l'écart type d'un résultat de partie.
    double margin() const { return effective() > 0 ? 1.645 * .42 / std::sqrt(effective()) : 1; }
    QVariantMap row() const {
        return {{"games", games}, {"score", weight > 0 ? qRound(100 * points / weight) : -1},
                {"gap", qRound(100 * prudentGap())}, {"margin", qRound(100 * margin())}};
    }
};
struct Step {
    QMap<QString, int> next;
    Tally tally;
    double weight = 0;
    int games = 0;
    // L'ouverture de la majorité de ses parties (vote de Boyer et Moore).
    QString eco;
    int votes = 0;
};
struct Tree {
    std::vector<Step> nodes = std::vector<Step>(1);
    void add(const QStringList &moves, double weight, double score, double expected, const QString &eco) {
        int at = 0;
        for (qsizetype i = 0;; ++i) {
            auto &node = nodes[size_t(at)];
            node.weight += weight;
            ++node.games;
            if (score >= 0)
                node.tally.add(weight, score, expected);
            if (node.votes == 0)
                node.eco = eco;
            node.votes += node.eco == eco ? 1 : -1;
            if (i >= moves.size())
                return;
            int child = node.next.value(moves[i], -1);
            if (child < 0) {
                child = int(nodes.size());
                node.next.insert(moves[i], child);
                nodes.emplace_back(); // « node » n'est plus valable après cette ligne
            }
            at = child;
        }
    }
    const Step *at(int index) const { return index < 0 ? nullptr : &nodes[size_t(index)]; }
};
struct Played {
    bool white = false;
    int own = 0, other = 0, speed = 0;
    double score = -1, expected = .5, weight = 1;
    QDate date;
    QString eco, pgn;
    QStringList moves;
};
double expectation(int own, int other, bool white) {
    const double plain = own > 0 && other > 0 ? 1 / (1 + std::pow(10, std::clamp(other - own, -400, 400) / 400.)) : .5;
    return std::clamp(plain + (white ? .035 : -.035), .02, .98);
}
// Le temps qui lui reste, relevé après chacun de ses coups.
struct Clocks {
    int games = 0, trouble = 0, flagged = 0;
    double atTwenty = 0;
    int measured = 0;
};
void readClocks(const Played &game, Clocks &clocks) {
    static const QRegularExpression stamp("%clk\\s+(\\d+):(\\d+):(\\d+)");
    double first = 0;
    bool low = false;
    int ply = 0;
    for (auto all = stamp.globalMatch(game.pgn); all.hasNext(); ++ply) {
        const auto m = all.next();
        if ((ply % 2 == 0) != game.white)
            continue;
        const double left = m.captured(1).toInt() * 3600 + m.captured(2).toInt() * 60 + m.captured(3).toInt();
        first = std::max(first, left);
        if (ply / 2 < 40 && first > 0 && left < first / 10)
            low = true;
        if (ply / 2 == 19 && first > 0) {
            clocks.atTwenty += left / first;
            ++clocks.measured;
        }
    }
    if (ply < 20)
        return;
    ++clocks.games;
    clocks.trouble += low;
    static const QRegularExpression time("\\[Termination \"[^\"]*(time forfeit|on time)[^\"]*\"\\]", QRegularExpression::CaseInsensitiveOption);
    clocks.flagged += game.score == 0 && time.match(game.pgn.left(2000)).hasMatch();
}
} // namespace

// Les parties d'un joueur que le filtre garde, les plus récentes d'abord.
static std::vector<Played> playedBy(const QSqlDatabase &db, const QStringList &names, const PrepFilter &filter, const QDate &today) {
    std::vector<Played> out;
    if (names.isEmpty())
        return out;
    const QString marks = QStringList(names.size(), "?").join(',');
    QString where;
    if (filter.months > 0)
        where += " AND +g.date>=? AND +g.date<':'";
    const QString online = "(g.site LIKE '%lichess%' OR g.site LIKE '%chess.com%')";
    if (filter.place != GameSlice::Anywhere)
        where += (filter.place == GameSlice::Online ? " AND " : " AND NOT ") + online;
    const auto half = [&](const char *mine, const char *theirs, int white) {
        return QString("SELECT %1,g.%2_elo,g.%3_elo,g.result,g.date,g.eco,g.event,g.pgn,g.id FROM games g WHERE +g.deleted=0 AND "
                       "g.%2 COLLATE NOCASE IN (%4)%5").arg(white).arg(QLatin1String(mine), QLatin1String(theirs), marks, where);
    };
    QSqlQuery q(db);
    q.setForwardOnly(true);
    q.prepare(half("white", "black", 1) + " UNION ALL " + half("black", "white", 0) + " ORDER BY 5 DESC,9 DESC LIMIT 20000");
    for (int side = 0; side < 2; ++side) {
        for (const auto &name : names)
            q.addBindValue(name);
        if (filter.months > 0)
            q.addBindValue(today.addMonths(-filter.months).toString("yyyy.MM.dd"));
    }
    run(q);
    int clocked = 0;
    while (q.next()) {
        Played game;
        game.white = q.value(0).toBool();
        game.own = q.value(1).toInt();
        game.other = q.value(2).toInt();
        if ((filter.eloMin > 0 && game.other < filter.eloMin) || (filter.eloMax > 0 && (game.other <= 0 || game.other > filter.eloMax)))
            continue;
        game.pgn = q.value(7).toString();
        game.speed = gameSpeed(q.value(6).toString(), game.pgn.left(900));
        if (!filter.speeds.isEmpty() && !filter.speeds.contains(game.speed))
            continue;
        game.moves = Database::openingMoves(game.pgn, depth);
        if (game.moves.isEmpty())
            continue;
        const auto result = q.value(3).toString();
        game.score = result == "1/2-1/2" ? .5 : result == "1-0" ? game.white : result == "0-1" ? !game.white : -1;
        game.expected = expectation(game.own, game.other, game.white);
        const auto date = q.value(4).toString();
        game.date = QDate::fromString(date.contains('?') ? date.left(4) + ".07.01" : date.left(10), "yyyy.MM.dd");
        // Une partie d'un an pèse moitié moins ; une partie sans date compte pour trois ans.
        if (filter.recent)
            game.weight = std::pow(.5, game.date.isValid() ? std::max<qint64>(0, game.date.daysTo(today)) / 365. : 3);
        game.eco = q.value(5).toString().left(3);
        // Le texte ne resservira que pour les pendules : vingt mille parties entières pèsent lourd.
        if (clocked < 200 && game.speed != Correspondence && game.pgn.contains("%clk"))
            ++clocked;
        else
            game.pgn.clear();
        out.push_back(std::move(game));
    }
    return out;
}

// Ce que jouent les joueurs de ce niveau, quand ses parties ne suffisent pas.
static void addCrowd(const QSqlDatabase &db, Tree &tree, bool white, int elo) {
    QSqlQuery q(db);
    q.setForwardOnly(true);
    // Les dernières parties d'abord, par la clé : sur des millions de parties, on n'en lit que le bout.
    q.prepare(QString("SELECT result,eco,white_elo,black_elo,substr(pgn,1,6000) FROM games WHERE id>(SELECT MAX(id)-60000 FROM games) AND "
                      "+deleted=0 AND %1_elo BETWEEN ? AND ? ORDER BY id DESC LIMIT 1500").arg(white ? "white" : "black"));
    q.addBindValue(elo - 120);
    q.addBindValue(elo + 120);
    run(q);
    struct Row {
        QStringList moves;
        double score, expected;
        QString eco;
    };
    std::vector<Row> rows;
    while (q.next()) {
        const auto result = q.value(0).toString();
        const int w = q.value(2).toInt(), b = q.value(3).toInt();
        rows.push_back({Database::openingMoves(q.value(4).toString(), depth),
                        result == "1/2-1/2" ? .5 : result == "1-0" ? white : result == "0-1" ? !white : -1,
                        expectation(white ? w : b, white ? b : w, white), q.value(1).toString().left(3)});
    }
    for (const auto &row : rows)
        if (!row.moves.isEmpty()) // la foule entière ne vaut que quelques parties de lui
            tree.add(row.moves, 4. / double(rows.size()), row.score, row.expected, row.eco);
}

QVariantMap Database::preparation(const QStringList &his, const QStringList &mine, bool white, const PrepFilter &filter, const QDate &today) const {
    const auto games = playedBy(db_, his, filter, today);
    PrepFilter usual; // vos parties, elles, comptent toutes
    usual.recent = filter.recent;
    const auto own = playedBy(db_, mine, usual, today);
    Tree opponent, self;
    QMap<std::pair<bool, QString>, Tally> openings;
    QMap<int, Tally> speeds;
    Tally colours[2], strengths[3];
    QMap<QString, int> firsts[3];
    for (const auto &game : games) {
        if (game.white != white)
            opponent.add(game.moves, game.weight, game.score, game.expected, game.eco);
        // Selon la force de l'autre : son choix, à son premier coup de cette couleur.
        const int strength = !game.own || !game.other ? -1 : game.other > game.own + 100 ? 2 : game.other < game.own - 100 ? 0 : 1;
        if (strength >= 0 && game.white != white && game.moves.size() > (game.white ? 0 : 1))
            ++firsts[strength][game.white ? "1." + game.moves[0] : "1." + game.moves[0] + " " + game.moves[1]];
        if (game.score < 0)
            continue;
        if (!game.eco.isEmpty())
            openings[std::pair(game.white, game.eco)].add(game.weight, game.score, game.expected);
        colours[game.white].add(game.weight, game.score, game.expected);
        speeds[game.speed].add(game.weight, game.score, game.expected);
        if (strength >= 0 && game.white != white)
            strengths[strength].add(game.weight, game.score, game.expected);
    }
    for (const auto &game : own)
        if (game.white == white)
            self.add(game.moves, game.weight, game.score, game.expected, game.eco);
    const int sure = opponent.nodes[0].games;
    int level = filter.level;
    if (!level)
        for (const auto &game : games)
            if (game.own > 0) {
                level = game.own;
                break;
            }
    const bool crowd = opponent.nodes[0].tally.effective() < enough && level > 0;
    if (crowd)
        addCrowd(db_, opponent, !white, level);

    // Les deux arbres descendus ensemble : vos choix d'un côté, les siens de l'autre.
    struct Leaf {
        QStringList sans;
        double chance;
        int his, mine;
    };
    std::vector<Leaf> leaves;
    double followed = 0;
    std::function<void(int, int, double, QStringList)> walk = [&](int hisAt, int mineAt, double chance, QStringList sans) {
        const auto *h = opponent.at(hisAt), *m = self.at(mineAt);
        const bool myTurn = (sans.size() % 2 == 0) == white;
        QHash<QString, double> shares;
        // À votre tour, vos habitudes, mêlées à ce qu'il rencontre tant que vous avez peu joué.
        if (const double habit = myTurn && m ? m->weight : 0, met = h ? h->weight : 0; h && sans.size() < depth && met > 0) {
            const double trust = habit / (habit + 2);
            if (trust > 0)
                for (auto it = m->next.cbegin(); it != m->next.cend(); ++it)
                    shares[it.key()] += trust * self.nodes[size_t(*it)].weight / habit;
            for (auto it = h->next.cbegin(); it != h->next.cend(); ++it)
                shares[it.key()] += (1 - trust) * opponent.nodes[size_t(*it)].weight / met;
        }
        bool deeper = false;
        for (auto it = shares.cbegin(); it != shares.cend(); ++it) {
            const int nextHis = h->next.value(it.key(), -1);
            if (chance * *it < branch || (!crowd && (nextHis < 0 || opponent.nodes[size_t(nextHis)].games < 2)))
                continue;
            deeper = true;
            walk(nextHis, m ? m->next.value(it.key(), -1) : -1, chance * *it, sans + QStringList{it.key()});
        }
        if (!deeper && !sans.isEmpty()) {
            leaves.push_back({sans, chance, hisAt, mineAt});
            followed += chance;
        }
    };
    walk(0, self.nodes[0].games ? 0 : -1, 1, {});
    std::stable_sort(leaves.begin(), leaves.end(), [](const Leaf &a, const Leaf &b) { return a.chance > b.chance; });
    QVariantList scenarios;
    for (const auto &leaf : leaves) {
        if (scenarios.size() >= 5)
            break;
        QVariantMap row{{"sans", leaf.sans}, {"chance", qRound(100 * leaf.chance)}};
        const auto *h = opponent.at(leaf.his), *m = self.at(leaf.mine);
        row["eco"] = h && !h->eco.isEmpty() ? h->eco : m ? m->eco : QString();
        if (h)
            row["his"] = h->tally.row();
        if (m)
            row["mine"] = m->tally.row();
        scenarios << row;
    }

    // Le plan : à votre tour, le coup qui rapporte le plus d'après vos résultats et les siens ;
    // au sien, tous ses coups comptent selon leur fréquence.
    const auto worth = [&](const Step *h, const Step *m) { return (m ? m->tally.prudentGap() : 0) - (h ? h->tally.prudentGap() : 0); };
    std::function<double(int, int, int)> value = [&](int hisAt, int mineAt, int ply) -> double {
        const auto *h = opponent.at(hisAt), *m = self.at(mineAt);
        const double here = worth(h, m);
        if (!h || ply >= depth || h->weight <= 0)
            return here;
        const bool myTurn = (ply % 2 == 0) == white;
        double best = -2, sum = 0, covered = 0;
        for (auto it = h->next.cbegin(); it != h->next.cend(); ++it) {
            const auto &child = opponent.nodes[size_t(*it)];
            const double share = child.weight / h->weight;
            const int next = m ? m->next.value(it.key(), -1) : -1;
            if (myTurn ? (next < 0 && self.nodes[0].games) || child.games < 3 : share < .1)
                continue;
            const double v = value(*it, next, ply + 1);
            best = std::max(best, v);
            sum += share * v;
            covered += share;
        }
        return myTurn ? (best > -2 ? best : here) : sum + (1 - covered) * here;
    };
    struct Choice {
        QString san;
        double value;
        int his, mine;
    };
    const auto choices = [&](int hisAt, int mineAt, int ply) {
        std::vector<Choice> out;
        const auto *h = opponent.at(hisAt), *m = self.at(mineAt);
        if (h)
            for (auto it = h->next.cbegin(); it != h->next.cend(); ++it) {
                const int next = m ? m->next.value(it.key(), -1) : -1;
                if (opponent.nodes[size_t(*it)].games >= 3 && (next >= 0 || !self.nodes[0].games))
                    out.push_back({it.key(), value(*it, next, ply + 1), *it, next});
            }
        std::sort(out.begin(), out.end(), [](const Choice &a, const Choice &b) { return a.value > b.value; });
        return out;
    };
    const auto follow = [&](int hisAt, int mineAt, QStringList sans, std::pair<int, int> *fork, QStringList *before) {
        while (sans.size() < depth) {
            const auto *h = opponent.at(hisAt);
            if (!h)
                break;
            if ((sans.size() % 2 == 0) == white) {
                const auto options = choices(hisAt, mineAt, int(sans.size()));
                if (options.empty())
                    break;
                if (fork && fork->first < 0 && options.size() > 1) {
                    *fork = {hisAt, mineAt};
                    *before = sans;
                }
                hisAt = options.front().his, mineAt = options.front().mine;
                sans << options.front().san;
            } else {
                const auto likely = std::max_element(h->next.cbegin(), h->next.cend(), [&](int a, int b) {
                    return opponent.nodes[size_t(a)].weight < opponent.nodes[size_t(b)].weight;
                });
                if (likely == h->next.cend() || opponent.nodes[size_t(*likely)].games < 2)
                    break;
                const auto *m = self.at(mineAt);
                sans << likely.key();
                mineAt = m ? m->next.value(likely.key(), -1) : -1;
                hisAt = *likely;
            }
        }
        QVariantMap row{{"sans", sans}};
        const auto *h = opponent.at(hisAt), *m = self.at(mineAt);
        if (h) {
            row["his"] = h->tally.row();
            row["eco"] = h->eco;
        }
        if (m)
            row["mine"] = m->tally.row();
        return row;
    };
    QVariantMap plan;
    std::pair<int, int> fork{-1, -1};
    QStringList before;
    if (sure >= 3) {
        if (const auto main = follow(0, self.nodes[0].games ? 0 : -1, {}, &fork, &before); main["sans"].toStringList().size() >= 2)
            plan["main"] = main;
        if (fork.first >= 0) {
            const auto options = choices(fork.first, fork.second, int(before.size()));
            plan["backup"] = follow(options[1].his, options[1].mine, before + QStringList{options[1].san}, nullptr, nullptr);
            // À éviter : ce que vous jouez d'ordinaire et qui lui réussit nettement.
            if (const auto &worst = options.back(); options.size() > 2 && worst.value < -.03)
                plan["avoid"] = QVariantMap{{"sans", before + QStringList{worst.san}}, {"loss", qRound(-100 * worst.value)}};
        }
    }

    QVariantList weak, strong;
    for (auto it = openings.cbegin(); it != openings.cend(); ++it) {
        if (it->games < 4 || std::abs(it->prudentGap()) < .04)
            continue;
        auto row = it->row();
        row["white"] = it.key().first;
        row["eco"] = it.key().second;
        row["sure"] = std::abs(it->gap()) > it->margin();
        (it->prudentGap() < 0 ? weak : strong) << row;
    }
    const auto byGap = [](const QVariant &a, const QVariant &b) { return std::abs(a.toMap()["gap"].toInt()) > std::abs(b.toMap()["gap"].toInt()); };
    std::stable_sort(weak.begin(), weak.end(), byGap);
    std::stable_sort(strong.begin(), strong.end(), byGap);

    // Ses changements : le même carrefour, avant et pendant les huit derniers mois.
    QVariantList changes;
    {
        const QDate turn = today.addMonths(-8);
        QMap<QString, std::pair<QMap<QString, int>, QMap<QString, int>>> forks;
        for (const auto &game : games)
            for (qsizetype ply = game.white ? 0 : 1; ply < std::min<qsizetype>(6, game.moves.size()) && game.date.isValid(); ply += 2) {
                auto &spot = forks[(game.white ? "w " : "b ") + game.moves.mid(0, ply).join(' ')];
                ++(game.date < turn ? spot.first : spot.second)[game.moves[ply]];
            }
        const auto total = [](const QMap<QString, int> &all) {
            int sum = 0;
            for (const int n : all)
                sum += n;
            return sum;
        };
        for (auto it = forks.cbegin(); it != forks.cend(); ++it) {
            const int then = total(it->first), now = total(it->second);
            if (then < 6 || now < 4)
                continue;
            const auto favourite = [](const QMap<QString, int> &all) { return std::max_element(all.cbegin(), all.cend()).key(); };
            const auto old = favourite(it->first), fresh = favourite(it->second);
            const double oldShare = double(it->first[old]) / then, left = double(it->second.value(old)) / now,
                         freshShare = double(it->second[fresh]) / now;
            if (old == fresh || oldShare < .5 || left > .25 || freshShare < .5)
                continue;
            const auto line = it.key().mid(2);
            changes << QVariantMap{{"white", it.key().startsWith('w')},
                                   {"before", line.isEmpty() ? QStringList() : line.split(' ')},
                                   {"old", old}, {"new", fresh}, {"games", now},
                                   {"oldShare", qRound(100 * oldShare)}, {"newShare", qRound(100 * freshShare)}};
        }
        std::stable_sort(changes.begin(), changes.end(), [](const QVariant &a, const QVariant &b) { return a.toMap()["games"].toInt() > b.toMap()["games"].toInt(); });
    }
    QVariantList byStrength;
    for (int i = 0; i < 3; ++i) {
        if (strengths[i].games < 3 || firsts[i].isEmpty())
            continue;
        auto row = strengths[i].row();
        const auto top = std::max_element(firsts[i].cbegin(), firsts[i].cend());
        int all = 0;
        for (const int n : firsts[i])
            all += n;
        row.insert({{"kind", i}, {"move", top.key()}, {"share", qRound(100. * *top / all)}});
        byStrength << row;
    }
    QVariantList bySpeed;
    for (auto it = speeds.cbegin(); it != speeds.cend(); ++it)
        if (it->games >= 3) {
            auto row = it->row();
            row["speed"] = it.key();
            bySpeed << row;
        }

    // La forme : ses dix dernières parties finies. La pendule : celles qui portent les temps.
    QVariantMap form;
    Clocks clocks;
    {
        std::vector<RatedGame> last;
        QVariantList results;
        double points = 0;
        for (const auto &game : games) {
            if (!game.pgn.isEmpty())
                readClocks(game, clocks);
            if (game.score < 0 || results.size() >= 10)
                continue;
            results << game.score;
            points += game.score;
            last.push_back({game.other, game.score, {}, {}});
        }
        if (!results.isEmpty())
            form = {{"results", results}, {"points", points}, {"performance", performance(last).rating}};
    }
    QVariantMap clock;
    if (clocks.games >= 5)
        clock = {{"games", clocks.games}, {"trouble", qRound(100. * clocks.trouble / clocks.games)},
                 {"flagged", qRound(100. * clocks.flagged / clocks.games)},
                 {"left", clocks.measured ? qRound(100 * clocks.atTwenty / clocks.measured) : -1}};
    return {{"games", int(games.size())}, {"colourGames", sure}, {"level", level}, {"crowd", crowd},
            {"followed", qRound(100 * std::min(1., followed))}, {"mineGames", self.nodes[0].games},
            // 0 : trop peu pour conclure ; 1 : à prendre avec prudence ; 2 : solide.
            {"trust", sure < 5 ? 0 : sure < 25 ? 1 : 2},
            {"scenarios", scenarios}, {"plan", plan}, {"weak", weak.mid(0, 8)}, {"strong", strong.mid(0, 5)},
            {"changes", changes.mid(0, 4)}, {"byStrength", byStrength}, {"bySpeed", bySpeed},
            {"white", colours[1].row()}, {"black", colours[0].row()}, {"form", form}, {"clock", clock}};
}
} // namespace t64
