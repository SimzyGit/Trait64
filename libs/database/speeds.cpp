// SPDX-License-Identifier: AGPL-3.0-or-later
// La cadence de chaque partie : blitz, rapide, classique… Lue une fois, à la première
// question posée sur une position, puis gardée ; l'import n'en est pas ralenti.
#include "database.h"
#include "writing.h"
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>

namespace t64 {
int gameSpeed(const QString &event, const QString &header) {
    // Le nom du tournoi d'abord : il est sous la main, et beaucoup de parties sur
    // l'échiquier n'ont pas d'autre indice (« World Blitz », « Titled Tuesday »).
    static const QRegularExpression named(
        "\\b(?:(correspondence|corr|iccf)|(bullet)|(blitz|titled tue\\w*|armageddon)|(rapid\\w*|schnell\\w*))\\b",
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = named.match(event); m.hasMatch())
        return !m.captured(1).isEmpty()   ? Correspondence
               : !m.captured(2).isEmpty() ? Bullet
               : !m.captured(3).isEmpty() ? Blitz
                                          : Rapid;
    // « 180+2 » : la durée estimée, base + 40 × incrément, comme Lichess.
    static const QRegularExpression control(
        "\\[(?:TimeControl \"(?:\\d+/)?(\\d+)(?:\\+(\\d+))?\"|TimeControl \"1/(\\d+)\"|EventType \"[^\"]*(blitz|rapid|corr)[^\"]*\")\\]",
        QRegularExpression::CaseInsensitiveOption);
    int speed = Classical;
    for (auto all = control.globalMatch(header); all.hasNext();) {
        const auto m = all.next();
        if (const auto type = m.captured(4).toLower(); !type.isEmpty())
            return type == "blitz" ? Blitz : type == "rapid" ? Rapid : Correspondence;
        const int base = m.captured(1).toInt();
        const int seconds = base + 40 * m.captured(2).toInt();
        speed = header.mid(m.capturedStart(), 16).contains("\"1/") || base >= 86400 ? Correspondence
                : seconds < 180                                                    ? Bullet
                : seconds < 480                                                    ? Blitz
                : seconds < 1500                                                   ? Rapid
                                                                                   : Classical;
    }
    return speed;
}

void Database::readSpeeds(qint64 key, const std::shared_ptr<std::atomic_bool> &canceled) const {
    QSqlQuery pending(db_);
    pending.setForwardOnly(true);
    pending.prepare("SELECT DISTINCT p.game_id FROM positions p WHERE p.key=? AND NOT EXISTS(SELECT 1 FROM "
                    "game_speeds v WHERE v.game_id=p.game_id)");
    pending.addBindValue(key);
    run(pending);
    QList<qint64> ids;
    while (pending.next())
        ids << pending.value(0).toLongLong();
    pending.finish();
    QSqlQuery read(db_), store(db_);
    read.setForwardOnly(true);
    read.prepare("SELECT event,substr(pgn,1,900) FROM games WHERE id=?");
    // Par paquets : une recherche annulée garde ce qui est lu, et l'écriture ne bloque
    // jamais longtemps un import.
    constexpr qsizetype batch = 20000;
    for (qsizetype at = 0; at < ids.size(); at += batch) {
        if (canceled && canceled->load())
            throw std::runtime_error("Recherche annulée.");
        std::vector<std::pair<qint64, int>> found;
        for (const auto id : ids.mid(at, batch)) {
            read.bindValue(0, id);
            run(read);
            if (read.next())
                found.emplace_back(id, gameSpeed(read.value(0).toString(), read.value(1).toString()));
        }
        read.finish();
        if (!store.exec("BEGIN IMMEDIATE"))
            throw std::runtime_error("La base est occupée : réessayez dans un instant.");
        store.prepare("INSERT OR REPLACE INTO game_speeds(game_id,speed) VALUES(?,?)");
        for (const auto &[id, speed] : found) {
            store.bindValue(0, id);
            store.bindValue(1, speed);
            run(store);
        }
        if (!store.exec("COMMIT"))
            throw std::runtime_error(store.lastError().text().toStdString());
    }
}

QString Database::speedClause(const QStringList &speeds) {
    static const QStringList names{"", "bullet", "blitz", "rapid", "classical", "correspondence"};
    QStringList kept;
    for (const auto &name : speeds)
        if (const auto code = names.indexOf(name); code > 0)
            kept << QString::number(code);
    return kept.isEmpty() ? QString()
                          : " AND EXISTS(SELECT 1 FROM game_speeds v WHERE v.game_id=g.id AND v.speed IN(" +
                                kept.join(',') + "))";
}
} // namespace t64
