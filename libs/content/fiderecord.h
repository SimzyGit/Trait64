// SPDX-License-Identifier: AGPL-3.0-or-later
// Les parties classées d'un joueur, telles que la FIDE les détaille sur sa fiche : tournoi
// par tournoi, avec l'adversaire, le résultat, le coefficient et la variation. Elles y sont
// toutes, même quand personne n'a retransmis la partie.
#pragma once
#include <QByteArray>
#include <QDate>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QVariantMap>

class QNetworkAccessManager;
class QNetworkReply;

namespace t64 {
// Une fiche est désignée par son mois et sa cadence (0 classique, 1 rapide, 2 blitz) :
// « 2026-12-01/0 ». Celles où le joueur a joué, d'après sa courbe de classement, de la plus
// récente à la plus ancienne. Lève une erreur si la réponse n'est pas celle attendue.
QStringList fideSheets(const QByteArray &chart);
// Ses classements publiés, du plus ancien au plus récent : [{month (« 2026-12 »), standard,
// rapid, blitz}], une cadence sans classement étant absente.
QVariantList fideRatings(const QByteArray &chart);
// Ce que dit la dernière fiche parue d'un relevé : {month, rows : [{speed, games, change}]}.
QVariantMap latestSheet(const QVariantMap &record);
// Les tournois d'une fiche : [{id, event, place, start, end (« 2026.12.31 »), speed, elo, k,
// games : [{opponent, title, federation, elo, points, white (absent si inconnu), k, change}]}].
// `valid` dit si la page en était bien une, même sans partie.
QVariantList fideSheet(const QByteArray &html, int speed, bool *valid = nullptr);

// Lit ces fiches l'une après l'autre, sans presser le site. Le relevé est {sheets (celles
// qui ne changeront plus), events : {fiche : tournois}, ratings, updated} : on le lui rend la fois
// suivante, et seules les fiches nouvelles ou encore ouvertes sont relues.
class FideRecord : public QObject {
    Q_OBJECT
  public:
    explicit FideRecord(QObject *parent = nullptr, QNetworkAccessManager *network = nullptr);
    ~FideRecord() override;
    bool busy() const { return busy_; }
    // `newest` : se contenter des fiches les plus récentes ; 0 : toutes.
    void fetch(const QString &fideId, const QVariantMap &known, const QDate &today, int newest = 0);
    // Ce qui est déjà lu est gardé : `finished` suit.
    void cancel();

  signals:
    void progress(int done, int count);
    // `missed` : les fiches restées sans réponse.
    void finished(const QVariantMap &record, int missed);
    void failed(const QString &message);

  private:
    void next();
    void finish();
    QNetworkReply *ask(const QString &path);
    QNetworkAccessManager *network_;
    QPointer<QNetworkReply> reply_;
    QString id_;
    QDate today_;
    QStringList queue_;
    QVariantMap events_;
    QVariantList ratings_;
    QStringList settled_;
    int count_ = 0, done_ = 0, missed_ = 0, silent_ = 0, run_ = 0;
    bool busy_ = false;
};
} // namespace t64
