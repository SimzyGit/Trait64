// SPDX-License-Identifier: AGPL-3.0-or-later
// Les parties d'un profil par tranches : deux périodes ou deux façons de jouer côte à côte,
// et le mois écoulé dans un PDF.
#include "controller.h"
#include "opening_names.h"
#include <QLocale>
#include <QPdfWriter>
#include <QSaveFile>
#include <QTextDocument>
#include "require.h"
using t64::require;

namespace {
t64::GameSlice sliceOf(const QVariantMap &wanted) {
    const auto place = wanted["place"].toString();
    return {wanted["from"].toString(), wanted["to"].toString(),
            place == "board" ? t64::GameSlice::Board : place == "online" ? t64::GameSlice::Online : t64::GameSlice::Anywhere};
}
t64::GameSlice monthSlice(const QDate &first) {
    return {first.toString("yyyy.MM.dd"), first.addMonths(1).addDays(-1).toString("yyyy.MM.dd")};
}
} // namespace

// Le nom de chaque ouverture, pas seulement son code ECO.
QVariantList Controller::withOpeningNames(const QVariantList &rows) const {
    QVariantList named;
    for (const auto &value : rows) {
        auto row = value.toMap();
        row["name"] = t64::openingName(ecoName(row["eco"].toString()), translator_->language());
        named << row;
    }
    return named;
}

void Controller::compareSlices(int profileIndex, const QVariantMap &first, const QVariantMap &second) {
    readSheet(6, [names = profileNames(profileIndex), one = sliceOf(first), two = sliceOf(second)](t64::Database &db) {
        return QVariantMap{{"first", db.sliceReport(names, one)}, {"second", db.sliceReport(names, two)}};
    }, [this, profileIndex](QVariantMap slices) {
        for (const auto *side : {"first", "second"}) {
            auto slice = slices[side].toMap();
            slice["openings"] = withOpeningNames(slice["openings"].toList());
            slices[side] = slice;
        }
        emit slicesReady(profileIndex, slices);
    });
}

