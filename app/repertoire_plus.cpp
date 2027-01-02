// SPDX-License-Identifier: AGPL-3.0-or-later
// Autour du répertoire : la fiche à relire avant une ronde, la révision contre la montre, les
// nouveautés qui tombent dans vos lignes, et les études Lichess tenues à jour.
#include "controller.h"
#include "print.h"
#include "diagram_html.h"
#include "move_notation.h"
#include "opening_names.h"
#include "require.h"
#include <QDate>
#include <QFutureWatcher>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QTextDocument>
#include <QtConcurrent>
using t64::require;

namespace {
constexpr int sheetLines = 110; // ce que tiennent deux pages sur deux colonnes

// Une ligne du répertoire, et l'ouverture où elle finit.
struct SheetLine {
    std::vector<std::string> san, uci;
};
// À soi, le seul coup principal ; à l'adversaire, toutes ses réponses préparées.
std::vector<SheetLine> sheetOf(const t64::Database::RepertoireGraph &graph, const std::string &fen, bool chess960, int depth) {
    std::vector<SheetLine> lines;
    t64::Game game(fen, chess960);
    SheetLine path;
    QStringList seen{graph.root};
    const auto walk = [&](auto &&self, int node, const QString &key) -> void {
        const auto here = graph.positions.constFind(key);
        bool open = false;
        if (here != graph.positions.cend() && int(path.san.size()) < depth && lines.size() <= 4 * sheetLines)
            for (const auto &[uci, target] : here->moves) {
                if (seen.contains(target))
                    continue;
                open = true;
                const int next = game.play(node, uci.toStdString());
                path.san.push_back(game.nodes[size_t(next)].san);
                path.uci.push_back(uci.toStdString());
                seen << target;
                self(self, next, target);
                seen.removeLast();
                path.san.pop_back();
                path.uci.pop_back();
                if (here->whiteToMove == graph.white)
                    break;
            }
        if (!open && !path.san.empty())
            lines.push_back(path);
    };
    walk(walk, 0, graph.root);
    return lines;
}
// Chaque ligne sans ce qu'elle partage avec la précédente ; le retrait dit d'où elle part.
QStringList writtenLines(const std::vector<SheetLine> &lines, const QString &root, int notation) {
    const int first = root.section(' ', 5, 5).toInt() * 2 - (root.section(' ', 1, 1) == "w" ? 2 : 1);
    QStringList written;
    const std::vector<std::string> *previous = nullptr;
    for (const auto &[san, uci] : lines) {
        size_t from = 0;
        while (previous && from < previous->size() && from < san.size() && (*previous)[from] == san[from])
            ++from;
        previous = &san;
        QString text;
        for (size_t i = from; i < san.size(); ++i) {
            const int ply = first + int(i);
            const auto move = t64::displaySan(san[i], notation).toHtmlEscaped();
            text += ply % 2 == 0 ? QString("%1.%2 ").arg(ply / 2 + 1).arg(move) : i == from ? QString("%1…%2 ").arg(ply / 2 + 1).arg(move) : move + ' ';
        }
        written << QString("<p style='margin:0 0 3px %1px'>%2%3%4</p>")
                       .arg(std::min<size_t>(from, 12) * 5)
                       .arg(from ? "" : "<b>", text.trimmed(), from ? "" : "</b>");
    }
    return written;
}
} // namespace

QString Controller::repertoireSheetHtml(qint64 id) const {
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
    const auto written = writtenLines(lines, fen, frenchNotation());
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
    return html;
}

