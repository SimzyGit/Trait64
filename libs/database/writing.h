// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "require.h"
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QString>
#include <QVariant>
#include <atomic>
#include <stdexcept>

namespace t64 {
// SQLite n'admet qu'une écriture à la fois, et un import la garde des secondes entières. Qui
// attend son tour s'inscrit ici, quelle que soit sa connexion ; l'import valide alors son lot
// et cède la place, au lieu de laisser un puzzle résolu ou une note se perdre.
inline std::atomic_int writersWaiting{0};
inline thread_local bool givesWay = false; // le fil d'un import ne s'attend pas lui-même

class WriterTurn {
  public:
    explicit WriterTurn(const QString &statement)
        : counted_(!givesWay && (statement.startsWith("INSERT") || statement.startsWith("UPDATE") ||
                                 statement.startsWith("DELETE") || statement.startsWith("BEGIN IMMEDIATE"))) {
        if (counted_)
            ++writersWaiting;
    }
    ~WriterTurn() {
        if (counted_)
            --writersWaiting;
    }
    WriterTurn(const WriterTurn &) = delete;
    WriterTurn &operator=(const WriterTurn &) = delete;

  private:
    const bool counted_;
};
// Qt range une chaîne nulle comme NULL, qu'une colonne NOT NULL refuse ; or une liste vide
// jointe ou un champ absent en donnent une.
inline QString filled(const QString &text) {
    return text.isNull() ? QStringLiteral("") : text;
}
// Une fiche rangée dans une colonne de texte, et relue.
inline QString json(const QVariant &value) {
    return QString::fromUtf8(QJsonDocument::fromVariant(value).toJson(QJsonDocument::Compact));
}
inline QVariant decoded(const QVariant &value) {
    QJsonParseError error;
    auto doc = QJsonDocument::fromJson(value.toString().toUtf8(), &error);
    require(error.error == QJsonParseError::NoError, "Résultat d’analyse illisible.");
    return doc.toVariant();
}
inline void run(QSqlQuery &q) {
    const WriterTurn turn(q.lastQuery());
    if (!q.exec())
        throw std::runtime_error((q.lastQuery() + ": " + q.lastError().text()).toStdString());
}
} // namespace t64
