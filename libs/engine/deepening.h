// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "uci.h"
#include <QHash>
#include <QJsonObject>
#include <vector>

namespace t64 {
// L'analyse profonde : au lieu de creuser une seule position, le moteur construit l'arbre
// des suites qui comptent. À chaque pas il étudie la feuille la plus intéressante — celle
// que l'on atteint en s'écartant le moins des meilleurs coups —, puis les évaluations
// remontent vers la racine. On peut la mettre en pause, la fermer et la reprendre.
class Deepening : public QObject {
    Q_OBJECT
  public:
    struct Node {
        QString fen, uci, san;
        int parent = -1, ply = 0;
        std::vector<int> children;
        double score = 0; // vu des Blancs, en pions ; ±100 pour un mat
        QString eval;     // le même, tel qu'on l'affiche
        int size = 0;     // positions étudiées dessous, elle comprise
        bool searched = false, closed = false;
    };
    explicit Deepening(QObject *parent = nullptr);
    void begin(const QString &fen, bool chess960);
    void run(const QString &executable, int threads, int hash, int lines, int milliseconds, int most);
    void pause();
    void clear();
    bool running() const { return running_; }
    const std::vector<Node> &nodes() const { return nodes_; }
    bool chess960() const { return chess960_; }
    int studied() const { return nodes_.empty() ? 0 : nodes_[0].size; }
    int deepest() const { return deepest_; }
    // Les coups à montrer sous un nœud, le meilleur d'abord.
    std::vector<int> ranked(int node) const;
    // Les suites à retenir : à chaque position étudiée, les coups qui perdent moins de
    // `loss` de chances de gain sur le meilleur.
    bool worth(int node, double loss) const;
    QJsonObject saved() const;
    bool restore(const QJsonObject &file);
    static double chances(double score); // probabilité de gain des Blancs, de 0 à 1
  signals:
    void changed();
    void failed(const QString &reason);

  private:
    void step();
    int next() const;
    void grow(int node, const QVariantList &lines);
    void rise(int node);
    double value(int node, bool white) const;
    Uci engine_;
    std::vector<Node> nodes_;
    QHash<QString, QVariantList> known_; // une transposition ne se cherche pas deux fois
    int current_ = -1, deepest_ = 0, milliseconds_ = 1500, most_ = 2000;
    bool running_ = false, chess960_ = false;
};
} // namespace t64
