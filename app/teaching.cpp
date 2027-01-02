// SPDX-License-Identifier: AGPL-3.0-or-later
// L'entraîneur et le club : les élèves et leurs devoirs, le carnet de tournoi, les équipes
// d'interclubs. Un devoir est un fichier que l'on envoie comme on veut ; l'élève le fait dans
// Trait64 et renvoie le fichier de ses réponses. Rien ne passe par un serveur.
#include "controller.h"
#include "require.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>
using t64::require;

namespace {
constexpr qint64 maxSheet = 4 * 1024 * 1024;
constexpr int maxItems = 200;

void writeSheet(const QString &path, const QJsonObject &sheet) {
    QSaveFile file(path);
    require(file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(sheet).toJson()) > 0 && file.commit(), "Impossible d’écrire le fichier.");
}
QJsonObject readHomework(const QString &path) {
    QFile file(path);
    require(file.open(QIODevice::ReadOnly) && file.size() <= maxSheet, "Ce devoir ne se lit pas.");
    const auto sheet = QJsonDocument::fromJson(file.readAll()).object();
    require(sheet["format"] == "trait64-homework" || sheet["format"] == "trait64-answers", "Ce fichier n’est pas un devoir de Trait64.");
    require(!QUuid::fromString(sheet["uuid"].toString()).isNull(), "Ce devoir ne se lit pas.");
    return sheet;
}
// Le fichier vient de quelqu'un d'autre : chaque position et chaque coup sont revérifiés.
QVariantList checkedItems(const QJsonArray &items) {
    QVariantList out;
    for (const auto &value : items) {
        const auto item = value.toObject();
        auto board = t64::checkedBoard(item["fen"].toString().toStdString());
        const auto fen = QString::fromStdString(board.getFen());
        QStringList line;
        for (const auto &uci : item["solution"].toString().split(' ', Qt::SkipEmptyParts)) {
            chess::Movelist legal;
            chess::movegen::legalmoves(legal, board);
            const auto move = std::ranges::find_if(legal, [&](const chess::Move &m) { return QString::fromStdString(chess::uci::moveToUci(m)) == uci; });
            if (move == legal.end() || line.size() >= 40)
                break;
            line << uci;
            board.makeMove(*move);
        }
        out << QVariantMap{{"fen", fen}, {"solution", line.join(' ')}, {"text", item["text"].toString().left(2000)}};
        if (out.size() >= maxItems)
            break;
    }
    require(!out.isEmpty(), "Ce devoir est vide.");
    return out;
}
int findHomework(const QVariantList &all, const QString &uuid) {
    for (int i = 0; i < all.size(); ++i)
        if (all[i].toMap()["uuid"] == uuid)
            return i;
    return -1;
}
} // namespace

// ---- Le côté de l'entraîneur ----

QVariantList Controller::students() const { return db_->students(); }
QVariantList Controller::studentHomework(qint64 student) const { return db_->homework(student); }

QString Controller::saveStudent(const QVariantMap &student) {
    try {
        db_->saveStudent(student);
        emit studentsChanged();
        return {};
    } catch (const std::exception &e) {
        return tr(e.what());
    }
}
void Controller::removeStudent(qint64 id) {
    db_->removeStudent(id);
    emit studentsChanged();
}
void Controller::removeHomework(qint64 id) {
    db_->removeHomework(id);
    emit studentsChanged();
}

// La position de l'échiquier, avec la suite principale pour solution.
QVariantMap Controller::homeworkPosition() const {
    QStringList line;
    for (int node = node_; !game_.nodes[size_t(node)].children.empty() && line.size() < 9;) {
        node = game_.nodes[size_t(node)].children.front();
        line << QString::fromStdString(game_.nodes[size_t(node)].uci);
    }
    if (line.size() > 1 && line.size() % 2 == 0)
        line.removeLast(); // finir sur un coup de l'élève
    return {{"fen", QString::fromStdString(game_.nodes[size_t(node_)].fen)}, {"solution", line.join(' ')}, {"text", ""}};
}
QVariantList Controller::homeworkPuzzles(const QString &theme, int count, int elo) const {
    QVariantList out;
    for (const auto id : db_->pickPuzzles(std::clamp(count, 1, 50), elo > 0 ? elo : 1500, 200, theme, {})) {
        const auto puzzle = db_->puzzle(id);
        out << QVariantMap{{"fen", puzzle["fen"]}, {"solution", puzzle["solution"]}, {"text", ""}};
    }
    return out;
}
QString Controller::giveHomework(qint64 student, const QString &title, const QString &due, const QVariantList &items, const QString &url) {
    try {
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        const auto uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto name = title.simplified().left(200);
        require(!name.isEmpty(), "Donnez un titre au devoir.");
        const auto clean = checkedItems(QJsonArray::fromVariantList(items));
        writeSheet(path, {{"format", "trait64-homework"}, {"version", 1}, {"uuid", uuid}, {"title", name}, {"due", due},
                          {"items", QJsonArray::fromVariantList(clean)}});
        db_->addHomework(student, uuid, name, due, {{"items", clean}});
        emit studentsChanged();
        emit message(tr("Devoir enregistré : envoyez ce fichier à l’élève."));
        return {};
    } catch (const std::exception &e) {
        return tr(e.what());
    }
}

