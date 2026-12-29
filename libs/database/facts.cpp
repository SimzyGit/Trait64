// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cancellation.h"
#include "database.h"
#include "writing.h"
#include <QRegularExpression>
#include <QSet>

// La ligne d'une partie porte son PGN : y lire l'Elo ou la date de toute une bibliothèque,
// c'est relire des gigaoctets. Cet index n'en garde que la fiche, deux cents octets, rangée
// par numéro : trier, compter ou dresser le dossier d'une position s'en contente. Les
// parties nouvelles s'ajoutant au bout, il ne coûte presque rien à un import.
namespace t64 {
namespace {
// `deleted` en dernier : à côté de `id`, SQLite croirait l'index meilleur que ceux qui suivent
// l'ordre de la liste, et le prendrait sans qu'on le lui demande.
const QString createFacts = "CREATE INDEX IF NOT EXISTS games_facts ON games(id,white_elo,black_elo,plies,result,"
                            "date,eco,event,site,round,deleted)";
// En dessous, le créer prend moins d'un clin d'œil.
constexpr qint64 smallLibrary = 5000;
} // namespace

bool Database::hasFacts() const {
    QSqlQuery q(db_);
    return q.exec("SELECT 1 FROM sqlite_schema WHERE type='index' AND name='games_facts'") && q.next();
}
void Database::createSmallFacts() {
    if (hasFacts())
        return;
    QSqlQuery q(db_);
    if (q.exec(QString("SELECT COUNT(*) FROM (SELECT 1 FROM games LIMIT %1)").arg(smallLibrary)) && q.next() &&
        q.value(0).toLongLong() < smallLibrary) {
        q.finish();
        sql(createFacts);
    }
}
bool Database::prepareFacts(const std::shared_ptr<std::atomic_bool> &canceled) {
    if (hasFacts())
        return true;
    if (canceled && canceled->load())
        return false;
    const ImportCache cache(*this);
    const QueryCancellation cancellation(db_, canceled, true);
    QSqlQuery q(db_);
    if (q.exec(createFacts))
        return true;
    // Interrompu, ou la base est prise : rien n'est perdu, on recommencera.
    const auto code = q.lastError().nativeErrorCode().toInt() & 0xff;
    if (code == SQLITE_INTERRUPT || code == SQLITE_BUSY || code == SQLITE_LOCKED)
        return false;
    throw std::runtime_error(q.lastError().text().toStdString());
}
QString Database::facts() const {
    return hasFacts() ? " INDEXED BY games_facts" : "";
}
// Vrai quand `text` ne nomme, de la table `g`, que des colonnes de la fiche.
bool Database::onlyFacts(const QString &text) {
    static const QSet<QString> kept{"id",     "deleted", "white_elo", "black_elo", "plies", "result",
                                    "date",   "eco",     "event",     "site",      "round"};
    static const QRegularExpression column(R"(\bg\.(\w+))");
    for (auto it = column.globalMatch(text); it.hasNext();)
        if (!kept.contains(it.next().captured(1)))
            return false;
    return true;
}
} // namespace t64
