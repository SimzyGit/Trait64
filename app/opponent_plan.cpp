// SPDX-License-Identifier: AGPL-3.0-or-later
// Le dossier d'un adversaire : ses comptes réunis, vos notes, le plan de partie, et ce qu'il en
// est resté une fois la partie jouée.
#include "controller.h"
#include "move_notation.h"
#include "opening_names.h"
#include "require.h"
using t64::require;

namespace {
constexpr int notebooks = 300; // dossiers gardés, les derniers ouverts d'abord
QString fileKey(const QString &name) { return name.simplified().toLower().left(120); }
} // namespace

QVariantMap Controller::opponentFile(const QString &name) const {
    for (const auto &value : settings_.value("opponentFiles").toList())
        if (const auto file = value.toMap(); file["key"] == fileKey(name))
            return file;
    return {};
}

void Controller::keepOpponentFile(const QVariantMap &change) {
    const auto name = opponent_.value("name").toString();
    if (name.isEmpty())
        return;
    auto files = settings_.value("opponentFiles").toList();
    auto file = opponentFile(name);
    files.removeIf([&](const QVariant &value) { return value.toMap()["key"] == fileKey(name); });
    file["key"] = fileKey(name);
    file.insert(change);
    files.prepend(file);
    settings_.setValue("opponentFiles", files.mid(0, notebooks));
    opponent_["notes"] = file["notes"];
    opponent_["planned"] = file["planned"];
}

// Ses autres comptes, rattachés par vous : rien ne dit que « jean_r » est bien Jean R.
void Controller::gatherAccounts() {
    const auto kept = opponentFile(opponent_.value("name").toString());
    auto names = opponent_.value("names").toStringList();
    const auto accounts = kept["accounts"].toList();
    for (const auto &value : accounts)
        names << value.toMap()["names"].toStringList();
    names.removeDuplicates();
    opponent_.insert({{"names", names}, {"accounts", accounts}, {"notes", kept["notes"]}, {"planned", kept["planned"]}});
}

void Controller::joinOpponentAccount(const QString &site, const QString &query) {
    if (opponent_["status"] != "ready" && opponent_["status"] != "empty")
        return;
    if (busy())
        return fail(std::runtime_error(tr("Un traitement est déjà en cours.").toStdString()));
    joining_ = opponent_;
    joining_["joinSite"] = site;
    joining_["joinQuery"] = query.simplified();
    prepareOpponent(site, query);
    if (opponent_["status"] == "error")
        restoreOpponent();
}

void Controller::restoreOpponent() {
    if (joining_.isEmpty())
        return;
    const auto error = opponent_.value("error").toString();
    opponent_ = std::exchange(joining_, {});
    emit opponentChanged();
    if (!error.isEmpty())
        emit message(error, true);
}

// Le compte cherché est arrivé : il rejoint le dossier ouvert au lieu de le remplacer.
bool Controller::mergeJoined(const QStringList &names) {
    if (joining_.isEmpty())
        return false;
    opponent_ = std::exchange(joining_, {});
    auto accounts = opponent_.value("accounts").toList();
    const QVariantMap added{{"site", opponent_.take("joinSite")}, {"query", opponent_.take("joinQuery")}, {"names", names}};
    accounts.removeIf([&](const QVariant &value) { return value.toMap()["query"] == added["query"] && value.toMap()["site"] == added["site"]; });
    accounts << added;
    keepOpponentFile({{"accounts", accounts}});
    return true;
}

void Controller::dropOpponentAccount(int index) {
    auto accounts = opponent_.value("accounts").toList();
    if (index < 0 || index >= accounts.size())
        return;
    const auto gone = accounts.takeAt(index).toMap()["names"].toStringList();
    auto names = opponent_.value("names").toStringList();
    names.removeIf([&](const QString &name) { return gone.contains(name); });
    if (names.isEmpty())
        names << opponent_.value("name").toString();
    keepOpponentFile({{"accounts", accounts}});
    finishOpponent(opponent_.value("name").toString(), names, opponent_.value("source").toLongLong());
}

void Controller::setOpponentNotes(const QString &text) {
    keepOpponentFile({{"notes", text.left(8000)}});
    emit opponentChanged();
}

