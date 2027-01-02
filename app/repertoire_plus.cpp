// SPDX-License-Identifier: AGPL-3.0-or-later
// Autour du répertoire : la fiche à relire avant une ronde, la révision contre la montre, les
// nouveautés qui tombent dans vos lignes, et les études Lichess tenues à jour.
#include "controller.h"
#include "diagram_html.h"
#include "move_notation.h"
#include "require.h"
#include <QDate>
#include <QFutureWatcher>
#include <QPageSize>
#include <QPdfWriter>
#include <QSaveFile>
#include <QTextDocument>
#include <QtConcurrent>
using t64::require;

namespace {
constexpr int sheetLines = 110; // ce que tiennent deux pages sur deux colonnes

// Une ligne du répertoire, sans ce qu'elle partage avec la précédente.
struct SheetLine {
    int from = 0; // premier demi-coup écrit
    std::vector<std::string> san;
};
// À soi, le seul coup principal ; à l'adversaire, toutes ses réponses préparées.
std::vector<SheetLine> sheetOf(const t64::Database::RepertoireGraph &graph, const std::string &fen, bool chess960, int depth) {
    std::vector<SheetLine> lines;
    t64::Game game(fen, chess960);
    std::vector<std::string> path;
    QStringList seen{graph.root};
    std::vector<std::string> previous;
    const auto walk = [&](auto &&self, int node, const QString &key) -> void {
        const auto here = graph.positions.constFind(key);
        bool open = false;
        if (here != graph.positions.cend() && int(path.size()) < depth && lines.size() <= 4 * sheetLines)
            for (const auto &[uci, target] : here->moves) {
                if (seen.contains(target))
                    continue;
                open = true;
                const int next = game.play(node, uci.toStdString());
                path.push_back(game.nodes[size_t(next)].san);
                seen << target;
                self(self, next, target);
                seen.removeLast();
                path.pop_back();
                if (here->whiteToMove == graph.white)
                    break;
            }
        if (open || path.empty())
            return;
        size_t shared = 0;
        while (shared < previous.size() && shared < path.size() && previous[shared] == path[shared])
            ++shared;
        lines.push_back({int(shared), {path.begin() + std::ptrdiff_t(shared), path.end()}});
        previous = path;
    };
    walk(walk, 0, graph.root);
    return lines;
}
} // namespace

