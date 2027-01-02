// SPDX-License-Identifier: AGPL-3.0-or-later
// La fiche FIDE d'un joueur : ses tournois classés, même jamais retransmis, le relevé de
// chaque mois, l'adversaire qu'on prépare, et le calculateur Elo.
#include "controller.h"
#include "crosstable.h"
#include "names.h"
#include "rating.h"
#include "replies.h"
#include "require.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSaveFile>
#include <QTimer>
#include <QUrlQuery>
#include <algorithm>
#include <cmath>
using t64::require;

namespace {
QVariantMap readFideRecord(const QString &path) {
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly) || file.size() > 32 * 1024 * 1024)
        return {};
    return QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
}
bool saveFideRecord(const QString &path, const QVariantMap &record, QString &error) {
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile file(path);
    const auto bytes = QJsonDocument(QJsonObject::fromVariantMap(record)).toJson(QJsonDocument::Compact);
    if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit())
        return true;
    error = file.errorString();
    return false;
}
QVariantList recordEvents(const QVariantMap &record) {
    QVariantList events;
    const auto sheets = record["events"].toMap();
    for (const auto &sheet : sheets)
        events += sheet.toList();
    return events;
}
std::vector<t64::LogGame> ratedGames(const t64::Database &db, const QStringList &names, const QVariantMap &record) {
    return t64::withOfficialGames(db.boardGames(names), recordEvents(record));
}
QString today() {
    return QDate::currentDate().toString("yyyy.MM.dd");
}
// Ses classements d'une cadence, mois par mois, pour la courbe de sa carrière.
QVariantList career(const QVariantMap &record, int speed) {
    static const char *const keys[] = {"standard", "rapid", "blitz"};
    QVariantList out;
    for (const auto &row : record["ratings"].toList())
        if (const auto month = row.toMap(); month.contains(keys[speed]))
            out << QVariantMap{{"month", month["month"]}, {"rating", month[keys[speed]]}};
    return out;
}
// Faut-il relire cette fiche ? Une fois par mois, et chaque jour tant que la liste du mois
// n'est pas encore parue.
bool recordDue(const QVariantMap &record) {
    const auto now = QDate::currentDate();
    const auto read = QDate::fromString(record["updated"].toString(), Qt::ISODate);
    const auto months = record["ratings"].toList();
    const auto published = months.isEmpty() ? QString() : months.last().toMap()["month"].toString();
    return !read.isValid() || read < QDate(now.year(), now.month(), 1) || (read < now && published < now.toString("yyyy-MM"));
}
} // namespace

