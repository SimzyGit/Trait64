// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce que l'on regarde d'un bloc ou que l'on emporte sur papier : le bilan d'un lot de parties,
// deux parties de la même ouverture, le dossier d'un tournoi, la fiche d'une séance, les
// diplômes et les feuilles de résultats d'un club.
#include "controller.h"
#include "diagram_html.h"
#include "move_notation.h"
#include "opening_names.h"
#include "print.h"
#include "require.h"
#include "ui_translator.h"
#include <QPainter>
#include <QPdfWriter>
#include <QTextDocument>
using t64::require;

namespace {
QString esc(const QString &text) {
    return text.toHtmlEscaped();
}
// Les retours à la ligne d'un texte saisi, gardés sur le papier.
QString paragraphs(const QString &text) {
    return "<p>" + esc(text.trimmed()).replace('\n', "<br>") + "</p>";
}
constexpr auto nextPage = "<p style='page-break-before:always'></p>";
} // namespace

// — Le bilan d'un lot : les parties affichées dans la bibliothèque, sur une page —

void Controller::requestBatch() {
    batch_ = {{"running", true}};
    emit batchChanged();
    auto filters = advancedFilters_;
    filters.remove("cursor");
    filters.remove("offset");
    const auto position = positionFilter_ ? QString::fromStdString(game_.nodes[size_t(node_)].fen) : QString();
    readSheet(22, [=, names = ownNames(), query = query_, result = resultFilter_, favorite = favoritesOnly_, trash = trashFilter_](t64::Database &db) {
        constexpr int page = 1000, most = 20000; // une bibliothèque entière n'est plus un lot
        auto asked = filters;
        asked["limit"] = page;
        QList<qint64> ids;
        for (bool more = true; more && ids.size() < most;) {
            const auto rows = db.search(query, result, favorite, position, trash, asked);
            for (const auto &row : rows)
                ids << row.toMap()["id"].toLongLong();
            more = rows.size() == page;
            if (more)
                asked["cursor"] = rows.last();
        }
        auto report = db.batchReport(ids, names);
        report["capped"] = ids.size() == most;
        return report;
    }, [this](QVariantMap report) {
        report["openings"] = withOpeningNames(report["openings"].toList());
        batch_ = std::move(report);
        emit batchChanged();
    });
}

