// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QHash>
#include <QMutex>
#include <QString>
#include <memory>
#include <vector>

namespace t64 {
// Maia-3 (CSSLab, université de Toronto, AGPL-3.0) : ce que jouerait un humain d'un Elo donné.
// Le réseau de cinq millions de poids est livré avec le logiciel et tourne sur le processeur,
// sans moteur à installer. Réponse en quelques centièmes de seconde : à appeler hors du fil
// de l'interface. Plusieurs fils peuvent s'en servir à la fois.
class Maia {
  public:
    // Les Elo sont ceux du blitz Lichess ; le réseau a appris de 600 à 2600.
    static constexpr int lowest = 600, highest = 2600;
    struct Move {
        QString uci;
        double share = 0; // probabilité, de 0 à 1
    };
    struct View {
        std::vector<Move> moves;             // tous les coups légaux, du plus joué au moins joué
        double win = 0, draw = 0, loss = 0;  // issue entre humains, vue du camp au trait
        double share(const QString &uci) const;
        // Un coup tiré au sort comme un humain le jouerait ; `luck` entre 0 et 1.
        QString pick(double luck) const;
    };
    static Maia &instance();
    // Lance une exception si la position est illisible.
    View look(const QString &fen, int elo, int opponentElo);

  private:
    Maia();
    struct Network;
    std::shared_ptr<const Network> network_;
    QMutex mutex_;
    QHash<QString, View> known_;
};
} // namespace t64