QString Controller::fideRecordPath(int profileIndex) const {
    const auto id = profiles().value(profileIndex).toMap()["fideId"].toString();
    return t64::FideList::validId(id) ? dataPath_ + "/fide/" + id + ".json" : QString();
}
void Controller::fetchFideRecord(int profileIndex) {
    readRecord(profileIndex, false);
}
void Controller::readRecord(int profileIndex, bool quiet) {
    try {
        const auto path = fideRecordPath(profileIndex);
        require(!path.isEmpty(), "Renseignez d’abord l’identifiant FIDE de ce profil.");
        if (fideRecord_ && fideRecord_->busy())
            return;
        if (!fideRecord_)
            fideRecord_ = new t64::FideRecord(this);
        fideRecord_->disconnect(this);
        const auto state = [this, profileIndex](bool busy, int done, int count) {
            fideRecordState_ = {{"busy", busy}, {"profile", profileIndex}, {"done", done}, {"count", count}};
            emit fideRecordChanged();
        };
        connect(fideRecord_, &t64::FideRecord::progress, this, [state](int done, int count) { state(true, done, count); });
        connect(fideRecord_, &t64::FideRecord::failed, this, [this, state, quiet](const QString &text) {
            state(false, 0, 0);
            if (!text.isEmpty() && !quiet)
                emit message(text, true);
            if (quiet)
                QTimer::singleShot(2000, this, &Controller::checkFideRecords); // la fiche suivante
        });
        const auto known = readFideRecord(path);
        connect(fideRecord_, &t64::FideRecord::finished, this, [this, state, path, quiet, known](const QVariantMap &record, int missed) {
            QString error;
            const bool saved = saveFideRecord(path, record, error);
            adoptRatings(QFileInfo(path).baseName(), record);
            state(false, 0, 0);
            const auto sheet = t64::latestSheet(record);
            if (!saved)
                emit message(error, true);
            else if (missed && !fideRecordStopped_ && !quiet)
                emit message(tr("Fiches FIDE sans réponse : %1. Relancez pour compléter.").arg(missed), true);
            else if (record["events"].toMap().isEmpty() && !missed && !quiet)
                emit message(tr("La FIDE ne donne aucune partie classée pour ce joueur."));
            else if (quiet && sheet["month"] != t64::latestSheet(known)["month"])
                emit message(sheetSummary(sheet));
            if (quiet)
                QTimer::singleShot(2000, this, &Controller::checkFideRecords);
        });
        fideRecordStopped_ = false;
        refreshNational(profileIndex);
        fideRecord_->fetch(QFileInfo(path).baseName(), known, QDate::currentDate());
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::cancelFideRecord() {
    fideRecordStopped_ = true;
    if (fideRecord_)
        fideRecord_->cancel();
}
QVariantMap Controller::lastSheet(int profileIndex) const {
    return t64::latestSheet(readFideRecord(fideRecordPath(profileIndex)));
}
QString Controller::sheetSummary(const QVariantMap &sheet) const {
    const QStringList speeds{tr("classique"), tr("rapide"), tr("blitz")};
    QStringList parts;
    for (const auto &value : sheet["rows"].toList()) {
        const auto row = value.toMap();
        const double change = row["change"].toDouble();
        parts << QString("%1 %2%3 (%4)").arg(speeds.value(row["speed"].toInt()), change > 0 ? "+" : change < 0 ? "−" : "",
                                             QLocale().toString(std::abs(change), 'f', 1), row["games"].toString());
    }
    const auto month = QLocale().toString(QDate::fromString(sheet["month"].toString(), Qt::ISODate), "MMMM yyyy");
    return tr("Fiche FIDE, %1 : %2.").arg(month, parts.join(", "));
}
// Les classements du profil suivent la dernière liste parue, sans télécharger les listes entières.
void Controller::adoptRatings(const QString &fideId, const QVariantMap &record) {
    const auto months = record["ratings"].toList();
    if (months.isEmpty())
        return;
    const auto latest = months.last().toMap();
    auto list = settings_.value("profiles").toList();
    bool changed = false;
    for (auto &value : list) {
        auto profile = value.toMap();
        if (profile["fideId"].toString() != fideId)
            continue;
        for (const auto &[key, field] : {std::pair{"standard", "fideStandard"}, {"rapid", "fideRapid"}, {"blitz", "fideBlitz"}})
            if (latest.contains(key) && (profile[field] != latest[key] || profile[QString(field) + "Stale"].toBool())) {
                profile[field] = latest[key];
                profile[QString(field) + "Stale"] = false;
                changed = true;
            }
        value = profile;
    }
    if (changed) {
        settings_.setValue("profiles", list);
        emit profilesChanged();
    }
}
void Controller::checkFideRecords() {
    if (!settings_.value("fideMonthly", false).toBool() || (fideRecord_ && fideRecord_->busy()))
        return;
    const auto today = QDate::currentDate();
    for (int i = 0, count = int(profiles().size()); i < count; ++i) {
        const auto path = fideRecordPath(i);
        // Une seule tentative par jour et par fiche : un site en panne n'est pas harcelé.
        if (path.isEmpty() || fideChecked_.value(path) == today || !recordDue(readFideRecord(path)))
            continue;
        fideChecked_[path] = today;
        readRecord(i, true);
        return;
    }
}
void Controller::searchNational(const QString &federation, const QString &text) {
    if (!national_) {
        national_ = new t64::NationalRating(this);
        connect(national_, &t64::NationalRating::found, this, [this](const QVariantList &players) {
            emit nationalFound(players, players.isEmpty() ? tr("Aucun joueur trouvé.") : QString());
        });
        connect(national_, &t64::NationalRating::failed, this, [this](const QString &error) { emit nationalFound({}, error); });
    }
    national_->search(federation == "USCF" ? "USCF" : "FFE", text);
}
void Controller::setNational(int profileIndex, const QVariantMap &player) {
    auto list = settings_.value("profiles").toList();
    if (profileIndex < 0 || profileIndex >= list.size())
        return;
    auto profile = list[profileIndex].toMap();
    profile.remove("national");
    if (player["id"].toString().toLongLong() > 0) {
        QVariantMap kept{{"updated", QDate::currentDate().toString(Qt::ISODate)}};
        for (const auto *key : {"federation", "id", "name", "standard", "rapid", "blitz"})
            kept[key] = player[key].toString().left(120);
        profile["national"] = kept;
        // La courbe nationale s'allonge d'elle-même à chaque relevé.
        if (const int rating = kept["standard"].toString().section(' ', 0, 0).toInt(); rating > 0 && profile.contains("nationalHistory")) {
            auto history = profile["nationalHistory"].toList();
            const auto month = QDate::currentDate().toString("yyyy-MM");
            history.removeIf([&](const QVariant &row) { return row.toMap()["month"] == month; });
            history << QVariantMap{{"month", month}, {"rating", rating}};
            profile["nationalHistory"] = history;
        }
    }
    list[profileIndex] = profile;
    settings_.setValue("profiles", list);
    emit profilesChanged();
}
void Controller::refreshNational(int profileIndex) {
    const auto known = profiles().value(profileIndex).toMap()["national"].toMap();
    if (known.isEmpty() || known["updated"] == QDate::currentDate().toString(Qt::ISODate))
        return;
    if (!nationalRefresh_)
        nationalRefresh_ = new t64::NationalRating(this);
    nationalRefresh_->disconnect(this);
    connect(nationalRefresh_, &t64::NationalRating::found, this, [this, profileIndex, known](const QVariantList &players) {
        // Le profil a pu changer de place pendant la réponse.
        if (!players.isEmpty() && profiles().value(profileIndex).toMap()["national"].toMap()["id"] == known["id"])
            setNational(profileIndex, players.first().toMap());
    });
    nationalRefresh_->read(known["federation"].toString(), known["id"].toString());
}
void Controller::requestTournaments(int profileIndex) {
    readSheet(0, [names = profileNames(profileIndex), record = fideRecordPath(profileIndex),
                  federation = profiles().value(profileIndex).toMap()["fideCountry"].toString()](t64::Database &db) {
        return QVariantMap{{"events", t64::tournamentLog(ratedGames(db, names, readFideRecord(record)), federation)}};
    }, [this, profileIndex](const QVariantMap &log) { emit tournamentsReady(profileIndex, log["events"].toList()); });
}
void Controller::requestPerformances(int profileIndex, int speed) {
    const auto profile = profiles().value(profileIndex).toMap();
    static const char *const published[] = {"fideStandard", "fideRapid", "fideBlitz"};
    const QList<int> current{profile[published[0]].toInt(), profile[published[1]].toInt(), profile[published[2]].toInt()};
    readSheet(1, [names = profileNames(profileIndex), record = fideRecordPath(profileIndex), speed, current, national = profile["nationalHistory"].toList()](t64::Database &db) {
        const auto known = readFideRecord(record);
        auto report = t64::performanceReport(ratedGames(db, names, known), today(), speed);
        report["updated"] = known["updated"];
        const int shown = report["speed"].toInt();
        const auto months = career(known, shown);
        report["career"] = months;
        if (shown == 0)
            report["national"] = national;
        // L'Elo au jour le jour : celui de la dernière liste, plus ce que les tournois finis
        // depuis ont fait gagner ou perdre. Une liste compte jusqu'à la veille de sa parution.
        const auto last = months.isEmpty() ? QVariantMap() : months.last().toMap();
        const int rating = last.isEmpty() ? current.value(shown) : last["rating"].toInt();
        const auto since = last.isEmpty() ? today().left(7) + ".01" : last["month"].toString().replace('-', '.') + ".01";
        double change = 0;
        int games = 0;
        for (const auto &value : report["curve"].toList())
            if (const auto event = value.toMap(); event["date"].toString() >= since) {
                change += event["change"].toDouble();
                games += event["games"].toInt();
            }
        if (rating > 0)
            report["live"] = QVariantMap{{"rating", rating + int(std::lround(change))}, {"published", rating}, {"change", change}, {"games", games}};
        return report;
    }, [this, profileIndex](const QVariantMap &report) { emit performancesReady(profileIndex, report); });
}

void Controller::setOpponentRecord(const QVariantMap &state) {
    opponentRecord_ = state;
    emit opponentRecordChanged();
}
void Controller::fetchOpponentRecord() {
    const auto name = opponent_.value("name").toString();
    if (opponent_["status"] != "ready" && opponent_["status"] != "empty")
        return;
    if (const auto id = opponent_.value("fideId").toString(); !id.isEmpty()) {
        readOpponentRecord(id);
        return;
    }
    // Sans identifiant, celui du joueur de ce nom ; entre homonymes, le plus proche de son
    // Elo dans la bibliothèque.
    setOpponentRecord({{"status", "searching"}, {"name", name}});
    if (!opponentNetwork_)
        opponentNetwork_ = new QNetworkAccessManager(this);
    QUrl url("https://lichess.org/api/fide/player");
    url.setQuery(QUrlQuery{{"q", QString(name).replace(',', ' ').simplified()}});
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "Trait64 (https://github.com/SimzyGit/Trait64)");
    request.setTransferTimeout(20000);
    auto *reply = opponentNetwork_->get(request);
    t64::limitReply(reply, 4 * 1024 * 1024);
    connect(reply, &QNetworkReply::finished, this, [this, reply, name] {
        reply->deleteLater();
        if (opponentRecord_["name"] != name || opponent_["name"] != name) // un autre joueur entre-temps
            return;
        if (reply->error() != QNetworkReply::NoError) {
            setOpponentRecord({{"status", "error"}, {"name", name}, {"error", reply->errorString()}});
            return;
        }
        int elo = 0;
        try {
            elo = db_->recentRating(opponent_.value("names").toStringList());
        } catch (const std::exception &) {
            // Sans Elo connu, le premier du bon nom.
        }
        QVariantMap best;
        int gap = INT_MAX;
        for (const auto &value : t64::FideList::parseSearch(reply->readAll())) {
            const auto player = value.toMap();
            const int distance = elo ? std::abs(player["standard"].toInt() - elo) : 0;
            if (t64::nameKey(player["name"].toString(), true) == t64::nameKey(name, true) && distance < gap)
                best = player, gap = distance;
        }
        if (best.isEmpty())
            setOpponentRecord({{"status", "error"}, {"name", name}, {"error", tr("Aucun joueur de ce nom dans les listes de la FIDE.")}});
        else
            readOpponentRecord(best["id"].toString());
    });
}
void Controller::readOpponentRecord(const QString &fideId) {
    if (!t64::FideList::validId(fideId))
        return;
    if (!opponentSheets_)
        opponentSheets_ = new t64::FideRecord(this);
    opponentSheets_->disconnect(this);
    opponentSheets_->cancel();
    const auto path = dataPath_ + "/fide/" + fideId + ".json";
    const auto name = opponent_.value("name").toString();
    connect(opponentSheets_, &t64::FideRecord::progress, this, [this, name](int done, int count) {
        setOpponentRecord({{"status", "reading"}, {"name", name}, {"done", done}, {"count", count}});
    });
    connect(opponentSheets_, &t64::FideRecord::failed, this, [this, name](const QString &text) {
        setOpponentRecord({{"status", "error"}, {"name", name}, {"error", text}});
    });
    connect(opponentSheets_, &t64::FideRecord::finished, this, [this, name, path, fideId](const QVariantMap &record, int) {
        QString error;
        if (!saveFideRecord(path, record, error))
            qWarning("fiche FIDE : %s", qPrintable(error));
        opponentGames_ = t64::withOfficialGames({}, recordEvents(record));
        opponentCareer_ = record;
        setOpponentRecord({{"status", "ready"}, {"name", name}, {"id", fideId}, {"events", t64::tournamentLog(opponentGames_).mid(0, 30)}});
    });
    opponentSheets_->fetch(fideId, readFideRecord(path), QDate::currentDate(), 24);
}
QVariantMap Controller::opponentPerformances(int speed) const {
    auto report = t64::performanceReport(opponentGames_, today(), speed);
    report["career"] = career(opponentCareer_, report["speed"].toInt());
    return report;
}

QVariantMap Controller::ratingGoal(int rating, int target, int opponent, int games, int k) const {
    for (int *elo : {&rating, &target, &opponent})
        *elo = std::clamp(*elo, 0, 4000);
    games = std::clamp(games, 0, 1000);
    k = std::clamp(k, 0, 100);
    const double points = t64::pointsToReach(rating, target, opponent, games, k);
    // Le nombre de parties le plus court si l'on joue, à chaque fois, au niveau visé plus cent points.
    const double pace = k * (t64::expectedScore(target + 100, opponent) - t64::expectedScore((rating + target) / 2, opponent));
    return {{"points", points}, {"performance", points < 0 ? 0 : opponent + t64::ratingDifference(points, games)},
            {"games", target > rating && pace > .05 ? int(std::ceil((target - rating) / pace)) : 0}};
}

QVariantMap Controller::ratingForecast(const QVariantMap &player, const QVariantList &rows) const {
    const int elo = player["elo"].toInt();
    std::vector<t64::RatedGame> games;
    int finished = 0;
    double change = 0, expected = 0, score = 0;
    for (const auto &value : rows) {
        const auto row = value.toMap();
        t64::RatedGame game{row["elo"].toInt(), row.value("score", -1).toDouble(),
                            row["title"].toString().toUpper().toStdString(),
                            row["federation"].toString().toUpper().toStdString()};
        if (elo > 0 && game.opponent > 0) {
            const double hope = t64::expectedScore(elo, game.opponent);
            expected += hope;
            if (game.score >= 0)
                ++finished, score += game.score, change += game.score - hope;
        }
        games.push_back(std::move(game));
    }
    const int k = player["k"].toInt() > 0
                      ? player["k"].toInt()
                      : t64::developmentCoefficient(elo, player["newcomer"].toBool(), player["junior"].toBool(),
                                                    player["reached2400"].toBool(), finished);
    const auto performance = t64::performance(games);
    // Ce que donnerait chaque score final, des parties jouées à toutes gagnées.
    QVariantList outcomes;
    std::vector<t64::RatedGame> rated;
    std::ranges::copy_if(games, std::back_inserter(rated), [](const t64::RatedGame &g) { return g.opponent > 0; });
    const int pending = elo > 0 ? int(rated.size()) - finished : 0;
    if (pending > 0) {
        const int count = int(rated.size());
        const int wholeK = player["k"].toInt() > 0 ? k
                                                   : t64::developmentCoefficient(elo, player["newcomer"].toBool(), player["junior"].toBool(),
                                                                                 player["reached2400"].toBool(), count);
        int average = 0;
        for (const auto &game : rated)
            average += game.opponent;
        average = int(std::lround(double(average) / count));
        for (int half = 0; half <= 2 * pending; ++half) {
            const double total = score + half / 2.0, gained = wholeK * (total - expected);
            outcomes << QVariantMap{{"score", total},
                                    {"change", std::round(gained * 10) / 10},
                                    {"rating", int(std::lround(elo + gained))},
                                    {"performance", average + t64::ratingDifference(total, count)}};
        }
    }
    QVariantList norms;
    for (const auto &norm : t64::normChecks(games, player["federation"].toString().toUpper().toStdString()))
        norms << QVariantMap{{"title", QString::fromStdString(norm.title)},
                             {"performance", norm.performance},
                             {"average", norm.average},
                             {"needed", norm.needed},
                             {"achieved", norm.achieved},
                             {"games", norm.enoughGames},
                             {"titled", norm.titled},
                             {"masters", norm.enoughMasters},
                             {"countries", norm.enoughCountries},
                             {"strong", norm.strongOpponents}};
    return {{"k", k},
            {"finished", finished},
            {"score", score},
            {"expected", expected},
            {"change", std::round(k * change * 10) / 10},
            {"rating", elo > 0 ? int(std::lround(elo + k * change)) : 0},
            {"initial", elo > 0 ? 0 : t64::initialRating(games)},
            {"performance", performance.rating},
            {"low", performance.low},
            {"high", performance.high},
            {"average", performance.average},
            {"outcomes", outcomes},
            {"likely", pending > 0 ? std::clamp(int(std::lround(2 * (expected - score))), 0, 2 * pending) : 0},
            {"norms", norms}};
}