void Controller::exportBatch(const QString &url, const QString &name) {
    try {
        require(batch_["games"].toInt() > 0, "Aucune partie dans ce lot.");
        const QLocale locale;
        const auto title = name.trimmed().isEmpty() ? tr("Bilan d’un lot de parties") : name.simplified().left(120);
        const auto number = [&](const QVariant &v, const QString &unit = {}) { return v.isNull() ? QString("–") : locale.toString(v.toDouble(), 'f', 1) + unit; };
        QString html = "<h1>" + esc(title) + "</h1><p>" + esc(counted(tr("%1 partie(s)").arg(batch_["games"].toInt())));
        if (const auto from = batch_["from"].toString(), to = batch_["to"].toString(); !from.isEmpty())
            html += esc(" · " + (from == to ? from : from + " – " + to));
        html += "</p><table cellpadding='8'><tr>";
        const auto figure = [&](const QString &value, const QString &label) {
            html += "<td align='center'><span style='font-size:20pt'><b>" + esc(value) + "</b></span><br>" + esc(label) + "</td>";
        };
        figure(QString("%1 / %2 / %3").arg(batch_["white"].toInt()).arg(batch_["draws"].toInt()).arg(batch_["black"].toInt()), tr("Blancs / nulles / Noirs"));
        if (!batch_["score"].isNull())
            figure(batch_["score"].toString() + " %", tr("Votre score"));
        if (!batch_["elo"].isNull())
            figure(QString::number(qRound(batch_["elo"].toDouble())), tr("Elo moyen des adversaires"));
        figure(number(batch_["moves"]), tr("Coups par partie"));
        html += "</tr></table>";
        if (batch_["reviewed"].toInt() > 0) {
            html += "<h2>" + esc(tr("Précision")) + "</h2><table cellpadding='5' border='1' cellspacing='0'><tr>";
            const std::vector<std::pair<QString, QString>> cells{{tr("Partie"), number(batch_["accuracy"], " %")}, {tr("Ouverture"), number(batch_["opening"], " %")},
                                                                 {tr("Milieu de partie"), number(batch_["middlegame"], " %")}, {tr("Finale"), number(batch_["endgame"], " %")},
                                                                 {tr("Gaffes pour 100 coups"), number(batch_["blunders"])}};
            for (const auto &[label, value] : cells)
                html += "<td align='center'>" + esc(label) + "<br><b>" + esc(value) + "</b></td>";
            html += "</tr></table><p>" + esc(counted(tr("D’après %1 partie(s) passée(s) au bilan.").arg(batch_["reviewed"].toInt()))) + "</p>";
        }
        const auto table = [&](const QString &heading, const QVariantList &rows, const auto &label) {
            if (rows.isEmpty())
                return QString();
            QString out = "<td valign='top' width='50%'><h2>" + esc(heading) + "</h2><table cellpadding='3'>";
            for (const auto &value : rows) {
                const auto row = value.toMap();
                out += "<tr><td>" + esc(label(row)) + "</td><td align='right'>" + row["games"].toString() + "</td><td align='right'>" +
                       (row["score"].isNull() ? QString() : row["score"].toString() + " %") + "</td></tr>";
            }
            return out + "</table></td>";
        };
        html += "<table width='100%'><tr>" +
                table(tr("Ouvertures, et score des Blancs"), batch_["openings"].toList(), [](const QVariantMap &row) { return row["eco"].toString() + " " + row["name"].toString(); }) +
                table(tr("Joueurs, et leur score"), batch_["players"].toList(), [](const QVariantMap &row) { return row["name"].toString(); }) + "</tr></table>";
        for (const auto &[key, label] : {std::pair{"shortest", tr("La plus courte partie décisive : %1, %2 coups")}, {"longest", tr("La plus longue : %1, %2 coups")}})
            if (const auto game = batch_[key].toMap(); !game.isEmpty())
                html += "<p>" + esc(label.arg(game["white"].toString() + " – " + game["black"].toString(), game["moves"].toString())) + "</p>";
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        t64::printHtml(path, title, html);
        emit message(tr("Bilan du lot enregistré."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// — Deux de ses parties dans la même ouverture —

void Controller::requestTwins(qint64 id) {
    readSheet(23, [id, names = ownNames()](t64::Database &db) -> QVariantMap { return {{"rows", db.twinGames(id, names)}}; },
              [this, id](QVariantMap found) {
        found["game"] = id;
        emit twinsReady(found);
    });
}

// — Le dossier à emporter : le tournoi, ses horaires, les adversaires, les lignes —

void Controller::exportTravelFile(const QString &url, const QVariantMap &wanted) {
    try {
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        QStringList opponents;
        for (const auto &name : wanted["opponents"].toStringList())
            if (const auto clean = name.simplified(); !clean.isEmpty() && opponents.size() < 20)
                opponents << clean;
        // Les lignes se lisent avec la notation de l'interface ; la base, sur un autre fil.
        readSheet(24, [opponents, own = ownNames()](t64::Database &db) -> QVariantMap {
            QVariantList files;
            for (const auto &name : opponents) {
                const auto names = db.playerSpellings(name);
                auto file = names.isEmpty() ? QVariantMap() : db.playerRepertoire(names, 8, 4);
                file["name"] = name;
                if (!names.isEmpty()) {
                    file["elo"] = db.recentElo(names);
                    file["weak"] = db.opponentWeaknesses(names);
                    if (!own.isEmpty())
                        file["met"] = db.meetings(own, names, 6);
                }
                files << file;
            }
            return {{"files", files}};
        }, [this, path, wanted](const QVariantMap &read) {
            try {
                printTravelFile(path, wanted, read["files"].toList());
                emit message(tr("Dossier du tournoi enregistré."));
            } catch (const std::exception &e) {
                fail(e);
            }
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::printTravelFile(const QString &path, const QVariantMap &wanted, const QVariantList &files) const {
    const QLocale locale;
    const auto title = wanted["name"].toString().simplified().left(200);
    QString html = "<h1>" + esc(title.isEmpty() ? tr("Mon tournoi") : title) + "</h1>";
    QStringList where;
    if (const auto city = wanted["city"].toString(); !city.isEmpty())
        where << city;
    const auto from = wanted["from"].toDate(), to = wanted["to"].toDate();
    if (from.isValid())
        where << (to > from ? tr("du %1 au %2").arg(locale.toString(from, QLocale::ShortFormat), locale.toString(to, QLocale::ShortFormat)) : locale.toString(from, QLocale::LongFormat));
    html += "<p>" + esc(where.join(" · ")) + "</p>";
    if (const auto schedule = wanted["schedule"].toString().trimmed(); !schedule.isEmpty())
        html += "<h2>" + esc(tr("Horaires")) + "</h2>" + paragraphs(schedule.left(4000));
    // Une grille à remplir au stylo, ronde après ronde.
    html += "<h2>" + esc(tr("Mes rondes")) + "</h2><table width='100%' cellpadding='7' border='1' cellspacing='0'><tr><th>" + esc(tr("Ronde")) + "</th><th>" + esc(tr("Couleur")) +
            "</th><th width='45%'>" + esc(tr("Adversaire")) + "</th><th>Elo</th><th>" + esc(tr("Résultat")) + "</th></tr>";
    for (int round = 1; round <= std::clamp(wanted["rounds"].toInt(), 1, 15); ++round)
        html += QString("<tr><td align='center'>%1</td><td></td><td></td><td></td><td></td></tr>").arg(round);
    html += "</table>";
    for (const auto &value : files) {
        const auto file = value.toMap();
        const auto name = file["name"].toString();
        const auto kept = opponentFile(name);
        html += nextPage + ("<h1>" + esc(name)) + (file["elo"].toInt() > 0 ? " <small>(" + file["elo"].toString() + ")</small>" : "") + "</h1>";
        if (const auto plan = kept["planned"].toMap()["line"].toString(); !plan.isEmpty())
            html += "<h2>" + esc(tr("La ligne prévue")) + "</h2><p>" + esc(plan) + "</p>";
        if (const auto notes = kept["notes"].toString(); !notes.trimmed().isEmpty())
            html += "<h2>" + esc(tr("Vos notes")) + "</h2>" + paragraphs(notes);
        QString columns;
        for (const auto &[key, label] : {std::pair{"white", tr("Avec les Blancs")}, {"black", tr("Avec les Noirs")}}) {
            QString column;
            for (const auto &row : file[key].toList()) {
                const auto line = row.toMap();
                t64::Game game;
                QStringList written;
                int node = 0;
                try {
                    for (const auto &token : line["line"].toString().split(' ', Qt::SkipEmptyParts)) {
                        const auto san = token.section('.', -1);
                        if (san.isEmpty())
                            continue;
                        node = game.playSan(node, san.toStdString());
                        written << (token.contains('.') ? token.section('.', 0, 0) + "." : QString()) + moveText(san.toStdString());
                    }
                } catch (const std::exception &) {
                    continue; // une ligne illisible ne prive pas des autres
                }
                column += "<p><b>" + esc(written.join(' ')) + "</b><br>" + esc(counted(tr("%1 partie(s) · %2 %").arg(line["games"].toInt()).arg(line["score"].toInt()))) + "</p>" +
                          t64::diagramHtml(QString::fromStdString(game.nodes[size_t(node)].fen), 16);
            }
            if (!column.isEmpty())
                columns += "<td valign='top' width='50%'><h2>" + esc(label) + "</h2>" + column + "</td>";
        }
        html += columns.isEmpty() ? "<p>" + esc(tr("Aucune partie de ce joueur dans votre bibliothèque.")) + "</p>" : "<table width='100%'><tr>" + columns + "</tr></table>";
        QStringList weak;
        for (const auto &row : withOpeningNames(file["weak"].toList()))
            weak << tr("%1 (%2 %)").arg(row.toMap()["eco"].toString() + " " + row.toMap()["name"].toString()).arg(row.toMap()["score"].toInt());
        if (!weak.isEmpty())
            html += "<p><b>" + esc(tr("Ouvertures où il marque peu")) + "</b> : " + esc(weak.join(", ")) + "</p>";
        if (const auto met = file["met"].toList(); !met.isEmpty()) {
            QStringList games;
            for (const auto &row : met) {
                const auto game = row.toMap();
                const double points = game["points"].toDouble();
                games << game["date"].toString() + " " + (points == 1 ? "1" : points == .5 ? "½" : points == 0 ? "0" : "*");
            }
            html += "<p><b>" + esc(tr("Vos rencontres")) + "</b> : " + esc(games.join(" · ")) + "</p>";
        }
    }
    for (const auto &id : wanted["repertoires"].toList())
        html += nextPage + repertoireSheetHtml(id.toLongLong());
    t64::printHtml(path, title, html, {.font = QFont("DejaVu Sans", 9)});
}

// — La fiche d'une séance : les énoncés pour les élèves, les solutions à part —

void Controller::exportLesson(const QString &url, const QVariantMap &lesson) {
    try {
        const auto items = lesson["items"].toList();
        require(!items.isEmpty(), "Ajoutez au moins une position.");
        const auto title = lesson["title"].toString().simplified().left(200);
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        QString html = "<h1>" + esc(title.isEmpty() ? tr("Séance d’entraînement") : title) + "</h1><p>" + esc(tr("Nom : ")) + "______________________________ &nbsp; " +
                       esc(tr("Date : ")) + "______________ &nbsp; " + esc(tr("Durée : %1 min").arg(std::clamp(lesson["minutes"].toInt(), 5, 600))) + "</p>";
        if (const auto goal = lesson["goal"].toString().trimmed(); !goal.isEmpty())
            html += "<h2>" + esc(tr("Objectif")) + "</h2>" + paragraphs(goal.left(2000));
        // Deux exercices par rangée, avec de quoi écrire.
        html += "<table width='100%' cellpadding='6'>";
        QString solutions;
        for (qsizetype i = 0; i < items.size() && i < 60; ++i) {
            const auto item = items[i].toMap();
            const auto board = t64::checkedBoard(item["fen"].toString().toStdString());
            const auto fen = QString::fromStdString(board.getFen());
            const auto text = item["text"].toString().trimmed();
            html += (i % 2 ? QString() : QString("<tr>")) + "<td width='50%' valign='top'><b>" + QString::number(i + 1) + ".</b> " +
                    esc(board.sideToMove() == chess::Color::WHITE ? tr("Les Blancs jouent") : tr("Les Noirs jouent")) + t64::diagramHtml(fen, 26) +
                    (text.isEmpty() ? QString() : paragraphs(text)) + "<p>______________________________</p><p>______________________________</p></td>" +
                    (i % 2 || i + 1 == items.size() ? "</tr>" : "");
            QStringList sans;
            t64::Game game(fen.toStdString());
            int node = 0;
            for (const auto &uci : item["solution"].toString().split(' ', Qt::SkipEmptyParts)) {
                node = game.play(node, uci.toStdString());
                sans << QString::fromStdString(game.nodes[size_t(node)].san);
            }
            solutions += "<p><b>" + QString::number(i + 1) + ".</b> " +
                         esc(sans.isEmpty() ? tr("à discuter ensemble") : t64::numberedLine(fen, sans, frenchNotation(), int(sans.size()))) + "</p>";
        }
        html += "</table>";
        if (lesson["solutions"].toBool())
            html += nextPage + ("<h1>" + esc(tr("Solutions"))) + "</h1>" + solutions;
        t64::printHtml(path, title, html);
        emit message(tr("Fiche de séance enregistrée."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// — Le club : un diplôme par joueur, et les feuilles à remplir à chaque table —

void Controller::exportDiplomas(int index, const QVariantMap &wanted, const QString &url) {
    try {
        const auto t = settings_.value("clubTournaments").toList().value(index).toMap();
        auto standings = clubStandings(index);
        require(!standings.isEmpty(), "Ce tournoi n’a pas encore de classement.");
        if (const int first = wanted["first"].toInt(); first > 0)
            standings = standings.mid(0, first);
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        const auto date = QDate::fromString(t["date"].toString(), Qt::ISODate);
        const QLocale locale;
        t64::printPdf(path, t["name"].toString(), {.orientation = QPageLayout::Landscape}, [&](QPdfWriter &writer) {
            QPainter painter(&writer);
            painter.setRenderHint(QPainter::Antialiasing);
            const QRectF page = painter.viewport();
            const auto write = [&](double top, double height, double size, const QString &text, bool bold = false) {
                // Un nom très long se réduit au lieu de sortir du cadre.
                QFont font("IBM Plex Sans");
                font.setBold(bold);
                const QRectF line(page.width() * .09, page.height() * top, page.width() * .82, page.height() * height);
                for (double pixels = page.height() * size;; pixels *= .92) {
                    font.setPixelSize(std::max(8, int(pixels)));
                    if (pixels <= 8 || QFontMetricsF(font).horizontalAdvance(text) <= line.width())
                        break;
                }
                painter.setFont(font);
                painter.drawText(line, Qt::AlignCenter, text);
            };
            for (qsizetype i = 0; i < standings.size(); ++i) {
                const auto row = standings[i].toMap();
                const int rank = row["rank"].toInt();
                if (i)
                    writer.newPage();
                // Or, argent, bronze, puis une encre sobre pour tous les autres.
                const QColor metal = rank == 1 ? QColor("#b8902f") : rank == 2 ? QColor("#7f8790") : rank == 3 ? QColor("#9a6238") : QColor("#3f4f5e");
                const double edge = page.height() * .035;
                painter.setPen(QPen(metal, edge * .22));
                painter.drawRect(page.adjusted(edge, edge, -edge, -edge));
                painter.setPen(QPen(metal, edge * .06));
                painter.drawRect(page.adjusted(edge * 1.5, edge * 1.5, -edge * 1.5, -edge * 1.5));
                painter.setPen(metal);
                write(.1, .13, .1, tr("Diplôme"), true);
                painter.setPen(QColor("#222222"));
                write(.25, .07, .034, tr("décerné à"));
                write(.33, .14, .09, row["name"].toString(), true);
                write(.5, .08, .045, rank == 1 ? tr("Première place") : tr("%1e place sur %2").arg(rank).arg(t["players"].toList().size()));
                const double score = row["score"].toDouble();
                write(.58, .07, .034, tr("%1 points en %2 parties").arg((score == .5 ? QString() : QString::number(int(score))) + (score != int(score) ? "½" : "")).arg(row["games"].toInt()));
                write(.67, .07, .038, t["name"].toString());
                if (date.isValid())
                    write(.74, .05, .028, locale.toString(date, QLocale::LongFormat));
                painter.setPen(QPen(QColor("#777777"), 1));
                const double y = page.height() * .87, half = page.width() * .11;
                painter.drawLine(QPointF(page.center().x() - half, y), QPointF(page.center().x() + half, y));
                write(.875, .05, .024, wanted["signature"].toString().simplified().left(80));
            }
        });
        emit message(counted(tr("%1 diplôme(s) prêt(s) à imprimer.").arg(standings.size())));
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::exportResultSlips(int index, int round, const QString &url) {
    try {
        const auto t = settings_.value("clubTournaments").toList().value(index).toMap();
        const auto games = t["pairings"].toList().value(round).toList();
        const auto players = t["players"].toList();
        QStringList slips;
        for (int board = 0; board < games.size(); ++board) {
            const auto game = games[board].toMap();
            if (game["black"].toInt() < 0)
                continue;
            const auto name = [&](const char *side) { return esc(players.value(game[side].toInt()).toMap()["name"].toString()); };
            slips << "<h3>" + esc(t["name"].toString()) + "</h3><p>" + esc(tr("Ronde %1 · table %2").arg(round + 1).arg(board + 1)) +
                         "</p><table width='95%' cellpadding='6' border='1' cellspacing='0'><tr><th width='50%'>" + esc(tr("Blancs")) + "</th><th width='50%'>" + esc(tr("Noirs")) +
                         "</th></tr><tr><td align='center'><b>" + name("white") + "</b></td><td align='center'><b>" + name("black") +
                         "</b></td></tr><tr><td align='center' colspan='2' style='font-size:14pt'>1-0 &nbsp; ☐ &nbsp;&nbsp;&nbsp; ½-½ &nbsp; ☐ &nbsp;&nbsp;&nbsp; 0-1 &nbsp; ☐</td></tr><tr><td>" +
                         esc(tr("Signature")) + "<br><br></td><td>" + esc(tr("Signature")) + "<br><br></td></tr></table>";
        }
        require(!slips.isEmpty(), "Aucune table dans cette ronde.");
        QString html = "<table width='100%' cellpadding='10'>";
        for (qsizetype i = 0; i < slips.size(); i += 2)
            html += "<tr><td width='50%' valign='top'>" + slips[i] + "</td><td width='50%' valign='top'>" + slips.value(i + 1) + "</td></tr>";
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        t64::printHtml(path, t["name"].toString(), html + "</table>", {.font = QFont("DejaVu Sans", 9)});
        emit message(tr("Feuilles de résultats prêtes à imprimer."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
