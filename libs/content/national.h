// SPDX-License-Identifier: AGPL-3.0-or-later
// Le classement national d'un joueur, lu sur le site de sa fédération : la FFE (recherche par
// nom) et l'US Chess (par numéro de membre).
#pragma once
#include <QObject>
#include <QPointer>
#include <QVariantMap>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

namespace t64 {
// Les lignes de la recherche FFE : [{federation: "FFE", id, number (licence), name, club,
// standard, rapid, blitz}]. Les classements gardent leur lettre (« 1299 E » : estimé).
QVariantList ffePlayers(const QByteArray &html);
// La fiche d'un joueur, mêmes champs ; vide si la page n'en est pas une.
QVariantMap ffePlayer(const QByteArray &html, const QString &id);
QVariantMap uscfPlayer(const QByteArray &json);

class NationalRating : public QObject {
    Q_OBJECT
  public:
    explicit NationalRating(QObject *parent = nullptr, QNetworkAccessManager *network = nullptr);
    // `text` : un nom pour la FFE, un numéro pour l'USCF.
    void search(const QString &federation, const QString &text);
    void read(const QString &federation, const QString &id);

  signals:
    void found(const QVariantList &players);
    void failed(const QString &message);

  private:
    void ask(const QUrl &url, std::function<QVariantList(const QByteArray &)> parse);
    QNetworkAccessManager *network_;
    QPointer<QNetworkReply> reply_;
};
} // namespace t64
