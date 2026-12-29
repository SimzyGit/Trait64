// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QVariantMap>

class QNetworkAccessManager;
class QNetworkReply;

namespace t64 {
// L'introduction de l'article de Wikipédia sur un joueur, à la demande : seul son nom part,
// et rien n'est gardé sur le disque. La langue de l'interface d'abord, l'anglais ensuite.
class Biography : public QObject {
    Q_OBJECT
  public:
    explicit Biography(QObject *parent = nullptr, QNetworkAccessManager *network = nullptr);
    void fetch(const QString &name, const QString &language);
    // « Carlsen, Magnus » s'écrit « Magnus Carlsen » dans une encyclopédie.
    static QString plainName(const QString &name);
    static QUrl buildUrl(const QString &name, const QString &language);
    // {title, text, url} ; vide si aucun résultat n'est un joueur d'échecs de ce nom.
    static QVariantMap parse(const QByteArray &body, const QString &name, const QString &language);

  signals:
    void ready(const QVariantMap &biography);
    void failed(const QString &message);

  private:
    QNetworkAccessManager *network_;
    QPointer<QNetworkReply> reply_;
};
} // namespace t64
