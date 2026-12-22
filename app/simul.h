// SPDX-License-Identifier: AGPL-3.0-or-later
// Une simultanée : une même personne contre plusieurs adversaires. Contre des moteurs, ils
// répondent tour à tour pendant qu'on fait le tour des tables ; au club, on note les coups
// des deux camps, ou seulement les résultats.
#pragma once
#include "game.h"
#include "uci.h"
#include <QObject>
#include <QVariantList>
#include <deque>
#include <vector>

namespace t64 {
class Simul : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList boards READ boards NOTIFY changed)
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(bool againstEngine READ againstEngine NOTIFY changed)
    Q_PROPERTY(QVariantMap score READ score NOTIFY changed)
  public:
    explicit Simul(QObject *parent = nullptr);
    // `names` : un adversaire par table. `path` vide : une simultanée de club, sans moteur.
    // `colour` : 0 les Blancs partout, 1 les Noirs partout, 2 une table sur deux.
    void start(const QString &master, const QStringList &names, int colour, const QString &path, int elo);
    Q_INVOKABLE void stop();
    Q_INVOKABLE bool play(int board, const QString &uci);
    Q_INVOKABLE void takeBack(int board);
    // « 1-0 », « 0-1 », « 1/2-1/2 », ou vide pour reprendre la partie.
    Q_INVOKABLE void setResult(int board, const QString &result);
    // La prochaine table où l'on attend le simultanéiste, en faisant le tour ; -1 si aucune.
    Q_INVOKABLE int nextBoard(int from) const;
    Q_INVOKABLE QStringList targets(int board, const QString &square) const; // cases où cette pièce peut aller
    QVariantList boards() const;
    QVariantMap score() const;
    bool active() const { return !tables_.empty(); }
    bool againstEngine() const { return !path_.isEmpty(); }
    std::vector<Game> games() const; // celles où un coup au moins a été joué
  signals:
    void changed();
    void failed(const QString &reason);

  private:
    struct Table {
        Game game;
        int node = 0;
        bool masterWhite = true;
        QString name, result;
    };
    std::vector<Table> tables_;
    std::deque<int> queue_; // les tables où le moteur doit répondre
    Uci engine_;
    QString path_, master_;
    int thinking_ = -1;
    bool waiting(const Table &table) const; // au simultanéiste de jouer
    void advance(int board, const std::string &uci);
    void think();
};
} // namespace t64