void Controller::exportRepertoireSheet(qint64 id, const QString &url) {
    try {
        const auto html = repertoireSheetHtml(id);
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        t64::printPdf(path, db_->repertoire(id)["name"].toString(), {}, [&](QPdfWriter &writer) {
            writer.setPageMargins(QMarginsF(12, 12, 12, 12), QPageLayout::Millimeter);
            QTextDocument document;
            document.setDefaultFont(QFont("DejaVu Sans", 8));
            document.setHtml(html);
            document.print(&writer);
        });
        emit message(tr("Fiche du répertoire enregistrée."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// Le répertoire de poche : une petite page par ouverture, avec la position d'où partent ses
// lignes. Quatre pages tiennent sur une feuille à l'impression.
void Controller::exportPocketRepertoire(qint64 id, const QString &url) {
    try {
        const auto repertoire = db_->repertoire(id);
        const auto graph = db_->repertoireGraph(id);
        const auto root = repertoire["root"].toString();
        const bool chess960 = repertoire["chess960"].toBool();
        struct Page {
            QString name;
            std::vector<SheetLine> lines;
        };
        std::vector<Page> pages;
        for (auto &line : sheetOf(graph, root.toStdString(), chess960, 30)) {
            // Le dernier nom connu sur le chemin, sans sa variante : « Sicilienne », pas dix pages.
            t64::Game game(root.toStdString(), chess960);
            QString name;
            int node = 0;
            for (const auto &uci : line.uci) {
                node = game.play(node, uci);
                if (const auto found = openingAt(game.nodes[size_t(node)].fen); !found.second.isEmpty())
                    name = found.second.section(':', 0, 0);
            }
            auto page = std::find_if(pages.begin(), pages.end(), [&](const Page &one) { return one.name == name; });
            if (page == pages.end())
                page = pages.insert(pages.end(), {name, {}});
            page->lines.push_back(std::move(line));
        }
        require(!pages.empty(), "Ce répertoire est vide.");
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        t64::printPdf(path, repertoire["name"].toString(), {.size = QPageSize::A6}, [&](QPdfWriter &writer) {
            writer.setPageMargins(QMarginsF(6, 6, 6, 6), QPageLayout::Millimeter);
            const QSizeF room = writer.pageLayout().paintRectPixels(writer.resolution()).size();
            QPainter painter(&writer);
            for (size_t i = 0; i < pages.size(); ++i) {
                auto &[name, lines] = pages[i];
                // La position commune à toutes les lignes de l'ouverture.
                size_t shared = lines.front().uci.size();
                for (const auto &line : lines)
                    shared = std::min(shared, size_t(std::mismatch(lines.front().uci.begin(), lines.front().uci.begin() + std::ptrdiff_t(std::min(shared, line.uci.size())),
                                                                   line.uci.begin()).first - lines.front().uci.begin()));
                t64::Game game(root.toStdString(), chess960);
                int node = 0;
                for (size_t ply = 0; ply < shared; ++ply)
                    node = game.play(node, lines.front().uci[ply]);
                const auto title = name.isEmpty() ? repertoire["name"].toString() : t64::openingName(name, translator_->language());
                const auto head = "<h3 style='margin:0 0 4px 0'>" + title.toHtmlEscaped() + "</h3>" +
                                  t64::diagramHtml(QString::fromStdString(game.nodes[size_t(node)].fen), 15);
                QTextDocument document;
                document.setDocumentMargin(0);
                document.setDefaultFont(QFont("DejaVu Sans", 7));
                // Trop de lignes pour une page : on les écrit moins loin, puis moins nombreuses.
                for (size_t depth = 30;; depth -= 2) {
                    for (auto &line : lines)
                        if (line.san.size() > depth)
                            line.san.resize(depth), line.uci.resize(depth);
                    const auto last = std::unique(lines.begin(), lines.end(), [](const auto &a, const auto &b) { return a.uci == b.uci; });
                    lines.erase(last, lines.end());
                    auto written = writtenLines(lines, root, frenchNotation());
                    document.setHtml(head + written.join(""));
                    document.setPageSize(room);
                    if (document.pageCount() > 1 && depth > std::max<size_t>(8, shared + 2))
                        continue;
                    while (document.pageCount() > 1 && written.size() > 1) {
                        written.resize(written.size() - std::max<qsizetype>(1, written.size() / 10));
                        document.setHtml(head + written.join("") + "<p>…</p>");
                        document.setPageSize(room);
                    }
                    break;
                }
                if (i)
                    writer.newPage();
                document.drawContents(&painter);
            }
        });
        emit message(counted(tr("Répertoire de poche enregistré : %1 page(s).").arg(pages.size())));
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
