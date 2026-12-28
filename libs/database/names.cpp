// SPDX-License-Identifier: AGPL-3.0-or-later
// Corriger l'orthographe des noms : « Carlsen, Magnus », « Carlsen,M. » et « Magnus
// Carlsen » sont le même joueur. On les regroupe, on choisit l'écriture à garder, et les
// autres sont réécrites dans les colonnes comme dans l'en-tête du PGN.
#include "names.h"
#include "database.h"
#include <QHash>
#include <QSet>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <algorithm>
#include <vector>

namespace t64 {
QString nameKey(const QString &name, bool player) {
    // Sans accents, sans casse, la ponctuation devenue espace.
    QString plain;
    for (const QChar c : name.normalized(QString::NormalizationForm_D))
        if (c.category() != QChar::Mark_NonSpacing)
            plain += c;
    plain = plain.toLower();
    static const QRegularExpression punctuation("[^\\w,]+");
    if (!player) {
        plain.replace(',', ' ');
        return plain.replace(punctuation, " ").simplified();
    }
    // Un joueur : « Nom, Prénom » ou « Prénom Nom ». La clé est le nom et l'initiale du
    // prénom, pour que « Carlsen, M » rejoigne « Carlsen, Magnus ».
    QString surname, given;
    if (const auto comma = plain.indexOf(','); comma >= 0) {
        surname = plain.left(comma);
        given = plain.mid(comma + 1);
    } else {
        auto words = plain.replace(punctuation, " ").simplified().split(' ', Qt::SkipEmptyParts);
        if (words.isEmpty())
            return {};
        surname = words.takeLast();
        given = words.join(' ');
    }
    surname = surname.replace(punctuation, " ").simplified();
    given = given.replace(punctuation, " ").simplified();
    return surname.isEmpty() ? QString() : surname + '|' + given.left(1);
}

QString foldedName(const QString &name) {
    QString plain;
    plain.reserve(name.size());
    bool gap = false;
    for (const QChar c : name.normalized(QString::NormalizationForm_D)) {
        if (c.category() == QChar::Mark_NonSpacing)
            continue;
        if (c.isLetterOrNumber()) {
            if (gap && !plain.isEmpty())
                plain += ' ';
            gap = false;
            plain += c.toLower();
        } else
            gap = true;
    }
    return plain;
}

QString headerValue(const QString &pgn, const QString &tag) {
    const QString opening = '[' + tag + " \"";
    auto at = pgn.indexOf(opening);
    if (at < 0 || (at > 0 && pgn[at - 1] != '\n'))
        return {};
    QString value;
    for (at += opening.size(); at < pgn.size() && pgn[at] != '"' && pgn[at] != '\n'; ++at) {
        if (pgn[at] == '\\' && at + 1 < pgn.size())
            ++at;
        value += pgn[at];
    }
    return value;
}

void NameList::add(const QString &name) {
    if (auto plain = foldedName(name); !plain.isEmpty()) {
        names << name;
        folded << std::move(plain);
    }
}

QStringList NameList::matching(const QString &typed, int limit) const {
    const auto wanted = foldedName(typed);
    if (wanted.isEmpty())
        return {};
    const auto words = wanted.split(' ');
    QStringList first, others;
    QSet<QString> seen;
    for (qsizetype i = 0; i < folded.size() && first.size() < limit; ++i) {
        const auto &name = folded[i];
        const bool opens = name.startsWith(wanted);
        if (!opens && others.size() >= limit)
            continue;
        if (!opens && !std::all_of(words.begin(), words.end(), [&](const QString &word) {
                return name.startsWith(word) || name.contains(' ' + word);
            }))
            continue;
        if (names[i] == typed || seen.contains(names[i]))
            continue;
        seen.insert(names[i]);
        (opens ? first : others) << names[i];
    }
    return (first + others).mid(0, limit);
}

namespace {
// Le lieu et l'annotateur n'ont pas de colonne : ils se lisent dans l'en-tête du PGN.
QString headerOnly(const QString &field) {
    return field == "site" ? "Site" : field == "annotator" ? "Annotator" : QString();
}
QString column(const QString &field) {
    return field == "event" ? "event" : "player";
}
// L'en-tête PGN échappe les guillemets et les barres obliques inverses.
QString tag(const QString &name, const QString &value) {
    auto escaped = value;
    escaped.replace("\\", "\\\\").replace("\"", "\\\"");
    return '[' + name + " \"" + escaped + "\"]";
}
QVariantList groupedNames(const QHash<QString, qint64> &counts, bool player, int limit) {
    QHash<QString, QVariantList> groups;
    for (auto it = counts.begin(); it != counts.end(); ++it) {
        const auto &name = it.key();
        if (name == "?" || name.trimmed().isEmpty())
            continue;
        if (const auto key = nameKey(name, player); !key.isEmpty())
            groups[key] << QVariantMap{{"name", name}, {"games", it.value()}};
    }
    // Les groupes de plusieurs écritures, du plus joué au moins joué ; dans un groupe,
    // l'écriture la plus fréquente d'abord : c'est d'ordinaire celle à garder.
    QList<QVariantMap> found;
    for (auto &spellings : groups) {
        if (spellings.size() < 2)
            continue;
        std::sort(spellings.begin(), spellings.end(), [](const QVariant &a, const QVariant &b) {
            return a.toMap()["games"].toLongLong() > b.toMap()["games"].toLongLong();
        });
        qint64 total = 0;
        for (const auto &s : spellings)
            total += s.toMap()["games"].toLongLong();
        found << QVariantMap{{"names", spellings}, {"games", total}};
    }
    std::sort(found.begin(), found.end(), [](const QVariantMap &a, const QVariantMap &b) {
        return a["games"].toLongLong() > b["games"].toLongLong();
    });
    QVariantList result;
    for (int i = 0; i < found.size() && i < limit; ++i)
        result << found[i];
    return result;
}
} // namespace

QHash<QString, qint64> Database::headerCounts(const QString &header, int newest) const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    // L'en-tête est au début : inutile de rapatrier les coups et les commentaires.
    q.prepare("SELECT substr(pgn,1,1600) FROM games WHERE deleted=0 ORDER BY id DESC LIMIT ?");
    q.addBindValue(newest > 0 ? newest : -1);
    if (!q.exec())
        throw std::runtime_error(q.lastError().text().toStdString());
    QHash<QString, qint64> counts;
    while (q.next()) {
        const auto value = headerValue(q.value(0).toString(), header);
        // L'adresse d'une partie en ligne n'est pas un lieu.
        if (!value.isEmpty() && value != "?" && !value.contains("://"))
            ++counts[value];
    }
    return counts;
}

