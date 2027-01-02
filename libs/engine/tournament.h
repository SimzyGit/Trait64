// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "uci.h"
#include "chess.hpp"
#include "pairing.h"
#include <QTimer>
#include <memory>
#include <vector>

namespace t64 {
// Tournoi de moteurs : toutes rondes, un contre tous ou système suisse. Each pairing plays both colours from the
// same opening; games are adjudicated with the full rules (mate, stalemate, repetition,
// fifty moves, insufficient material), illegal moves and engine failures lose.
class Tournament : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList standings READ standings NOTIFY changed)
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(int played READ played NOTIFY changed)
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(double sprtProgress READ sprtProgress NOTIFY changed)
  public:
    enum Format { RoundRobin, Gauntlet, Swiss };
    struct Settings {
        int gamesPerPairing = 2; // rounded up to an even number so colours alternate
        int moveTime = 200;      // milliseconds per move
        int maxPlies = 300;      // longer games are adjudicated as draws
        QStringList openings;    // UCI move sequences, e.g. "e2e4 c7c5"
        // Test SPRT : le premier moteur gagne-t-il au moins `sprtElo` points ? Le match s'arrête
        // dès que la réponse est sûre à 95 %, au lieu d'un nombre de parties fixé d'avance.
        int sprtElo = 0;
        Format format = RoundRobin; // « un contre tous » : le premier profil
        int rounds = 0;             // du suisse ; 0 : ce qu'il faut pour départager
    };
    explicit Tournament(QObject *parent = nullptr);
    ~Tournament() override;
    static QStringList defaultOpenings();
    // Elo difference implied by a score fraction, bounded to ±800.
    static int eloDifference(double score);
    // Demi-largeur de l'intervalle de confiance à 95 % de cet écart, comme Cute Chess et
    // fastchess la calculent : l'écart-type du score par partie, porté sur la courbe d'Elo.
    static int eloMargin(int wins, int draws, int losses);
    // Probabilité d'être réellement plus fort (LOS), d'après les seules parties décisives.
    static double likelihoodOfSuperiority(int wins, int losses);
    // Log-rapport de vraisemblance entre « +elo » et « 0 » : à ±2,94 (5 % d'erreur de chaque
    // côté), le test conclut. Approximation normale, comme fastchess et Cute Chess.
    static double sprt(int wins, int draws, int losses, double elo);
    static constexpr double sprtBound = 2.944439;
    void start(const QVariantList &profiles, const Settings &settings);
    Q_INVOKABLE void stop();
    QVariantList standings() const;
    bool running() const { return running_; }
    QString status() const { return status_; }
    int played() const { return played_; }
    int total() const { return settings_.sprtElo > 0 ? 0 : planned_; } // 0 : fin inconnue
    // Où en est le test, de -1 (rejeté) à 1 (confirmé).
    double sprtProgress() const { return sprt_ / sprtBound; }
  signals:
    void changed();
    void gameFinished(const QString &pgn);
    void finished(int games);

  private:
    struct Player {
        std::unique_ptr<Uci> engine;
        QString name;
        double points = 0;
        int wins = 0, draws = 0, losses = 0;
        bool ready = false;
        double bye = 0; // points de la ronde sans adversaire
    };
    struct Pairing {
        int white = 0, black = 0;
        QString opening;
    };
    void nextGame();
    void pair(int a, int b);
    bool nextRound(); // du suisse ; faux quand il est fini
    void requestMove();
    void onMove(int player, const QString &uci, const QString &fen);
    void finishGame(const QString &result, const QString &termination);
    void setStatus(const QString &text);
    std::vector<std::unique_ptr<Player>> players_;
    std::vector<Pairing> schedule_;
    Settings settings_;
    chess::Board board_;
    QStringList moves_, san_;
    QString startFen_;
    std::vector<Round> rounds_;
    int planned_ = 0, opening_ = 0;
    int played_ = 0, current_ = -1;
    double sprt_ = 0;
    bool running_ = false, inGame_ = false;
    QString status_, date_;
    QTimer watchdog_;
};
} // namespace t64
