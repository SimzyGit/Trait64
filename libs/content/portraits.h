// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QUrl>
#include <vector>

class QNetworkAccessManager;
class QNetworkReply;

namespace t64 {
// Ce qu'une partie dit d'un joueur : zéro ou vide quand elle ne le dit pas.
struct PortraitQuery {
    QString name, fideId;
    int elo = 0, year = 0;
};

// Les joueurs photographiés sur Wikimedia Commons, dans une liste livrée avec le logiciel
// (tools/portraits.py) : le nom cherché ne quitte pas l'appareil.
class PortraitIndex {
  public:
    explicit PortraitIndex(const QByteArray &table);
    // Le fichier de Commons, ou rien : dans le doute entre deux joueurs, pas de photo.
    QString find(const PortraitQuery &query) const;

  private:
    struct Player {
        QStringList words;
        int born = 0, died = 0;
        bool master = false;
        QString file;
    };
    enum class Match { None, Initial, Full };
    static Match matches(const QStringList &family, const QStringList &given, const Player &player, bool &whole);
    std::vector<Player> players_;
    QMultiHash<QString, int> byWord_;
    QHash<QString, int> byFide_;
};

// Le téléchargement d'une photo, puis de son auteur et de sa licence. Une à la fois.
class PortraitLoader : public QObject {
    Q_OBJECT
  public:
    explicit PortraitLoader(QObject *parent = nullptr, QNetworkAccessManager *network = nullptr);
    void fetch(const QString &file); // déjà demandée : sans effet
    static QUrl imageUrl(const QString &file);
    static QUrl creditUrl(const QString &file);
    static QUrl pageUrl(const QString &file); // la page de Commons, avec la licence complète
    static QString parseCredit(const QByteArray &body); // « Auteur · CC BY-SA 4.0 »

  signals:
    void image(const QString &file, const QByteArray &bytes);
    void credit(const QString &file, const QString &text);
    void failed(const QString &file, const QString &message);

  private:
    void next();
    QNetworkReply *get(const QUrl &url);
    QNetworkAccessManager *network_;
    QStringList waiting_;
    bool busy_ = false;
};
} // namespace t64