NameList Database::nameList(const QString &field, int limit) const {
    QHash<QString, qint64> counts;
    if (const auto header = headerOnly(field); !header.isEmpty())
        counts = headerCounts(header, 50000);
    else {
        const QStringList columns = column(field) == "event" ? QStringList{"event"} : QStringList{"white", "black"};
        for (const auto &each : columns) {
            QSqlQuery q(db_);
            q.setForwardOnly(true);
            if (!q.exec("SELECT " + each + ",COUNT(*) FROM games WHERE deleted=0 GROUP BY " + each))
                throw std::runtime_error(q.lastError().text().toStdString());
            while (q.next())
                if (const auto name = q.value(0).toString(); name.size() > 1 && !name.contains("://"))
                    counts[name] += q.value(1).toLongLong();
        }
    }
    std::vector<std::pair<qint64, QString>> ranked;
    ranked.reserve(size_t(counts.size()));
    for (auto it = counts.begin(); it != counts.end(); ++it)
        ranked.emplace_back(-it.value(), it.key());
    std::sort(ranked.begin(), ranked.end());
    NameList list;
    for (size_t i = 0; i < ranked.size() && i < size_t(limit); ++i)
        list.add(ranked[i].second);
    return list;
}

QVariantList Database::nameVariants(const QString &field, int limit) const {
    const auto header = headerOnly(field);
    const bool player = header.isEmpty() ? column(field) == "player" : header == "Annotator";
    if (!header.isEmpty())
        return groupedNames(headerCounts(header), player, limit);
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.exec(player ? "SELECT name,COUNT(*) FROM (SELECT white AS name FROM games WHERE deleted=0 UNION ALL "
                    "SELECT black FROM games WHERE deleted=0) WHERE name<>'' GROUP BY name"
                  : "SELECT event,COUNT(*) FROM games WHERE deleted=0 AND event<>'' GROUP BY event");
    if (q.lastError().isValid())
        throw std::runtime_error(q.lastError().text().toStdString());
    QHash<QString, qint64> counts;
    while (q.next())
        counts.insert(q.value(0).toString(), q.value(1).toLongLong());
    return groupedNames(counts, player, limit);
}

