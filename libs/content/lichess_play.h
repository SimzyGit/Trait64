// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "game.h"
#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUrlQuery>
#include <QVariantMap>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

namespace t64 {
// Jouer une partie sur Lichess avec son compte (Board API) : chercher un adversaire, défier un
// joueur ou l'ordinateur du site, jouer, proposer nulle, abandonner. Aucune aide n'est permise
// pendant la partie : l'application coupe le moteur tant que playing() est vrai.
class LichessPlay : public QObject {
    Q_OBJECT
    // {phase: "idle" | "waiting" | "playing" | "over", error, user, id, white, black: {name,
    // title, rating}, myWhite, myTurn, fen, lastMove, moves, rated, clock, status, winner,
    // drawOffer, sent, gone, challenges: [{id, name, rating, detail}]}
    Q_PROPERTY(QVariantMap state READ state NOTIFY stateChanged)
  public:
    explicit LichessPlay(QObject *parent = nullptr, QNetworkAccessManager *network = nullptr);
    const QVariantMap &state() const { return state_; }
    bool playing() const { return state_["phase"] == "playing"; }
    void setAccount(const QString &user, const QString &token);
    void setBase(const QString &base) { base_ = base; } // pour les essais

    // Ouvre le flux du compte : une partie déjà en cours y reprend d'elle-même.
    Q_INVOKABLE void connectAccount();
    // Une recherche publique ; Lichess n'y accepte que les parties rapides et plus longues.
    Q_INVOKABLE void seek(int minutes, int increment, bool rated);
    Q_INVOKABLE void challenge(const QString &user, int minutes, int increment, bool rated, const QString &colour);
    Q_INVOKABLE void playComputer(int level, int minutes, int increment, const QString &colour);
    // La correspondance, des jours par coup : les parties en cours ({slow : [{id, name, rating,
    // myTurn, white, fen, lastMove, hours}]}), en ouvrir une, en chercher ou en proposer une.
    Q_INVOKABLE void loadSlow();
    Q_INVOKABLE void openSlow(const QString &id);
    Q_INVOKABLE void seekSlow(int days, bool rated);
    Q_INVOKABLE void challengeSlow(const QString &user, int days, bool rated, const QString &colour);
    Q_INVOKABLE void answer(const QString &id, bool accept);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void move(const QString &uci);
    Q_INVOKABLE void resign(); // ou annule la partie, tant que chacun n'a pas joué
    Q_INVOKABLE void draw(bool accept);
    Q_INVOKABLE void claimVictory();
    Q_INVOKABLE void leave(); // ferme les flux et oublie la partie finie
    // Les cases où peut aller la pièce posée là, et le temps restant à l'instant.
    Q_INVOKABLE QStringList targets(const QString &from) const;
    Q_INVOKABLE qint64 clockMs(bool white) const;
    // La partie, telle qu'elle s'ouvrira sur l'échiquier d'analyse.
    std::string pgn() const { return game_.pgn(); }
    // Une cadence de Lichess : durée + 40 incréments, en secondes.
    static bool seekable(int minutes, int increment) { return minutes * 60LL + 40LL * increment >= 480; }

  signals:
    void stateChanged();
    void started();
    void moved(const QString &san);
    void finished();

  private:
    using Answered = std::function<void(int status, const QJsonObject &body)>;
    QNetworkReply *open(const QString &path, std::function<void(const QJsonObject &)> line,
                        std::function<void(int status)> closed);
    QNetworkReply *post(const QString &path, const QUrlQuery &form, Answered done = {});
    void drop(QPointer<QNetworkReply> &reply);
    void event(const QJsonObject &line);
    void follow(const QString &id);
    void gameLine(const QJsonObject &line);
    void readState(const QJsonObject &state);
    void wait(const QString &challengeId = {});
    void refuse(int status, const QJsonObject &body);
    void set(const QVariantMap &values);

    QNetworkAccessManager *network_;
    QString base_ = QStringLiteral("https://lichess.org"), token_, gameId_, pendingChallenge_;
    QString colour_; // la mienne, quand Lichess l'a annoncée avec la partie
    QPointer<QNetworkReply> events_, seek_, stream_;
    QVariantMap state_{{"phase", "idle"}};
    Game game_;
    int node_ = 0;
    qint64 whiteMs_ = 0, blackMs_ = 0;
    QElapsedTimer since_; // l'heure du dernier état reçu
    bool ticking_ = false, slow_ = false; // slow_ : par correspondance, on peut la quitter et y revenir
    int retries_ = 0;
};
} // namespace t64
