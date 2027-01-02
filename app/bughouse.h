// SPDX-License-Identifier: AGPL-3.0-or-later
// Le blitz à quatre : deux échiquiers, deux équipes. Ce que l'on prend passe dans la réserve de
// son partenaire, qui a l'autre couleur à l'autre table. Les sièges vides vont à Fairy-Stockfish.
#pragma once
#include "variant.h"
#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantMap>
#include <array>

namespace t64 {
class Bughouse : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)
    Q_PROPERTY(QVariantList clocks READ clocks NOTIFY ticked) // secondes par siège
  public:
    explicit Bughouse(QObject *parent = nullptr);
    ~Bughouse() override;
    // Les sièges, dans l'ordre : Blancs et Noirs de la première table, puis de la seconde.
    // Une équipe réunit les Blancs de l'une et les Noirs de l'autre. Vide : pas d'erreur.
    QString start(const QList<bool> &people, int level, int minutes, const QString &engine);
    Q_INVOKABLE void stop();
    Q_INVOKABLE bool move(int table, const QString &uci);
    Q_INVOKABLE QVariantList targets(int table, int square) const; // -1 à -5 : une pièce de la réserve
    QVariantMap state() const;
    QVariantList clocks() const;
  signals:
    void changed();
    void ticked();
    void failed(const QString &reason);

  private:
    struct Table {
        variant::Position position;
        variant::Move last;
        QStringList moves;
    };
    std::array<Table, 2> tables_;
    std::array<bool, 4> people_{};
    std::array<qint64, 4> left_{}; // millisecondes
    bool active_ = false, ready_ = false;
    int winner_ = 0, level_ = 4, thinking_ = -1; // l'équipe gagnante : 1 ou 2
    QString reason_, asked_;
    QProcess *engine_ = nullptr;
    QByteArray buffer_;
    QTimer clock_;
    QElapsedTimer since_;
    int seat(int table) const { return 2 * table + !tables_[size_t(table)].position.whiteToMove; }
    void play(int table, const variant::Move &move);
    void tick();
    void think();
    void hear(const QString &line);
    void end(int winner, const QString &reason);
    void dropEngine();
};
} // namespace t64
