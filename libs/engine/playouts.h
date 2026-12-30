// SPDX-License-Identifier: AGPL-3.0-or-later
// La méthode Monte-Carlo : des dizaines de parties éclair du moteur contre lui-même, toutes
// parties de la même position. Le résultat dit ce que vaut la position en pratique, là où une
// évaluation de 0,00 ne distingue pas une nulle morte d'une mêlée.
#pragma once
#include "uci.h"
#include <QStringList>
#include <vector>

namespace t64 {
class Playouts : public QObject {
    Q_OBJECT
  public:
    using QObject::QObject;
    void start(const QString &enginePath, const QString &fen, bool chess960, int games, int workers);
    void stop();
    bool running() const { return !tables_.empty(); }
    int target() const { return target_; }
    struct First {
        QString uci, san;
        int games = 0;
        double points = 0; // du point de vue des Blancs
        QStringList sample; // les coups d'une de ses parties
    };
    struct Played {
        QString result;
        QStringList uci, san;
    };
    int white = 0, draws = 0, black = 0;
    const std::vector<Played> &games() const { return games_; }
    bool chess960() const { return chess960_; }
    const std::vector<First> &moves() const { return moves_; }
  signals:
    void changed();
    void failed(const QString &reason);

  private:
    struct Table {
        Uci *engine = nullptr;
        QString fen, first;
        QStringList line, uci;
        std::vector<std::string> seen; // positions passées, pour la répétition
        int decided = 0;
    };
    std::vector<Table> tables_;
    std::vector<First> moves_;
    std::vector<Played> games_;
    QString startFen_;
    bool chess960_ = false;
    int target_ = 0, launched_ = 0;
    void deal(size_t table);
    void step(size_t table, const QVariantList &lines);
    void finish(size_t table, double whitePoints);
};
} // namespace t64