void Controller::exportRepertoireSheet(qint64 id, const QString &url) {
    try {
        const auto repertoire = db_->repertoire(id);
        const auto graph = db_->repertoireGraph(id);
        const auto fen = repertoire["root"].toString();
        // Un gros répertoire s'écrit moins loin plutôt que sur vingt pages.
        std::vector<SheetLine> lines;
        for (int depth = 30; depth >= 6; depth -= 2)
            if (lines = sheetOf(graph, fen.toStdString(), repertoire["chess960"].toBool(), depth); int(lines.size()) <= sheetLines)
                break;
        require(!lines.empty(), "Ce répertoire est vide.");
        const auto esc = [](const QString &text) { return text.toHtmlEscaped(); };
        const int first = fen.section(' ', 5, 5).toInt() * 2 - (fen.section(' ', 1, 1) == "w" ? 2 : 1);
        QStringList written;
        for (const auto &line : lines) {
            QString text;
            for (size_t i = 0; i < line.san.size(); ++i) {
                const int ply = first + line.from + int(i);
                const bool white = ply % 2 == 0;
                const auto san = esc(t64::displaySan(line.san[i], frenchNotation()));
                text += white ? QString("%1.%2 ").arg(ply / 2 + 1).arg(san)
                              : i == 0 ? QString("%1…%2 ").arg(ply / 2 + 1).arg(san) : san + ' ';
            }
            // Le retrait dit d'où part la variante ; la ligne principale commence au bord.
            written << QString("<p style='margin:0 0 3px %1px'>%2%3%4</p>")
                           .arg(std::min(line.from, 12) * 5)
                           .arg(line.from ? "" : "<b>", text.trimmed(), line.from ? "" : "</b>");
        }
        const auto column = [&](qsizetype from, qsizetype to) { return "<td width='50%' valign='top'>" + written.mid(from, to - from).join("") + "</td>"; };
        const auto half = (written.size() + 1) / 2;
        QString html = "<h2 style='margin:0'>" + esc(repertoire["name"].toString()) + "</h2><p style='margin:2px 0 8px 0'>" +
                       esc((graph.white ? tr("Avec les Blancs") : tr("Avec les Noirs")) + " · " +
                           counted(tr("%1 ligne(s)").arg(written.size())) + " · " + QLocale().toString(QDate::currentDate(), QLocale::ShortFormat)) +
                       "</p><table width='100%' cellspacing='0' cellpadding='6'><tr>" + column(0, half) + column(half, written.size()) + "</tr></table>";
        const auto weak = db_->repertoireWeaknesses(id);
        if (!weak.isEmpty()) {
            html += "<h3 style='margin:8px 0 2px 0'>" + esc(tr("À relire d’abord : vous les avez déjà oubliées")) + "</h3><table width='100%'><tr>";
            for (const auto &value : weak.mid(0, 4)) {
                const auto position = value.toMap()["fen"].toString();
                QStringList answers;
                for (const auto &move : db_->repertoireMoves(id, position))
                    answers << t64::displaySan(move.toMap()["san"].toString().toStdString(), frenchNotation());
                if (!answers.isEmpty())
                    html += "<td valign='top'>" + t64::diagramHtml(position, 17) + "<b>" + esc(answers.first()) + "</b></td>";
            }
            html += "</tr></table>";
        }
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        QSaveFile file(path);
        require(file.open(QIODevice::WriteOnly), "Impossible d’écrire le fichier.");
        {
            QPdfWriter writer(&file);
            writer.setResolution(96);
            writer.setPageSize(QPageSize(QPageSize::A4));
            writer.setPageMargins(QMarginsF(12, 12, 12, 12), QPageLayout::Millimeter);
            writer.setTitle(repertoire["name"].toString());
            QTextDocument document;
            document.setDefaultFont(QFont("DejaVu Sans", 8));
            document.setHtml(html);
            document.print(&writer);
        }
        require(file.commit(), "Impossible d’écrire le fichier.");
        emit message(tr("Fiche du répertoire enregistrée."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// Contre la montre : une position au hasard après l'autre, trois erreurs au plus.
void Controller::startRepertoireSprint(qint64 id, int seconds) {
    startRepertoireTraining(id, true, true);
    if (repertoireExercise_.isEmpty())
        return;
    seconds = std::clamp(seconds, 30, 900);
    sprint_ = {{"id", id}, {"seconds", seconds}, {"score", 0}, {"errors", 0}, {"active", true}, {"remaining", seconds},
               {"deadline", QDateTime::currentMSecsSinceEpoch() + seconds * 1000LL}};
    sprintTimer_.setInterval(250);
    connect(&sprintTimer_, &QTimer::timeout, this, &Controller::tickSprint, Qt::UniqueConnection);
    sprintTimer_.start();
    refresh();
}
void Controller::tickSprint() {
    if (!sprint_.value("active").toBool())
        return;
    const auto left = sprint_.value("deadline").toLongLong() - QDateTime::currentMSecsSinceEpoch();
    if (left <= 0) {
        endSprint(tr("Temps écoulé !"));
        return;
    }
    const int shown = int((left + 999) / 1000);
    if (shown == sprint_.value("remaining").toInt())
        return;
    sprint_["remaining"] = shown;
    emit sprintChanged();
}
void Controller::sprintAnswered(bool found) {
    const auto key = found ? "score" : "errors";
    sprint_[key] = sprint_.value(key).toInt() + 1;
    emit sprintChanged();
    if (sprint_.value("errors").toInt() >= 3) {
        endSprint(tr("Trois erreurs."));
        return;
    }
    // Le temps de voir son coup posé, ou la réponse attendue.
    QTimer::singleShot(found ? 250 : 1400, this, [this] {
        if (!sprint_.value("active").toBool())
            return;
        // Passer à la suivante ferme l'exercice : la course, elle, continue.
        const auto running = std::exchange(sprint_, {});
        startRepertoireTraining(running["id"].toLongLong(), true, true);
        sprint_ = running;
        emit sprintChanged();
    });
}
void Controller::endSprint(const QString &why) {
    if (!sprint_.value("active").toBool())
        return;
    sprintTimer_.stop();
    sprint_["active"] = false;
    const int score = sprint_.value("score").toInt();
    const auto key = "sprintBest/" + sprint_.value("id").toString() + "-" + sprint_.value("seconds").toString();
    const int best = settings_.value(key).toInt();
    if (score > best)
        settings_.setValue(key, score);
    emit sprintChanged();
    finishTraining();
    emit message(why + " " + counted(tr("%1 coup(s) retrouvé(s).").arg(score)) + " " +
                 (score > best ? tr("C’est votre record.") : tr("Votre record : %1.").arg(best)));
}

// Après un import : les coups nouveaux joués par de forts joueurs alors que la partie était
// encore dans une de vos lignes.
void Controller::watchPreparation(int arrived) {
    if (!settings_.value("watchNovelties", true).toBool() || arrived <= 0 || repertoires_.isEmpty())
        return;
    QList<qint64> prepared;
    for (const auto &row : repertoires_)
        prepared << row.toMap()["id"].toLongLong();
    auto *watcher = new QFutureWatcher<QVariantList>(this);
    connect(watcher, &QFutureWatcher<QVariantList>::finished, this, [this, watcher] {
        watcher->deleteLater();
        auto known = preparationNews();
        QSet<qint64> ids;
        for (const auto &row : known)
            ids.insert(row.toMap()["id"].toLongLong());
        int fresh = 0;
        for (const auto &row : watcher->result())
            if (!ids.contains(row.toMap()["id"].toLongLong())) {
                known.prepend(row);
                ++fresh;
            }
        if (!fresh)
            return;
        settings_.setValue("preparationNews", known.mid(0, 30));
        emit noveltiesChanged();
        emit message(counted(tr("%1 nouveauté(s) dans vos lignes : voyez l’accueil.").arg(fresh)));
    });
    watcher->setFuture(QtConcurrent::run([path = db_->path(), prepared, arrived]() -> QVariantList {
        QVariantList out;
        try {
            t64::Database db(path);
            QSet<QString> keys;
            for (const auto id : prepared) {
                const auto graph = db.repertoireGraph(id);
                for (auto it = graph.positions.cbegin(); it != graph.positions.cend(); ++it)
                    keys.insert(it.key());
            }
            for (const auto &value : db.recentNovelties(2300, std::min(arrived, 5000), 5, keys)) {
                const auto row = value.toMap();
                if (row["inside"].toInt() == row["ply"].toInt())
                    out << row;
            }
        } catch (const std::exception &e) {
            qWarning("nouveautés du répertoire : %s", e.what());
        }
        return out.mid(0, 10);
    }));
}
QVariantList Controller::preparationNews() const { return settings_.value("preparationNews").toList(); }
void Controller::dismissPreparationNews(qint64 game) {
    auto rows = preparationNews();
    rows.removeIf([game](const QVariant &row) { return game == 0 || row.toMap()["id"].toLongLong() == game; });
    settings_.setValue("preparationNews", rows);
    emit noveltiesChanged();
}

// L'étude Lichess d'où vient la partie ouverte, vide si elle n'en vient pas.
QString Controller::openLichessStudy() const {
    for (const auto *tag : {"ChapterURL", "Site"})
        if (const auto it = game_.tags.find(tag); it != game_.tags.end())
            if (const auto study = lichessStudy(QString::fromStdString(it->second)); !study.isEmpty())
                return study[0];
    return {};
}
void Controller::updateLichessStudy() {
    try {
        const auto study = openLichessStudy();
        require(!study.isEmpty(), "Ouvrez un chapitre venu d’une étude Lichess.");
        require(!dirty_, "Enregistrez d’abord vos changements.");
        importOnlineStudy(study, {});
        if (online_->busy())
            updatedStudy_ = study;
    } catch (const std::exception &e) {
        fail(e);
    }
}
// Ce que Lichess a de plus s'ajoute : vos coups, vos notes et ce qui a été effacé là-bas restent.
void Controller::mergeLichessStudy(const QString &study, const QByteArray &pgn) {
    try {
        const auto games = t64::parsePgn(pgn.toStdString());
        const auto mine = db_->lichessChapters(study);
        int changed = 0;
        std::vector<std::string> unknown;
        for (const auto &game : games) {
            QString chapter;
            for (const auto *tag : {"ChapterURL", "Site"})
                if (const auto it = game.tags.find(tag); chapter.isEmpty() && it != game.tags.end())
                    if (const auto parts = lichessStudy(QString::fromStdString(it->second)); parts.size() > 1 && !parts[1].isEmpty())
                        chapter = parts[0] + "/" + parts[1];
            const auto id = mine.value(chapter);
            if (!id) {
                unknown.push_back(game.pgn());
                continue;
            }
            auto own = db_->load(id);
            const auto before = own.pgn();
            try {
                own.merge(game);
            } catch (const std::exception &) {
                continue; // la position de départ a changé : on ne mélange pas
            }
            if (own.pgn() == before)
                continue;
            db_->save(own, id);
            ++changed;
        }
        const auto open = gameId_;
        if (!unknown.empty()) {
            QByteArray fresh;
            for (const auto &text : unknown)
                fresh += QByteArray::fromStdString(text) + "\n\n";
            importBytes(fresh);
        }
        if (changed) {
            refreshLibrary();
            if (open && !dirty_)
                loadGame(open);
        }
        emit message(changed || !unknown.empty()
                         ? counted(tr("Étude mise à jour : %1 chapitre(s) complété(s), %2 nouveau(x).").arg(changed).arg(unknown.size()))
                         : tr("L’étude n’a pas changé sur Lichess."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