void Controller::exportMonthlyReport(int profileIndex, const QString &month, const QString &url) {
    try {
        const auto first = QDate::fromString(month + "-01", Qt::ISODate);
        require(first.isValid(), tr("Mois illisible."));
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        readSheet(7, [names = profileNames(profileIndex), first](t64::Database &db) {
            const auto slice = monthSlice(first);
            QVariantList wasted;
            for (const auto &game : db.wastedWins(names, 5000))
                if (const auto date = game.toMap()["date"].toString(); date >= slice.from && date <= slice.to)
                    wasted << game;
            return QVariantMap{{"month", db.sliceReport(names, slice)},
                               {"before", db.sliceReport(names, monthSlice(first.addMonths(-1)))}, {"wasted", wasted}};
        }, [this, profileIndex, first, path](const QVariantMap &report) {
            try {
                printMonthlyReport(profileIndex, first, report, path);
                emit message(tr("Rapport du mois enregistré."));
            } catch (const std::exception &e) {
                fail(e);
            }
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::printMonthlyReport(int profileIndex, const QDate &first, const QVariantMap &report, const QString &path) {
    const QLocale locale;
    const auto esc = [](const QString &t) { return t.toHtmlEscaped(); };
    const auto profile = profiles().value(profileIndex).toMap();
    const auto now = report["month"].toMap(), before = report["before"].toMap();
    if (report.contains("error"))
        throw std::runtime_error(report["error"].toString().toStdString());
    const auto games = now["games"].toInt();
    require(games > 0, tr("Aucune partie ce mois-là."));
    const auto title = tr("%1 : rapport de %2").arg(profile["name"].toString(), locale.toString(first, "MMMM yyyy"));
    QString html = "<h1>" + esc(title) + "</h1><p>" +
                   esc(counted(tr("%1 partie(s) sur %2 jour(s) : %3 gagnée(s), %4 nulle(s), %5 perdue(s).")
                                   .arg(games).arg(now["days"].toInt()).arg(now["wins"].toInt())
                                   .arg(now["draws"].toInt()).arg(now["losses"].toInt()))) + "</p>";
    // Chaque chiffre face au mois d'avant ; une mesure sans donnée des deux côtés n'a pas sa ligne.
    const std::vector<std::tuple<const char *, QString, QString, int>> lines{
        {"score", tr("Score"), " %", 0}, {"performance", tr("Performance"), {}, 0},
        {"opponents", tr("Elo moyen des adversaires"), {}, 0}, {"accuracy", tr("Précision"), {}, 1},
        {"opening", tr("Précision dans l’ouverture"), {}, 1}, {"middlegame", tr("Précision en milieu de partie"), {}, 1},
        {"endgame", tr("Précision en finale"), {}, 1}, {"blunders", tr("Gaffes pour 100 coups"), {}, 1},
        {"conversion", tr("Positions gagnantes gagnées"), " %", 0}, {"defense", tr("Positions perdues sauvées"), " %", 0}};
    html += "<table cellpadding='4'><tr><th align='left'></th><th>" + esc(locale.toString(first, "MMMM")) + "</th><th>" +
            esc(locale.toString(first.addMonths(-1), "MMMM")) + "</th></tr>";
    for (const auto &[key, label, unit, digits] : lines) {
        const auto one = now[key], two = before[key];
        if (one.isNull() && two.isNull())
            continue;
        const auto shown = [&, digits = digits, unit = unit](const QVariant &v) {
            return v.isNull() ? QString("–") : esc(locale.toString(v.toDouble(), 'f', digits) + unit);
        };
        html += "<tr><td>" + esc(label) + "</td><td align='right'><b>" + shown(one) + "</b></td><td align='right'>" + shown(two) + "</td></tr>";
    }
    html += "</table>";
    if (const auto best = now["bestWin"].toMap(); !best.isEmpty())
        html += "<p>" + esc(tr("Plus belle victoire : %1 (%2).").arg(best["opponent"].toString(), best["elo"].toString())) + "</p>";
    const auto openings = withOpeningNames(now["openings"].toList().mid(0, 12));
    if (!openings.isEmpty()) {
        html += "<h2>" + esc(tr("Ouvertures du mois")) + "</h2><ul>";
        for (const auto &value : openings) {
            const auto row = value.toMap();
            html += "<li>" + esc(row["eco"].toString() + " " + row["name"].toString() + " · " +
                                 (row["white"].toBool() ? tr("Blancs") : tr("Noirs")) + " · " +
                                 counted(tr("%1 partie(s) · %2 %").arg(row["games"].toInt()).arg(row["score"].toInt()))) + "</li>";
        }
        html += "</ul>";
    }
    if (const auto wasted = report["wasted"].toList(); !wasted.isEmpty()) {
        html += "<h2>" + esc(tr("Positions gagnantes à rejouer")) + "</h2><ul>";
        for (const auto &value : wasted) {
            const auto game = value.toMap();
            html += "<li>" + esc(tr("%1, %2 : gagnant jusqu’au %3e coup").arg(game["opponent"].toString(), game["date"].toString())
                                     .arg(game["ply"].toInt() / 2 + 1)) + "</li>";
        }
        html += "</ul>";
    }
    const auto sheet = lastSheet(profileIndex);
    // La liste du mois, ou celle d'après, qui le compte.
    if (const auto published = QDate::fromString(sheet["month"].toString(), Qt::ISODate); published == first || published == first.addMonths(1))
        html += "<h2>FIDE</h2><p>" + esc(sheetSummary(sheet)) + "</p>";
    QSaveFile file(path);
    require(file.open(QIODevice::WriteOnly), file.errorString());
    {
        QPdfWriter writer(&file);
        writer.setResolution(96);
        writer.setPageSize(QPageSize(QPageSize::A4));
        writer.setTitle(title);
        QTextDocument doc;
        doc.setDefaultFont(QFont("DejaVu Sans", 10));
        doc.setHtml(html);
        doc.setPageSize(writer.pageLayout().paintRectPixels(writer.resolution()).size());
        doc.print(&writer);
    }
    require(file.commit(), file.errorString());
}