QHash<QString, qint64> Database::gamesOf(const QStringList &players) const {
    // Le prénom, entier ou réduit à l'initiale : « Carlsen, M » vaut « Carlsen, Magnus ».
    const auto given = [](const QString &name) {
        const auto comma = name.indexOf(',');
        return foldedName(comma >= 0 ? name.mid(comma + 1) : name.section(' ', 0, -2));
    };
    QHash<QString, QStringList> wanted;
    for (const auto &player : players)
        if (const auto key = nameKey(player, true); !key.isEmpty())
            wanted[key] << player;
    QHash<QString, qint64> total;
    for (const auto *column : {"white", "black"}) {
        QSqlQuery q(db_);
        q.setForwardOnly(true);
        if (!q.exec(QString("SELECT %1,COUNT(*) FROM games WHERE deleted=0 GROUP BY %1").arg(column)))
            throw std::runtime_error(q.lastError().text().toStdString());
        while (q.next()) {
            const auto name = q.value(0).toString();
            const auto found = wanted.constFind(nameKey(name, true));
            if (found == wanted.constEnd())
                continue;
            const auto first = given(name);
            for (const auto &player : *found)
                if (const auto other = given(player); first.startsWith(other) || other.startsWith(first))
                    total[player] += q.value(1).toLongLong();
        }
    }
    return total;
}

qint64 Database::renameName(const QString &field, const QString &from, const QString &to) {
    const auto target = to.trimmed();
    if (target.isEmpty() || from == target)
        return 0;
    const auto only = headerOnly(field);
    const bool player = only.isEmpty() && column(field) == "player";
    if (!db_.transaction())
        throw std::runtime_error(db_.lastError().text().toStdString());
    qint64 changed = 0;
    try {
        if (!only.isEmpty()) {
            QSqlQuery q(db_);
            q.prepare("UPDATE games SET pgn=replace(pgn,?,?) WHERE instr(pgn,?)>0");
            q.addBindValue(tag(only, from));
            q.addBindValue(tag(only, target));
            q.addBindValue(tag(only, from));
            if (!q.exec())
                throw std::runtime_error(q.lastError().text().toStdString());
            changed = q.numRowsAffected();
        } else for (const auto &[col, header] :
             player ? QList<std::pair<QString, QString>>{{"white", "White"}, {"black", "Black"}}
                    : QList<std::pair<QString, QString>>{{"event", "Event"}}) {
            QSqlQuery q(db_);
            q.prepare("UPDATE games SET " + col + "=?, pgn=replace(pgn,?,?) WHERE " + col + "=?");
            q.addBindValue(target);
            q.addBindValue(tag(header, from));
            q.addBindValue(tag(header, target));
            q.addBindValue(from);
            if (!q.exec())
                throw std::runtime_error(q.lastError().text().toStdString());
            changed += q.numRowsAffected();
        }
        if (!db_.commit())
            throw std::runtime_error(db_.lastError().text().toStdString());
    } catch (...) {
        db_.rollback();
        throw;
    }
    return changed;
}
} // namespace t64