// ---- Le côté de l'élève, et le retour ----

QVariantList Controller::homeworkTodo() const { return settings_.value("homeworkTodo").toList(); }

void Controller::openHomework(const QString &url) {
    try {
        if (openChallenge(localPath(url)))
            return; // un défi du club : le même genre de fichier, pour tout le monde
        const auto sheet = readHomework(localPath(url));
        const auto uuid = sheet["uuid"].toString();
        if (sheet["format"] == "trait64-answers") {
            QVariantList answers;
            for (const auto &value : sheet["answers"].toArray()) {
                const auto one = value.toObject();
                answers << QVariantMap{{"ok", one["ok"].toBool()}, {"moves", one["moves"].toString().left(400)},
                                       {"text", one["text"].toString().left(2000)}, {"seconds", std::clamp(one["seconds"].toInt(), 0, 86400)}};
                if (answers.size() >= maxItems)
                    break;
            }
            const auto student = db_->returnHomework(uuid, {{"answers", answers}});
            require(student, "Ce devoir n’a pas été donné depuis cette bibliothèque.");
            emit studentsChanged();
            emit homeworkReturned(student);
            emit message(tr("Réponses reçues : %1").arg(sheet["title"].toString().left(200)));
            return;
        }
        auto all = homeworkTodo();
        int index = findHomework(all, uuid);
        if (index < 0) {
            all.prepend(QVariantMap{{"uuid", uuid}, {"title", sheet["title"].toString().left(200)}, {"due", sheet["due"].toString().left(10)},
                                    {"items", checkedItems(sheet["items"].toArray())}, {"answers", QVariantList()}});
            settings_.setValue("homeworkTodo", all.mid(0, 30));
            index = 0;
        }
        emit studentsChanged();
        emit homeworkOpened(index);
    } catch (const std::exception &e) {
        fail(e);
    }
}
// Un coup de l'élève : {ok, fen, last, done}. La réponse de l'adversaire est jouée aussitôt.
QVariantMap Controller::homeworkMove(const QString &fen, const QString &solution, int step, const QString &uci) const {
    try {
        auto board = t64::checkedBoard(fen.toStdString());
        chess::Movelist legal;
        chess::movegen::legalmoves(legal, board);
        const auto find = [&](const QString &wanted) {
            return std::ranges::find_if(legal, [&](const chess::Move &m) { return QString::fromStdString(chess::uci::moveToUci(m)) == wanted; });
        };
        const auto move = find(uci);
        if (move == legal.end())
            return {};
        const auto line = solution.split(' ', Qt::SkipEmptyParts);
        board.makeMove(*move);
        const bool mate = board.isGameOver().first == chess::GameResultReason::CHECKMATE;
        const bool free = line.isEmpty(), ok = free || uci == line.value(step) || mate;
        if (ok && !free && !mate && step + 2 < line.size()) {
            board.makeMove(chess::uci::uciToMove(board, line[step + 1].toStdString()));
            return {{"ok", true}, {"done", false}, {"last", line[step + 1]}, {"fen", QString::fromStdString(board.getFen())}};
        }
        return {{"ok", ok}, {"done", true}, {"last", uci}, {"fen", QString::fromStdString(board.getFen())}};
    } catch (const std::exception &) {
        return {};
    }
}
QStringList Controller::homeworkTargets(const QString &fen, const QString &from) const {
    QStringList out;
    try {
        const auto board = t64::checkedBoard(fen.toStdString());
        chess::Movelist legal;
        chess::movegen::legalmoves(legal, board);
        for (const auto &move : legal)
            // Le roque s'écrit ici roi-vers-tour dans le moteur : moveToUci rend la case d'arrivée.
            if (const auto uci = QString::fromStdString(chess::uci::moveToUci(move)); uci.startsWith(from))
                out << uci;
    } catch (const std::exception &) {
    }
    return out;
}
void Controller::answerHomework(const QString &uuid, int item, const QVariantMap &answer) {
    auto all = homeworkTodo();
    const int index = findHomework(all, uuid);
    if (index < 0)
        return;
    auto sheet = all[index].toMap();
    auto answers = sheet["answers"].toList();
    if (item < 0 || item >= sheet["items"].toList().size())
        return;
    while (answers.size() <= item)
        answers << QVariantMap();
    answers[item] = answer;
    sheet["answers"] = answers;
    all[index] = sheet;
    settings_.setValue("homeworkTodo", all);
    emit studentsChanged();
}
void Controller::saveHomeworkAnswers(const QString &uuid, const QString &url) {
    try {
        const auto all = homeworkTodo();
        const int index = findHomework(all, uuid);
        require(index >= 0, "Ce devoir n’est plus là.");
        const auto sheet = all[index].toMap();
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        writeSheet(path, {{"format", "trait64-answers"}, {"version", 1}, {"uuid", uuid}, {"title", sheet["title"].toString()},
                          {"answers", QJsonArray::fromVariantList(sheet["answers"].toList())}});
        emit message(tr("Réponses enregistrées : renvoyez ce fichier à votre entraîneur."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::dropHomework(const QString &uuid) {
    auto all = homeworkTodo();
    if (const int index = findHomework(all, uuid); index >= 0)
        all.removeAt(index);
    settings_.setValue("homeworkTodo", all);
    emit studentsChanged();
}

// ---- Le carnet de tournoi ----

QVariantList Controller::journal() const { return db_->journal(); }
// Une page déjà remplie de ce que dit la partie ouverte, si c'est l'une des vôtres.
QVariantMap Controller::journalDraft() const {
    QVariantMap out{{"date", QDate::currentDate().toString(Qt::ISODate)}};
    const auto tag = [&](const char *name) {
        const auto it = game_.tags.find(name);
        const auto value = it == game_.tags.end() ? QString() : QString::fromStdString(it->second);
        return value == "?" ? QString() : value;
    };
    const auto own = ownNames();
    const bool white = own.contains(tag("White"), Qt::CaseInsensitive), black = own.contains(tag("Black"), Qt::CaseInsensitive);
    if (white == black)
        return out;
    if (const auto date = QDate::fromString(tag("Date"), "yyyy.MM.dd"); date.isValid())
        out["date"] = date.toString(Qt::ISODate);
    out["event"] = tag("Event");
    out["round"] = tag("Round");
    out["opponent"] = tag(white ? "BlackElo" : "WhiteElo").toInt();
    if (const auto result = tag("Result"); result != "*" && !result.isEmpty())
        out["result"] = result == "1/2-1/2" ? .5 : (result == "1-0") == white ? 1. : 0.;
    return out;
}
QString Controller::saveJournalEntry(const QVariantMap &entry) {
    try {
        db_->saveJournalEntry(entry);
        emit journalChanged();
        return {};
    } catch (const std::exception &e) {
        return tr(e.what());
    }
}
void Controller::removeJournalEntry(qint64 id) {
    db_->removeJournalEntry(id);
    emit journalChanged();
}

// ---- Les équipes d'interclubs ----

QVariantList Controller::clubSquads() const { return settings_.value("clubTeams").toList(); }
void Controller::saveClubTeam(const QVariantMap &team) {
    auto all = clubSquads();
    auto clean = team;
    if (clean["id"].toString().isEmpty())
        clean["id"] = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto at = std::ranges::find_if(all, [&](const QVariant &one) { return one.toMap()["id"] == clean["id"]; });
    if (at == all.end())
        all << clean;
    else
        *at = clean;
    settings_.setValue("clubTeams", all.mid(0, 40));
    emit clubSquadsChanged();
}
void Controller::removeClubTeam(const QString &id) {
    auto all = clubSquads();
    all.removeIf([&](const QVariant &one) { return one.toMap()["id"] == id; });
    settings_.setValue("clubTeams", all);
    emit clubSquadsChanged();
}

// ---- Les versions d'une étude ----

QVariantList Controller::gameVersions() const { return gameId_ ? db_->gameVersions(gameId_) : QVariantList(); }
// L'état d'alors s'ouvre à la place de l'actuel ; rien n'est écrit tant qu'on n'enregistre pas.
void Controller::restoreVersion(qint64 version) {
    try {
        require(gameId_ && !trainingActive(), "Ouvrez d’abord une étude enregistrée.");
        auto games = t64::parsePgn(db_->versionPgn(version).toStdString(), 1);
        require(!games.empty(), "Cette version ne se lit pas.");
        remember();
        game_ = std::move(games.front());
        node_ = 0;
        refresh(true);
        emit message(tr("Version retrouvée : enregistrez pour la garder, annulez pour revenir."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
