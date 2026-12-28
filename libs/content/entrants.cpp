// SPDX-License-Identifier: AGPL-3.0-or-later
#include "entrants.h"
#include "bookfile.h"
#include <QFile>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <stdexcept>

namespace t64 {
namespace {
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}

QString textUntil(QXmlStreamReader &xml, QLatin1String end) {
    QString text;
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::EndElement && xml.name() == end)
            break;
        // Un texte peut être coupé en morceaux mis en forme (<r><t>…</t></r>) ; la lecture
        // phonétique (<rPh>) n'en fait pas partie.
        if (token == QXmlStreamReader::StartElement && xml.name() == QLatin1String("rPh"))
            xml.skipCurrentElement();
        else if (token == QXmlStreamReader::StartElement && xml.name() == QLatin1String("t"))
            text += xml.readElementText();
    }
    return text;
}

int columnOf(QStringView reference) {
    int column = 0;
    for (const QChar c : reference) {
        if (!c.isLetter() || column > 1000)
            break;
        column = column * 26 + c.toUpper().unicode() - 'A' + 1;
    }
    return column - 1;
}

QList<QStringList> sheetRows(const QString &path) {
    static const QRegularExpression sheet("^xl/worksheets/sheet\\d+\\.xml$");
    const auto files = zipFiles(path, [](const QString &name) {
        return name == "xl/sharedStrings.xml" || sheet.match(name).hasMatch();
    });
    QStringList strings;
    QXmlStreamReader shared(files.value("xl/sharedStrings.xml"));
    while (!shared.atEnd())
        if (shared.readNext() == QXmlStreamReader::StartElement && shared.name() == QLatin1String("si"))
            strings << textUntil(shared, QLatin1String("si"));
    auto names = files.keys();
    names.removeAll("xl/sharedStrings.xml");
    names.sort();
    QList<QStringList> rows;
    for (const auto &name : names) {
        QXmlStreamReader xml(files.value(name));
        while (!xml.atEnd()) {
            if (xml.readNext() != QXmlStreamReader::StartElement)
                continue;
            if (xml.name() == QLatin1String("row"))
                rows << QStringList();
            if (xml.name() != QLatin1String("c") || rows.isEmpty())
                continue;
            const auto type = xml.attributes().value("t").toString();
            const int stated = columnOf(xml.attributes().value("r"));
            auto &row = rows.last();
            const int column = stated >= 0 ? stated : int(row.size());
            QString value;
            while (!xml.atEnd()) {
                const auto token = xml.readNext();
                if (token == QXmlStreamReader::EndElement && xml.name() == QLatin1String("c"))
                    break;
                if (token != QXmlStreamReader::StartElement)
                    continue;
                if (xml.name() == QLatin1String("v"))
                    value = xml.readElementText();
                else if (xml.name() == QLatin1String("is"))
                    value = textUntil(xml, QLatin1String("is"));
            }
            if (type == "s")
                value = strings.value(value.toInt());
            if (column > 200 || rows.size() > 20000)
                continue;
            while (row.size() <= column)
                row << QString();
            row[column] = value.simplified();
        }
    }
    return rows;
}

QList<QStringList> tableRows(const QString &path) {
    QFile file(path);
    require(file.size() <= 16 * 1024 * 1024 && file.open(QIODevice::ReadOnly), "Liste illisible.");
    const auto text = QString::fromUtf8(file.readAll());
    QList<QStringList> rows;
    for (const auto &line : text.split(QRegularExpression("\\r?\\n"), Qt::SkipEmptyParts)) {
        const QChar separator = line.contains('\t') ? '\t' : line.contains(';') ? ';' : ',';
        QStringList cells{QString()};
        bool quoted = false;
        for (const QChar c : line) {
            if (c == '"')
                quoted = !quoted;
            else if (c == separator && !quoted)
                cells << QString();
            else
                cells.last() += c;
        }
        for (auto &cell : cells)
            cell = cell.simplified();
        rows << cells;
    }
    return rows;
}