void Controller::planOpponent(bool white, const QVariantMap &wanted) {
    if (opponent_["status"] != "ready" && opponent_["status"] != "empty")
        return;
    t64::PrepFilter filter;
    filter.months = std::clamp(wanted["months"].toInt(), 0, 240);
    const auto place = wanted["place"].toString();
    filter.place = place == "board" ? t64::GameSlice::Board : place == "online" ? t64::GameSlice::Online : t64::GameSlice::Anywhere;
    for (const auto &speed : wanted["speeds"].toList())
        filter.speeds << speed.toInt();
    filter.eloMin = wanted["eloMin"].toInt();
    filter.eloMax = wanted["eloMax"].toInt();
    filter.level = std::clamp(wanted["level"].toInt(), 0, 3500);
    filter.recent = wanted.value("recent", true).toBool();
    const auto his = opponent_.value("names").toStringList();
    opponentPlan_["loading"] = true;
    emit opponentPlanChanged();
    readSheet(8, [his, mine = ownNames(), white, filter](t64::Database &db) {
        auto report = db.preparation(his, mine, white, filter, QDate::currentDate());
        report["skills"] = db.sliceReport(his, {});
        report["losses"] = db.lossFindings(his);
        report["wasted"] = db.wastedWins(his, 20);
        return report;
    }, [this, his, white](QVariantMap report) {
        if (his != opponent_.value("names").toStringList()) // un autre joueur a été préparé entre-temps
            return;
        const auto dress = [this](QVariantMap row) {
            const auto sans = row["sans"].toStringList();
            row["line"] = t64::numberedLine("startpos w - - 0 1", sans, frenchNotation(), 40);
            t64::Game game;
            int node = 0;
            QStringList path;
            try {
                for (const auto &san : sans) {
                    node = game.playSan(node, san.toStdString());
                    path << QString::fromStdString(game.nodes[size_t(node)].uci);
                }
            } catch (const std::exception &) {
                // Un coup illisible arrête la ligne ; ce qui précède reste jouable.
            }
            row["fen"] = QString::fromStdString(game.nodes[size_t(node)].fen);
            row["path"] = path;
            row["name"] = t64::openingName(ecoName(row["eco"].toString()), translator_->language());
            return row;
        };
        auto scenarios = report["scenarios"].toList();
        for (auto &value : scenarios)
            value = dress(value.toMap());
        report["scenarios"] = scenarios;
        auto plan = report["plan"].toMap();
        for (auto it = plan.begin(); it != plan.end(); ++it)
            *it = dress(it->toMap());
        report["plan"] = plan;
        for (const auto *side : {"weak", "strong"})
            report[side] = withOpeningNames(report[side].toList());
        auto changes = report["changes"].toList();
        for (auto &value : changes) {
            auto row = value.toMap();
            const auto before = row["before"].toStringList();
            row["line"] = t64::numberedLine("startpos w - - 0 1", before, frenchNotation(), 40);
            for (const auto *move : {"old", "new"})
                row[move] = t64::displaySan(row[move].toString().toStdString(), frenchNotation());
            value = row;
        }
        report["changes"] = changes;
        auto strengths = report["byStrength"].toList();
        for (auto &value : strengths) {
            auto row = value.toMap();
            row["move"] = t64::displaySan(row["move"].toString().toStdString(), frenchNotation());
            value = row;
        }
        report["byStrength"] = strengths;
        report["forWhite"] = white;
        report["loading"] = false;
        opponentPlan_ = report;
        emit opponentPlanChanged();
    });
}

// Le plan choisi, gardé pour le comparer à la partie une fois jouée.
void Controller::keepPlan(bool white, const QStringList &path, const QString &line) {
    keepOpponentFile({{"planned", QVariantMap{{"white", white}, {"path", path}, {"line", line},
                                              {"date", QDate::currentDate().toString("yyyy.MM.dd")}}}});
    emit opponentChanged();
    emit message(tr("Plan gardé. Après la partie, le dossier dira jusqu’où il a tenu."));
}

QVariantMap Controller::planOutcome() const {
    const auto plan = opponent_.value("planned").toMap();
    if (plan.isEmpty())
        return {};
    try {
        const bool white = plan["white"].toBool();
        const auto game = db_->latestDuel(ownNames(), opponent_.value("names").toStringList(), white, plan["date"].toString());
        if (game.isEmpty())
            return {{"waiting", true}};
        const auto played = db_->load(game["id"].toLongLong());
        const auto path = plan["path"].toStringList();
        const auto line = played.mainline();
        qsizetype same = 0;
        while (same < path.size() && size_t(same + 1) < line.size() &&
               QString::fromStdString(played.nodes[size_t(line[size_t(same + 1)])].uci) == path[same])
            ++same;
        QVariantMap out = game;
        out.insert({{"kept", int(same)}, {"planned", int(path.size())}, {"held", same == path.size()},
                    {"mine", (same % 2 == 0) == white}});
        if (same < path.size() && size_t(same + 1) < line.size())
            out["played"] = moveText(played.nodes[size_t(line[size_t(same + 1)])].san);
        return out;
    } catch (const std::exception &e) {
        qWarning("planOutcome : %s", e.what());
        return {};
    }
}

void Controller::reviewOpponent(int games) {
    if (opponent_["status"] == "ready")
        reviewNames(opponent_.value("names").toStringList(), 16, false, std::clamp(games, 5, 200));
}

// Toute la liste d'un tournoi : vingt parties récentes de chacun dans la file, à laisser la nuit.
void Controller::reviewEntrants() {
    try {
        require(!trainingActive(), tr("Terminez l’entraînement avant de lancer un bilan."));
        auto config = analysisConfig(reviewTimeCeiling(14), 14);
        config["multiPV"] = 1;
        require(QFileInfo(config["enginePath"].toString()).isExecutable(), tr("Choisissez un moteur UCI dans les paramètres."));
        int added = 0, players = 0;
        for (const auto &value : entrants_.value("players").toList()) {
            const auto player = value.toMap();
            if (player["games"].toInt() <= 0 || players >= 80)
                continue;
            ++players;
            for (const auto &id : db_->gamesToReviewFor(db_->playerSpellings(player["name"].toString()), 14, 20)) {
                analysisQueue_.enqueue(QString::fromStdString(db_->load(id.toLongLong()).pgn()), config, false, id.toLongLong());
                ++added;
            }
        }
        emit message(added ? counted(tr("%1 partie(s) de %2 inscrit(s) ajoutée(s) à la file d’analyse.").arg(added).arg(players))
                           : tr("Rien de nouveau à analyser chez ces joueurs."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
