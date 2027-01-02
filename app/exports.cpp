// SPDX-License-Identifier: AGPL-3.0-or-later
// Imprimer et montrer : PDF, diagrammes, GIF, vidéo.
#include "controller.h"
#include "helpers.h"
#include "accuracy.h"
#include "diagram_reader.h"
#include "gif.h"
#include "move_notation.h"
#include "opening_names.h"
#include "video.h"
#include <QFile>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QTextDocument>
#include <QUrl>
#include <algorithm>
#include <array>
#include <cmath>
using t64::require;

void Controller::exportPlayerPdf(const QString &url) {
    try {
        require(!playerProfile_.value("name").toString().isEmpty(), "Choisissez d’abord un joueur.");
        const auto &p = playerProfile_;
        db_->validateOutputPath(localPath(url));
        QSaveFile file(localPath(url));
        require(file.open(QIODevice::WriteOnly), file.errorString());
        {
            QPdfWriter writer(&file);
            writer.setResolution(96);
            writer.setPageSize(QPageSize(QPageSize::A4));
            writer.setTitle(tr("Dossier : %1").arg(p["name"].toString()));
            QTextDocument doc;
            doc.setDefaultFont(QFont("DejaVu Sans", 10));
            const auto e = [](const QVariant &v) { return v.toString().toHtmlEscaped(); };
            QString html = "<h1>" + e(p["name"]) + "</h1><p>" +
                           counted(tr("%1 partie(s) · Elo récent : %2 · score %3 %")
                               .arg(p["games"].toInt())
                               .arg(e(p["elo"]))
                               .arg(qRound(p["score"].toDouble()))) +
                           "</p>";
            const auto rep = p["repertoire"].toMap();
            const auto table = [&](const QString &title, const QVariantList &rows) {
                if (rows.isEmpty())
                    return;
                html += "<h2>" + title.toHtmlEscaped() +
                        "</h2><table cellpadding='3' border='1' cellspacing='0'><tr><th>" + tr("Ligne") +
                        "</th><th>" + tr("Parties") + "</th><th>" + tr("Score") + "</th></tr>";
                for (const auto &v : rows) {
                    const auto r = v.toMap();
                    html += "<tr><td>" + e(r["line"]) + "</td><td align='right'>" + e(r["games"]) +
                            "</td><td align='right'>" + e(r["score"]) + " %</td></tr>";
                }
                html += "</table>";
            };
            table(tr("Lignes régulières avec les Blancs"), rep["white"].toList());
            table(tr("Lignes régulières avec les Noirs"), rep["black"].toList());
            const auto years = rep["years"].toList();
            if (!years.isEmpty()) {
                html += "<h2>" + tr("Évolution de ses choix").toHtmlEscaped() +
                        "</h2><table cellpadding='3' border='1' cellspacing='0'><tr><th>" + tr("Année") +
                        "</th><th>" + tr("Blancs") + "</th><th>" + tr("Noirs") + "</th></tr>";
                for (const auto &v : years) {
                    const auto y = v.toMap();
                    const auto cell = [&](const QVariantMap &m) {
                        return m.isEmpty()
                                   ? QString("—")
                                   : e(m["move"]) +
                                         QString(" (%1/%2)").arg(m["games"].toInt()).arg(m["total"].toInt());
                    };
                    html += "<tr><td>" + e(y["year"]) + "</td><td>" + cell(y["white"].toMap()) + "</td><td>" +
                            cell(y["black"].toMap()) + "</td></tr>";
                }
                html += "</table>";
            }
            const auto recent = p["recent"].toList();
            if (!recent.isEmpty()) {
                html += "<h2>" + tr("Parties récentes").toHtmlEscaped() + "</h2><ul>";
                for (int i = 0; i < std::min(20, int(recent.size())); ++i) {
                    const auto g = recent[i].toMap();
                    html += "<li>" + e(g["date"]) + " · " + e(g["white"]) + " – " + e(g["black"]) + " · " +
                            e(g["result"]) +
                            (g["eco"].toString().isEmpty() ? QString() : " · " + e(g["eco"])) + "</li>";
                }
                html += "</ul>";
            }
            html += "<p style='color:#666'>" +
                    tr("Dossier établi par Trait64 depuis votre bibliothèque locale.").toHtmlEscaped() +
                    "</p>";
            doc.setHtml(html);
            doc.setPageSize(writer.pageLayout().paintRectPixels(writer.resolution()).size());
            doc.print(&writer);
        }
        require(file.commit(), file.errorString());
        emit message(tr("Dossier PDF enregistré."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
// Le rapport d'une étude, à composer : en-têtes, commentaires, variantes, et des
// diagrammes nulle part, à la position affichée, aux coups marqués [#] ou de plus tous
// les dix coups.
namespace {
// Un diagramme en tableau HTML, pour les PDF : QTextDocument ne dessine ni SVG ni grille CSS.
QString boardTable(const chess::Board &board, bool flipped, int cell) {
    const QString glyphs = "♙♘♗♖♕♔♟♞♝♜♛♚";
    QString html = "<table cellspacing='0' cellpadding='0' style='margin:6px 0'>";
    for (int row = 7; row >= 0; --row) {
        html += "<tr>";
        for (int col = 0; col < 8; ++col) {
            const int square = flipped ? (7 - row) * 8 + 7 - col : row * 8 + col;
            const auto p = board.at(chess::Square(square));
            const QString piece = p == chess::Piece::NONE
                                      ? " "
                                      : QString(glyphs[int(p.type()) + (p.color() == chess::Color::WHITE ? 0 : 6)]);
            html += QString("<td width='%1' height='%1' align='center' bgcolor='%2' "
                            "style='font-size:%3pt;color:#111'>%4</td>")
                        .arg(cell)
                        .arg((row + col) % 2 ? "#eee4d0" : "#9ca88e")
                        .arg(cell * 2 / 3)
                        .arg(piece);
        }
        html += "</tr>";
    }
    return html + "</table>";
}
} // namespace

void Controller::exportStudyPdf(const QString &url, const QVariantMap &options) {
    try {
        db_->validateOutputPath(localPath(url));
        const bool headers = options.value("headers", true).toBool();
        const bool comments = options.value("comments", true).toBool();
        const bool variations = options.value("variations", true).toBool();
        const auto diagrams = options.value("diagrams", "current").toString();
        QSaveFile file(localPath(url));
        require(file.open(QIODevice::WriteOnly), file.errorString());
        {
            QPdfWriter writer(&file);
            writer.setResolution(96);
            writer.setPageSize(QPageSize(QPageSize::A4));
            writer.setTitle(state_.value("title").toString());
            QTextDocument doc;
            doc.setDefaultFont(QFont("DejaVu Sans", 10));
            const auto boardHtml = [&](int node, int cell) { return boardTable(game_.boardAt(node), flipped_, cell); };
            QString html = "<h1>" + state_.value("title").toString().toHtmlEscaped() + "</h1>";
            if (headers) {
                html += "<table cellpadding='2'>";
                for (const auto &[tag, label] : {std::pair{"White", tr("Blancs")},
                                                 {"Black", tr("Noirs")},
                                                 {"Event", tr("Tournoi")},
                                                 {"Date", tr("Date")},
                                                 {"Result", tr("Résultat")}}) {
                    const auto it = game_.tags.find(tag);
                    if (it != game_.tags.end() && !it->second.empty() &&
                        it->second.find('?') == std::string::npos)
                        html += "<tr><td><b>" + label.toHtmlEscaped() + "</b></td><td>" +
                                qs(it->second).toHtmlEscaped() + "</td></tr>";
                }
                html += "</table><p>" + state_.value("opening").toString().toHtmlEscaped() + "</p>";
            }
            if (diagrams == "current")
                html += boardHtml(node_, 35) + "<p>" + qs(game_.nodes[node_].fen).toHtmlEscaped() + "</p>";
            // La notation coule en paragraphes : la ligne principale d'un bloc, chaque
            // variante en retrait, un diagramme coupant le paragraphe là où il tombe.
            QString paragraph;
            int depth = 0;
            const auto flush = [&] {
                if (!paragraph.isEmpty())
                    html += "<p style='margin-left:" + QString::number(std::min(8, depth) * 14) + "px'>" +
                            paragraph + "</p>";
                paragraph.clear();
            };
            for (const auto &v : notation()) {
                const auto n = v.toMap();
                const int id = n["id"].toInt(), level = n["depth"].toInt();
                if (level > 0 && !variations)
                    continue;
                if (level != depth)
                    flush();
                depth = level;
                if (id > 0)
                    paragraph +=
                        (level ? "" : "<b>") + n["text"].toString().toHtmlEscaped() + (level ? " " : "</b> ");
                if (comments && !n["comment"].toString().isEmpty())
                    paragraph +=
                        "<i>" + n["comment"].toString().toHtmlEscaped().replace("\n", "<br>") + "</i> ";
                const bool marked = id > 0 && (t64::hasDiagram(game_.nodes[id]) ||
                                               game_.nodes[id].comment.find("[#]") != std::string::npos);
                const bool tenth =
                    diagrams == "every" && level == 0 && id > 0 &&
                    t64::checkedBoard(game_.nodes[id].fen, game_.chess960).fullMoveNumber() % 10 == 0 &&
                    game_.boardAt(id).sideToMove() == chess::Color::WHITE;
                if ((diagrams == "marked" || diagrams == "every") && (marked || tenth)) {
                    flush();
                    html += boardHtml(id, 26);
                }
            }
            flush();
            doc.setHtml(html);
            doc.print(&writer);
        }
        require(file.commit(), file.errorString());
        emit message(tr("Étude exportée en PDF."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
// Le rapport d'analyse : précision par phase, courbe d'évaluation, moments clés en
// diagrammes avec le coup préféré du moteur, puis toutes les fautes de la partie.
void Controller::exportReviewPdf(const QString &url) {
    try {
        require(!review_.isEmpty(), tr("Analysez d’abord la partie (Revue de partie)."));
        db_->validateOutputPath(localPath(url));
        QSaveFile file(localPath(url));
        require(file.open(QIODevice::WriteOnly), file.errorString());
        {
            QPdfWriter writer(&file);
            writer.setResolution(96);
            writer.setPageSize(QPageSize(QPageSize::A4));
            writer.setTitle(state_.value("title").toString());
            QTextDocument doc;
            doc.setDefaultFont(QFont("DejaVu Sans", 10));
            const auto e = [](const QVariant &v) { return v.toString().toHtmlEscaped(); };
            const auto tag = [&](const char *name) {
                const auto it = game_.tags.find(name);
                return it == game_.tags.end() ? QString() : qs(it->second).toHtmlEscaped();
            };
            QString html = "<h1>" + e(state_["title"]) + "</h1><p>" + tag("Event") + " " + tag("Date") + " — " +
                           tag("Result") + "<br>" + e(state_["opening"]) + "</p>";
            // La précision, par camp et par phase.
            html += "<h2>" + tr("Précision").toHtmlEscaped() + "</h2><table cellpadding='4' border='0'><tr><th></th>";
            const QStringList phases{"opening", "middlegame", "endgame", "all"};
            for (const auto &label : {tr("Ouverture"), tr("Milieu de partie"), tr("Finale"), tr("Partie")})
                html += "<th>" + label.toHtmlEscaped() + "</th>";
            html += "<th>" + tr("Gaffes").toHtmlEscaped() + "</th><th>" + tr("Erreurs").toHtmlEscaped() + "</th><th>" +
                    tr("Imprécisions").toHtmlEscaped() + "</th></tr>";
            for (const auto &[side, name] : {std::pair{"white", tr("Blancs")}, {"black", tr("Noirs")}}) {
                const auto s = reviewAccuracy_.value(side).toMap();
                html += "<tr><td><b>" + name.toHtmlEscaped() + "</b></td>";
                for (const auto &phase : phases)
                    html += "<td align='center'>" + (s[phase].isNull() ? QString("–") : s[phase].toString() + " %") + "</td>";
                html += "<td align='center'>" + e(s["blunders"]) + "</td><td align='center'>" + e(s["mistakes"]) +
                        "</td><td align='center'>" + e(s["inaccuracies"]) + "</td></tr>";
            }
            html += "</table>";
            // La courbe d'évaluation, dessinée en image (±5 pions, les Blancs en haut).
            QImage graph(1400, 360, QImage::Format_RGB32);
            graph.fill(QColor("#f6f4ef"));
            {
                QPainter painter(&graph);
                painter.setRenderHint(QPainter::Antialiasing);
                const int count = int(review_.size());
                const auto y = [&](double score) { return 180 - std::clamp(score, -5.0, 5.0) * 34; };
                QPainterPath path;
                path.moveTo(0, 180);
                for (int i = 0; i < count; ++i)
                    path.lineTo(1400.0 * (i + 1) / count, y(review_[i].toMap()["score"].toDouble()));
                path.lineTo(1400, 180);
                painter.fillPath(path, QColor("#e9e4d8"));
                painter.setPen(QPen(QColor("#9a958a"), 1));
                painter.drawLine(0, 180, 1400, 180);
                painter.setPen(QPen(QColor("#2b3a35"), 3));
                painter.drawPath(path);
                for (int i = 0; i < count; ++i) {
                    const auto quality = review_[i].toMap()["quality"].toString();
                    const QColor color = quality == "blunder" ? QColor("#c0392b") : quality == "mistake" ? QColor("#e67e22") : QColor();
                    if (color.isValid()) {
                        painter.setBrush(color);
                        painter.setPen(Qt::NoPen);
                        painter.drawEllipse(QPointF(1400.0 * (i + 1) / count, y(review_[i].toMap()["score"].toDouble())), 7, 7);
                    }
                }
            }
            doc.addResource(QTextDocument::ImageResource, QUrl("t64://graph"), graph);
            html += "<h2>" + tr("Évaluation").toHtmlEscaped() + "</h2><img src='t64://graph' width='600' height='154'>";
            // Les moments clés, chacun avec la position et le coup préféré du moteur.
            const auto story = reviewAccuracy_.value("story").toMap();
            const auto moments = story["moments"].toList();
            if (!moments.isEmpty()) {
                html += "<h2>" + tr("Moments clés").toHtmlEscaped() + "</h2>";
                for (const auto &value : moments) {
                    const auto m = value.toMap();
                    const int node = m["node"].toInt();
                    QString fen;
                    for (const auto &row : review_)
                        if (row.toMap()["node"].toInt() == node)
                            fen = row.toMap()["fen"].toString();
                    if (!fen.isEmpty())
                        html += boardTable(t64::checkedBoard(fen.toStdString(), game_.chess960), m["side"] == "black", 26);
                    html += "<p><b>" + e(m["move"]) + "</b> — " +
                            tr("les chances de gain passent de %1 % à %2 %.").arg(m["before"].toInt()).arg(m["after"].toInt()).toHtmlEscaped();
                    if (!m["best"].toString().isEmpty())
                        html += " " + tr("Le moteur préférait %1.").arg(m["best"].toString()).toHtmlEscaped();
                    html += "</p>";
                }
            }
            // Toutes les fautes, dans l'ordre de la partie.
            QString faults;
            for (const auto &value : review_) {
                const auto r = value.toMap();
                const auto quality = r["quality"].toString();
                if (quality != "blunder" && quality != "mistake" && quality != "inaccuracy")
                    continue;
                const auto board = t64::checkedBoard(r["fen"].toString().toStdString(), game_.chess960);
                const auto number = QString::number(board.fullMoveNumber()) + (r["white"].toBool() ? ". " : "... ");
                QString best;
                if (const auto uci = r["best"].toString(); !uci.isEmpty()) {
                    const auto move = chess::uci::uciToMove(board, uci.toStdString());
                    if (move != chess::Move::NO_MOVE)
                        best = t64::displaySan(chess::uci::moveToSan(board, move), frenchNotation());
                }
                const auto kind = quality == "blunder" ? tr("gaffe") : quality == "mistake" ? tr("erreur") : tr("imprécision");
                faults += "<tr><td>" + number.toHtmlEscaped() + e(r["move"]) + "</td><td>" + kind.toHtmlEscaped() +
                          "</td><td>" + e(r["eval"]) + "</td><td>" + best.toHtmlEscaped() + "</td></tr>";
            }
            if (!faults.isEmpty())
                html += "<h2>" + tr("Fautes").toHtmlEscaped() + "</h2><table cellpadding='3'><tr><th align='left'>" +
                        tr("Coup").toHtmlEscaped() + "</th><th align='left'>" + tr("Nature").toHtmlEscaped() +
                        "</th><th align='left'>" + tr("Évaluation").toHtmlEscaped() + "</th><th align='left'>" +
                        tr("Meilleur coup").toHtmlEscaped() + "</th></tr>" + faults + "</table>";
            html += "<p style='color:#777'>" + tr("Analyse : %1.").arg(review_.first().toMap()["engine"].toString()).toHtmlEscaped() + "</p>";
            doc.setHtml(html);
            doc.print(&writer);
        }
        require(file.commit(), file.errorString());
        emit message(tr("Rapport d’analyse exporté en PDF."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
QByteArray Controller::diagramSvg() const {
    // Same geometry, colours, pieces and annotations as the PNG export, as scalable vectors.
    const auto pref = preferences();
    const int margin = 32, cell = 96, size = 8 * cell + 2 * margin;
    auto esc = [](QString text) {
        return text.replace('&', "&amp;").replace('<', "&lt;").replace('"', "&quot;");
    };
    QString svg =
        QString(
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%1\" height=\"%1\" viewBox=\"0 0 %1 %1\">\n"
            "<rect width=\"%1\" height=\"%1\" fill=\"%2\"/>\n")
            .arg(size)
            .arg(esc(pref["background"].toString()));
    const auto board = game_.boardAt(node_);
    const auto style = pref["pieceStyle"].toString();
    int pieceIndex = 0;
    for (int row = 0; row < 8; ++row)
        for (int col = 0; col < 8; ++col) {
            const int sq = flipped_ ? row * 8 + 7 - col : (7 - row) * 8 + col;
            const int x = margin + col * cell, y = margin + row * cell;
            svg += QString("<rect x=\"%1\" y=\"%2\" width=\"%3\" height=\"%3\" fill=\"%4\"/>\n")
                       .arg(x)
                       .arg(y)
                       .arg(cell)
                       .arg(esc(pref[(row + col) % 2 ? "boardDark" : "boardLight"].toString()));
            const auto piece = board.at(chess::Square(sq));
            if (piece == chess::Piece::NONE)
                continue;
            const bool white = piece.color() == chess::Color::WHITE;
            if (style == "unicode") {
                svg += QString(
                           "<text x=\"%1\" y=\"%2\" font-family=\"DejaVu Sans\" font-size=\"66\" fill=\"%3\" "
                           "stroke=\"#26372e\" stroke-width=\"1.5\">%4</text>\n")
                           .arg(x + 10)
                           .arg(y + cell - 18)
                           .arg(white ? "#fffaf0" : "#23302e")
                           .arg(QString("♟♞♝♜♛♚")[int(piece.type())]);
                continue;
            }
            const auto code = (white ? QString("w") : QString("b")) + QString("PNBRQK")[int(piece.type())];
            QFile file(style == "custom" ? pref["customPiecePath"].toString() + "/" + code + ".svg"
                                         : ":/assets/pieces/" + style + "/" + code + ".svg");
            require(file.open(QIODevice::ReadOnly), "Pièce illisible pendant l’export.");
            QString piece_svg = QString::fromUtf8(file.readAll());
            piece_svg.remove(QRegularExpression("<\\?xml[^>]*\\?>|<!DOCTYPE[^>]*>"));
            const auto root = QRegularExpression("<svg\\b[^>]*>").match(piece_svg);
            const auto end = piece_svg.lastIndexOf("</svg>");
            require(root.hasMatch() && end > root.capturedEnd(0), "Pièce SVG invalide.");
            const auto tag = root.captured(0);
            // A group, not a nested <svg>: SVG Tiny renderers (Qt, many printers) ignore nesting.
            double box[4] = {0, 0, 45, 45};
            const auto view = QRegularExpression("viewBox=\"([^\"]+)\"").match(tag);
            if (view.hasMatch()) {
                const auto parts = view.captured(1).split(QRegularExpression("[\\s,]+"), Qt::SkipEmptyParts);
                for (int k = 0; k < 4 && k < parts.size(); ++k)
                    box[k] = parts[k].toDouble();
            } else {
                for (const auto &[name, slot] : {std::pair{"width", 2}, std::pair{"height", 3}}) {
                    const auto m = QRegularExpression(QString("\\b%1=\"([0-9.]+)").arg(name)).match(tag);
                    if (m.hasMatch())
                        box[slot] = m.captured(1).toDouble();
                }
            }
            const double scale = (cell - 8) / std::max(1.0, std::max(box[2], box[3]));
            piece_svg = QString("<g transform=\"translate(%1 %2) scale(%3) translate(%4 %5)\">")
                            .arg(x + 4)
                            .arg(y + 4)
                            .arg(scale)
                            .arg(-box[0])
                            .arg(-box[1]) +
                        piece_svg.mid(root.capturedEnd(0), end - root.capturedEnd(0)) + "</g>";
            // Dégradés, masques et classes de style : des noms propres à chaque pièce, sinon la
            // dernière dessinée donnerait ses couleurs aux autres.
            const auto prefix = QString("p%1-").arg(pieceIndex++);
            static const QRegularExpression sheet("<style[^>]*>.*?</style>", QRegularExpression::DotMatchesEverythingOption),
                selector("\\.([A-Za-z_][\\w-]*)(?=[^{}]*\\{)"), classes("\\bclass=\"([^\"]+)\"");
            if (const auto css = sheet.match(piece_svg); css.hasMatch()) {
                auto rules = css.captured();
                rules.replace(selector, "." + prefix + "\\1");
                piece_svg.replace(css.capturedStart(), css.capturedLength(), rules);
                QList<QRegularExpressionMatch> named;
                for (auto all = classes.globalMatch(piece_svg); all.hasNext();)
                    named.prepend(all.next());
                for (const auto &found : std::as_const(named))
                    piece_svg.replace(found.capturedStart(), found.capturedLength(),
                                      "class=\"" + prefix + found.captured(1).simplified().replace(' ', " " + prefix) + "\"");
            }
            piece_svg.replace(QRegularExpression("\\bid=\"([^\"]+)\""), "id=\"" + prefix + "\\1\"");
            piece_svg.replace(QRegularExpression("url\\(#([^)]+)\\)"), "url(#" + prefix + "\\1)");
            piece_svg.replace(QRegularExpression("href=\"#([^\"]+)\""), "href=\"#" + prefix + "\\1\"");
            svg += piece_svg.trimmed() + "\n";
        }
    auto center = [&](const QString &square) {
        const int n = (square[1].unicode() - '1') * 8 + square[0].unicode() - 'a';
        const int row = flipped_ ? n / 8 : 7 - n / 8, col = flipped_ ? 7 - n % 8 : n % 8;
        return QPointF(margin + (col + .5) * cell, margin + (row + .5) * cell);
    };
    const QMap<QString, QString> colours{
        {"G", "#599c46"}, {"R", "#d75050"}, {"B", "#4289cc"}, {"Y", "#dcac35"}};
    for (const auto &v : annotations()) {
        const auto a = v.toMap();
        const auto colour = colours.value(a["color"].toString(), "#599c46");
        const auto from = center(a["from"].toString()), to = center(a["to"].toString());
        if (from == to) {
            svg += QString(
                       "<circle cx=\"%1\" cy=\"%2\" r=\"38\" fill=\"none\" stroke=\"%3\" stroke-width=\"10\" "
                       "stroke-opacity=\".8\"/>\n")
                       .arg(from.x())
                       .arg(from.y())
                       .arg(colour);
            continue;
        }
        const double angle = std::atan2(to.y() - from.y(), to.x() - from.x());
        const QPointF base = to - QPointF(18 * std::cos(angle), 18 * std::sin(angle));
        const QPointF left = to - QPointF(30 * std::cos(angle - .5), 30 * std::sin(angle - .5));
        const QPointF right = to - QPointF(30 * std::cos(angle + .5), 30 * std::sin(angle + .5));
        svg +=
            QString(
                "<g fill=\"%1\" stroke=\"%1\" opacity=\".8\"><line x1=\"%2\" y1=\"%3\" x2=\"%4\" y2=\"%5\" "
                "stroke-width=\"10\" stroke-linecap=\"round\"/><polygon stroke=\"none\" points=\"%6,%7 %8,%9 "
                "%10,%11\"/></g>\n")
                .arg(colour)
                .arg(from.x())
                .arg(from.y())
                .arg(base.x())
                .arg(base.y())
                .arg(to.x())
                .arg(to.y())
                .arg(left.x())
                .arg(left.y())
                .arg(right.x())
                .arg(right.y());
    }
    if (pref["coordinates"].toBool())
        for (int i = 0; i < 8; ++i) {
            svg += QString("<text x=\"%1\" y=\"%2\" font-family=\"DejaVu Sans\" font-size=\"17\" fill=\"%3\" "
                           "text-anchor=\"middle\">%4</text>\n")
                       .arg(margin + i * cell + cell / 2)
                       .arg(size - margin / 2 + 6)
                       .arg(esc(pref["foreground"].toString()))
                       .arg(QChar('a' + (flipped_ ? 7 - i : i)));
            svg += QString("<text x=\"%1\" y=\"%2\" font-family=\"DejaVu Sans\" font-size=\"17\" fill=\"%3\" "
                           "text-anchor=\"middle\">%4</text>\n")
                       .arg(margin / 2)
                       .arg(margin + i * cell + cell / 2 + 6)
                       .arg(esc(pref["foreground"].toString()))
                       .arg(flipped_ ? i + 1 : 8 - i);
        }
    return (svg + "</svg>\n").toUtf8();
}
namespace {
// L'échiquier dessiné avec l'apparence choisie : pièces, flèches, dernier coup, coordonnées.
// pieces garde les pièces déjà lues, pour qu'une animation ne relise pas les SVG ; `hidden`
// est une case à laisser vide, celle d'une pièce en plein mouvement.
QImage paintDiagram(const QVariantMap &pref, const chess::Board &board, bool flipped, const QVariantList &arrows,
                    int cell, const QString &lastMove, QHash<QString, QImage> &pieces, int hidden = -1) {
    const int margin = pref["coordinates"].toBool() ? cell / 3 : cell / 8, size = 8 * cell + 2 * margin;
    QImage diagram(size, size, QImage::Format_ARGB32_Premultiplied);
    diagram.fill(QColor(pref["background"].toString()));
    QPainter painter(&diagram);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto squareAt = [&](int sq) {
        const int row = flipped ? sq / 8 : 7 - sq / 8, col = flipped ? 7 - sq % 8 : sq % 8;
        return QRect(margin + col * cell, margin + row * cell, cell, cell);
    };
    const auto index = [](QStringView name) { return (name[1].unicode() - '1') * 8 + name[0].unicode() - 'a'; };
    for (int sq = 0; sq < 64; ++sq) {
        const QRect box = squareAt(sq);
        painter.fillRect(box, QColor(pref[(sq / 8 + sq % 8) % 2 ? "boardLight" : "boardDark"].toString()));
    }
    if (lastMove.size() >= 4)
        for (const int sq : {index(QStringView(lastMove).mid(0, 2)), index(QStringView(lastMove).mid(2, 2))})
            painter.fillRect(squareAt(sq), QColor(255, 214, 64, 90));
    const auto style = pref["pieceStyle"].toString();
    for (int sq = 0; sq < 64; ++sq) {
        const auto piece = board.at(chess::Square(sq));
        if (piece == chess::Piece::NONE || sq == hidden)
            continue;
        const QRect box = squareAt(sq);
        const bool white = piece.color() == chess::Color::WHITE;
        const QString code = (white ? QString("w") : QString("b")) + QString("PNBRQK")[int(piece.type())];
        if (style == "unicode") {
            QPainterPath outline;
            outline.addText(box.left() + cell * .1, box.bottom() - cell * .19, QFont("DejaVu Sans", cell * 5 / 8),
                            QString("♟♞♝♜♛♚")[int(piece.type())]);
            painter.setPen(QPen(QColor("#26372e"), cell / 64.));
            painter.setBrush(white ? QColor("#fffaf0") : QColor("#23302e"));
            painter.drawPath(outline);
            continue;
        }
        auto &image = pieces[code];
        if (image.isNull()) {
            QImageReader reader(style == "custom" ? pref["customPiecePath"].toString() + "/" + code + ".svg"
                                                  : ":/assets/pieces/" + style + "/" + code + ".svg");
            reader.setScaledSize(QSize(cell * 11 / 12, cell * 11 / 12));
            image = reader.read();
            require(!image.isNull(), "Pièce illisible pendant l’export.");
        }
        painter.drawImage(box.adjusted(cell / 24, cell / 24, -cell / 24, -cell / 24), image);
    }
    static const QHash<QString, QColor> colors{
        {"G", QColor(89, 156, 70, 205)}, {"R", QColor(215, 80, 80, 205)},
        {"B", QColor(66, 137, 204, 205)}, {"Y", QColor(220, 172, 53, 205)}};
    for (const auto &v : arrows) {
        const auto a = v.toMap();
        const QColor color = colors.value(a["color"].toString());
        const QPointF from = QRectF(squareAt(index(a["from"].toString()))).center();
        const QPointF to = QRectF(squareAt(index(a["to"].toString()))).center();
        painter.setPen(QPen(color, cell / 9.6, Qt::SolidLine, Qt::RoundCap));
        painter.setBrush(Qt::NoBrush);
        if (from == to) {
            painter.drawEllipse(from, cell * .4, cell * .4);
            continue;
        }
        const double angle = std::atan2(to.y() - from.y(), to.x() - from.x()), head = cell * .31;
        painter.drawLine(from, to - QPointF(cell * .19 * std::cos(angle), cell * .19 * std::sin(angle)));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPolygon(QPolygonF{to, to - QPointF(head * std::cos(angle - .5), head * std::sin(angle - .5)),
                                      to - QPointF(head * std::cos(angle + .5), head * std::sin(angle + .5))});
    }
    if (pref["coordinates"].toBool()) {
        painter.setFont(QFont("DejaVu Sans", std::max(7, cell * 13 / 96)));
        painter.setPen(QColor(pref["foreground"].toString()));
        for (int i = 0; i < 8; ++i) {
            painter.drawText(QRect(margin + i * cell, size - margin, cell, margin), Qt::AlignCenter,
                             QString(QChar('a' + (flipped ? 7 - i : i))));
            painter.drawText(QRect(0, margin + i * cell, margin, cell), Qt::AlignCenter,
                             QString::number(flipped ? i + 1 : 8 - i));
        }
    }
    return diagram;
}
} // namespace

void Controller::exportDiagram(const QString &url) {
    try {
        db_->validateOutputPath(localPath(url));
        if (localPath(url).endsWith(".svg", Qt::CaseInsensitive)) {
            QSaveFile file(localPath(url));
            require(file.open(QIODevice::WriteOnly), file.errorString());
            const auto bytes = diagramSvg();
            require(file.write(bytes) == bytes.size() && file.commit(), file.errorString());
            emit message(tr("Diagramme SVG exporté avec votre apparence et vos flèches."));
            return;
        }
        QHash<QString, QImage> pieces;
        const auto diagram = paintDiagram(preferences(), game_.boardAt(node_), flipped_, annotations(), 96,
                                          QString(), pieces);
        QSaveFile file(localPath(url));
        require(file.open(QIODevice::WriteOnly), file.errorString());
        require(diagram.save(&file, "PNG"), "Écriture PNG impossible.");
        require(file.commit(), file.errorString());
        emit message(tr("Diagramme PNG exporté avec votre apparence et vos flèches."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// La ligne affichée, du début jusqu'à son dernier coup : la variante en cours si on s'y
// trouve, sinon la partie.
std::vector<int> Controller::shownLine() const {
    std::vector<int> line;
    for (int n = node_; n >= 0; n = game_.nodes[size_t(n)].parent)
        line.push_back(n);
    std::reverse(line.begin(), line.end());
    for (int n = node_; !game_.nodes[size_t(n)].children.empty();)
        line.push_back(n = game_.nodes[size_t(n)].children.front());
    require(line.size() > 1, "Il n’y a aucun coup à animer.");
    require(line.size() <= 1500, "Partie trop longue pour une animation.");
    return line;
}

namespace {
struct VideoScene {
    chess::Board board;
    QVariantList arrows;
    QString uci, caption, score;
    double white = -1; // chances des Blancs, sur 1 ; −1 sans évaluation
};
struct VideoPlayer {
    QString name, elo;
};
// Une partie en vidéo verticale, 1080 × 1920 : les joueurs de part et d'autre de
// l'échiquier, les pièces qui glissent, le coup en grand dessous.
std::string paintVideo(const QVariantMap &pref, bool flipped, const std::vector<VideoScene> &scenes,
                       const std::array<VideoPlayer, 2> &players, const QString &title, const QString &result,
                       int pause, const std::atomic_bool &canceled, std::atomic<int> &progress) {
    constexpr int width = 1080, height = 1920, fps = 30, slide = 6, cell = 120;
    const QColor ink(pref["foreground"].toString()), accent(pref["accentColor"].toString());
    QColor soft = ink;
    soft.setAlpha(170);
    QImage page(width, height, QImage::Format_RGB32);
    page.fill(QColor(pref["background"].toString()));
    QPainter painter(&page);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto text = [&](const QRect &box, int flags, const QString &words, int size, bool bold, const QColor &color) {
        QFont font(QStringLiteral("DejaVu Sans"));
        font.setPixelSize(size);
        font.setBold(bold);
        painter.setFont(font);
        painter.setPen(color);
        painter.drawText(box, flags, QFontMetrics(font).elidedText(words, Qt::ElideRight, box.width()));
    };
    QHash<QString, QImage> pieces;
    QImage board = paintDiagram(pref, scenes.front().board, flipped, scenes.front().arrows, cell, {}, pieces);
    const int left = (width - board.width()) / 2, top = 440, bottom = top + board.height();
    text({60, 110, width - 120, 60}, Qt::AlignCenter, title, 38, false, soft);
    for (const bool upper : {true, false}) {
        const auto &player = players[upper == flipped ? 0 : 1];
        const int y = upper ? top - 110 : bottom + 30;
        painter.setPen(QPen(soft, 3));
        painter.setBrush(upper == flipped ? QColor("#fffaf0") : QColor("#23302e"));
        painter.drawEllipse(QRect(left + 14, y + 22, 36, 36));
        text({left + 72, y, 760, 80}, Qt::AlignVCenter, player.name, 50, true, ink);
        text({left, y, board.width() - 14, 80}, Qt::AlignVCenter | Qt::AlignRight, player.elo, 42, false, soft);
    }
    t64::VideoWriter video(width, height, fps);
    const auto show = [&](const QImage &diagram) { painter.drawImage(left, top, diagram); };
    const auto push = [&] { video.addFrame(reinterpret_cast<const std::uint32_t *>(page.constBits())); };
    const int margin = pref["coordinates"].toBool() ? cell / 3 : cell / 8;
    const auto corner = [&](int sq) {
        return QPointF(left + margin + (flipped ? 7 - sq % 8 : sq % 8) * cell,
                       top + margin + (flipped ? sq / 8 : 7 - sq / 8) * cell);
    };
    show(board);
    push();
    video.hold(fps - 1);
    for (size_t i = 1; i < scenes.size(); ++i) {
        if (canceled.load())
            throw std::runtime_error("Export annulé.");
        const auto &scene = scenes[i], &before = scenes[i - 1];
        const auto move = chess::uci::uciToMove(before.board, scene.uci.toStdString());
        const auto piece = before.board.at(move.from());
        const auto code = (piece.color() == chess::Color::WHITE ? QString("w") : QString("b")) + QString("PNBRQK")[int(piece.type())];
        if (const auto image = pieces.value(code); !image.isNull()) {
            const auto still = paintDiagram(pref, before.board, flipped, {}, cell, before.uci, pieces, move.from().index());
            // Un roque s'écrit « le roi prend sa tour » : il s'arrête deux cases plus loin.
            int target = move.to().index();
            if (move.typeOf() == chess::Move::CASTLING)
                target = (target & ~7) + (move.to() > move.from() ? 6 : 2);
            const QPointF from = corner(move.from().index()), to = corner(target), inset(cell / 24, cell / 24);
            for (int step = 1; step < slide; ++step) {
                const double t = double(step) / slide, eased = t * t * (3 - 2 * t);
                show(still);
                painter.drawImage(from + (to - from) * eased + inset, image);
                push();
            }
        }
        show(paintDiagram(pref, scene.board, flipped, scene.arrows, cell, scene.uci, pieces));
        const QRect band(0, bottom + 130, width, height - bottom - 130);
        painter.fillRect(band, QColor(pref["background"].toString()));
        const bool last = i + 1 == scenes.size();
        text({60, band.top() + 20, width - 120, 110}, Qt::AlignCenter, scene.caption + (last && !result.isEmpty() ? "   " + result : QString()), 78, true, accent);
        if (scene.white >= 0) {
            const QRect bar(left + margin, band.top() + 160, board.width() - 2 * margin, 26);
            painter.setPen(Qt::NoPen);
            painter.fillRect(bar, QColor("#23302e"));
            painter.fillRect(QRect(bar.left(), bar.top(), int(bar.width() * scene.white), bar.height()), QColor("#fffaf0"));
            text({60, bar.bottom() + 10, width - 120, 50}, Qt::AlignCenter, scene.score, 34, false, soft);
        }
        push();
        video.hold(last ? 3 * fps : std::max(0, pause * fps / 100 - slide));
        progress.store(int(i));
    }
    return video.finish();
}
} // namespace

void Controller::exportVideo(const QString &url, int pause) {
    try {
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        const auto tag = [this](const char *name) {
            const auto found = game_.tags.find(name);
            const auto value = found == game_.tags.end() ? QString() : qs(found->second);
            return value == "?" || value.startsWith("????") ? QString() : value;
        };
        std::vector<VideoScene> scenes;
        static const QRegularExpression eval("\\[%eval\\s+(#)?(-?[0-9.]+)");
        for (const int n : shownLine()) {
            const auto &node = game_.nodes[size_t(n)];
            VideoScene scene{game_.boardAt(n), annotationsAt(n), qs(node.uci), {}, {}};
            if (n) {
                const auto &before = game_.boardAt(node.parent);
                scene.caption = QString::number(before.fullMoveNumber()) +
                                (before.sideToMove() == chess::Color::WHITE ? ". " : "… ") + moveText(node.san);
            }
            if (const auto found = eval.match(qs(node.comment)); found.hasMatch()) {
                const double value = found.captured(2).toDouble();
                const bool mate = found.hasCaptured(1) && !found.captured(1).isEmpty();
                scene.white = mate ? (value > 0 ? 1 : 0) : t64::winPercent(value * 100) / 100;
                scene.score = mate ? "#" + found.captured(2) : (value > 0 ? "+" : "") + QString::number(value, 'f', 1);
            }
            scenes.push_back(std::move(scene));
        }
        const std::array<VideoPlayer, 2> players{VideoPlayer{tag("White").isEmpty() ? tr("Blancs") : tag("White"), tag("WhiteElo")},
                                                 VideoPlayer{tag("Black").isEmpty() ? tr("Noirs") : tag("Black"), tag("BlackElo")}};
        QStringList title;
        for (const auto &part : {tag("Event"), tag("Date").left(4)})
            if (!part.isEmpty())
                title << part;
        const auto result = tag("Result") == "*" ? QString() : tag("Result").replace("1/2-1/2", "½-½");
        runLibraryTask("library", [path, pref = preferences(), flipped = flipped_, scenes = std::move(scenes), players,
                                   title = title.join(" · "), result, pause = std::clamp(pause, 30, 500),
                                   canceled = cancelTask_, progress = taskProgress_](t64::Database &, ImportResult &r) {
            const auto bytes = paintVideo(pref, flipped, scenes, players, title, result, pause, *canceled, *progress);
            QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly) || file.write(bytes.data(), qint64(bytes.size())) != qint64(bytes.size()) ||
                !file.commit())
                throw std::runtime_error(file.errorString().toStdString());
            r.detail = tr("Vidéo exportée : %1 coups, %2 Mo.")
                           .arg(scenes.size() - 1)
                           .arg(double(bytes.size()) / 1048576, 0, 'f', 1);
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::exportGif(const QString &url, int delay) {
    try {
        db_->validateOutputPath(localPath(url));
        const auto line = shownLine();
        const auto pref = preferences();
        QHash<QString, QImage> pieces;
        const auto frame = [&](int n) {
            return paintDiagram(pref, game_.boardAt(n), flipped_, annotationsAt(n), 56,
                                qs(game_.nodes[size_t(n)].uci), pieces)
                .convertToFormat(QImage::Format_RGB32);
        };
        // Une palette commune, tirée des positions de départ et d’arrivée côte à côte.
        const QImage sample = frame(line.front());
        QImage wide(sample.width() * 2, sample.height(), QImage::Format_RGB32);
        {
            QPainter painter(&wide);
            painter.drawImage(0, 0, sample);
            painter.drawImage(sample.width(), 0, frame(line.back()));
        }
        auto table = wide.convertToFormat(QImage::Format_Indexed8, Qt::ThresholdDither).colorTable();
        std::vector<std::uint32_t> palette;
        for (const auto c : std::as_const(table))
            palette.push_back(c & 0xffffff);
        t64::GifWriter gif(sample.width(), sample.height(), palette);
        delay = std::clamp(delay, 20, 500);
        for (size_t i = 0; i < line.size(); ++i) {
            const QImage indexed = frame(line[i]).convertToFormat(QImage::Format_Indexed8, table, Qt::ThresholdDither);
            std::vector<std::uint8_t> pixels(size_t(indexed.width()) * size_t(indexed.height()));
            for (int y = 0; y < indexed.height(); ++y)
                std::copy_n(indexed.constScanLine(y), indexed.width(), pixels.begin() + y * indexed.width());
            // La première et la dernière position restent affichées plus longtemps.
            gif.addFrame(pixels, i == 0 || i + 1 == line.size() ? std::max(delay, 100) * 2 : delay);
        }
        const auto bytes = gif.finish();
        QSaveFile file(localPath(url));
        require(file.open(QIODevice::WriteOnly), file.errorString());
        require(file.write(bytes.data(), qint64(bytes.size())) == qint64(bytes.size()) && file.commit(),
             file.errorString());
        emit message(tr("Animation GIF exportée : %1 coups, %2 Ko.")
                         .arg(line.size() - 1)
                         .arg((bytes.size() + 1023) / 1024));
    } catch (const std::exception &e) {
        fail(e);
    }
}