// Le rôle d'une colonne d'après son titre ; vide s'il ne sert pas.
QString roleOf(const QString &title) {
    static const QRegularExpression noise("[\\s.\\-_]+");
    const auto key = title.toLower().remove(noise);
    static const QHash<QString, QString> roles{
        {"name", "name"}, {"nom", "name"}, {"nombre", "name"}, {"nome", "name"}, {"naam", "name"},
        {"joueur", "name"}, {"player", "name"}, {"spieler", "name"}, {"jugador", "name"},
        {"giocatore", "name"}, {"nazwisko", "name"}, {"имя", "name"}, {"фио", "name"}, {"όνομα", "name"},
        {"rtgi", "elo"}, {"eloi", "elo"}, {"ratingi", "elo"}, {"elofide", "elo"}, {"fideelo", "elo"},
        {"rtg", "elo2"}, {"elo", "elo2"}, {"rating", "elo2"}, {"рейт", "elo2"}, {"рейтинг", "elo2"},
        {"fideid", "fideId"}, {"idfide", "fideId"}, {"codefide", "fideId"}, {"fideno", "fideId"}, {"fidecode", "fideId"},
        {"fed", "federation"}, {"land", "federation"}, {"pays", "federation"}, {"country", "federation"}, {"фед", "federation"},
        {"club", "club"}, {"clubcity", "club"}, {"club/city", "club"}, {"club/ville", "club"}, {"club/ciudad", "club"},
        {"verein/ort", "club"}, {"verein", "club"}, {"клуб/город", "club"}};
    return roles.value(key);
}
} // namespace

QVariantList readEntrants(const QString &path, QString *title) {
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), "Fichier introuvable ou illisible.");
    const bool archive = file.peek(2) == "PK";
    require(archive || !file.peek(4).startsWith("\xD0\xCF"),
            "Ancien format Excel (.xls) : enregistrez la liste en .xlsx ou en CSV.");
    file.close();
    const auto rows = archive ? sheetRows(path) : tableRows(path);
    QHash<QString, int> columns;
    QVariantList players;
    for (const auto &row : rows) {
        QHash<QString, int> roles;
        for (int i = 0; i < row.size(); ++i)
            if (const auto role = roleOf(row[i]); !role.isEmpty() && !roles.contains(role))
                roles.insert(role, i);
        if (roles.contains("name") && roles.size() >= 2) {
            columns = roles; // un nouvel en-tête : la liste peut être coupée en groupes
            continue;
        }
        if (columns.isEmpty()) {
            // Avant le tableau, le nom du tournoi : la ligne la plus parlante.
            if (title && title->isEmpty())
                for (const auto &cell : row)
                    if (cell.size() > 8 && !cell.contains("chess-results", Qt::CaseInsensitive) && !cell.contains("http")) {
                        *title = cell.left(200);
                        break;
                    }
            continue;
        }
        const auto cell = [&](const char *role) { return columns.contains(role) ? row.value(columns[role]) : QString(); };
        const auto name = cell("name");
        if (name.size() < 2 || !name[0].isLetter() || players.size() >= 5000)
            continue;
        // Le classement international d'abord ; à défaut, celui de la colonne « Elo ».
        const int fide = cell("elo").toInt(), other = cell("elo2").toInt();
        const auto id = cell("fideId");
        static const QRegularExpression digits("^[1-9]\\d{3,9}$");
        players << QVariantMap{{"name", name},
                               {"elo", fide > 0 ? fide : other},
                               {"fideId", digits.match(id).hasMatch() ? id : QString()},
                               {"federation", cell("federation").left(3).toUpper()},
                               {"club", cell("club")}};
    }
    require(!players.isEmpty(), "Aucun joueur reconnu : il faut une colonne « Nom » et une colonne Elo, FIDE ou fédération.");
    return players;
}
} // namespace t64
