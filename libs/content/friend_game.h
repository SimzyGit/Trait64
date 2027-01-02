// SPDX-License-Identifier: AGPL-3.0-or-later
// Une partie à distance avec un ami, sans compte : un relais public passe des messages chiffrés
// par la clé de l'invitation. Chaque message porte toute la partie, si bien qu'un message perdu
// ou une coupure ne coûte rien. Même visage que LichessPlay, pour le même échiquier.
#pragma once
#include "game.h"
#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantMap>

class QNetworkAccessManager;
class QNetworkReply;

namespace t64 {
class FriendGame : public QObject {
    Q_OBJECT
    // {phase: "idle" | "waiting" | "playing" | "over", error, code, white, black: {name}, myWhite,
    // myTurn, fen, lastMove, moves, status, winner, drawOffer, drawAsked, minutes, increment, linked}
    Q_PROPERTY(QVariantMap state READ state NOTIFY stateChanged)
  public:
    explicit FriendGame(QObject *parent = nullptr, QNetworkAccessManager *network = nullptr);
    const QVariantMap &state() const { return state_; }
    bool playing() const { return state_["phase"] == "playing"; }
    void setRelay(const QString &relay) { relay_ = relay; }
    // `colour` : « white », « black » ou « random », pour celui qui invite. 0 minute : sans pendule.
    void invite(const QString &name, int minutes, int increment, const QString &colour);
    bool join(const QString &invitation, const QString &name); // faux : invitation illisible
    Q_INVOKABLE void move(const QString &uci);
    Q_INVOKABLE void resign();
    Q_INVOKABLE void draw(bool accept);
    Q_INVOKABLE void claimVictory() {}
    Q_INVOKABLE void answer(const QString &, bool) {}
    Q_INVOKABLE void cancel() { leave(); }
    Q_INVOKABLE void leave();
    Q_INVOKABLE QStringList targets(const QString &from) const;
    Q_INVOKABLE qint64 clockMs(bool white) const;
    std::string pgn() const { return game_.pgn(); }
    void receive(const QByteArray &sealed); // un message du relais ; public pour les essais

  signals:
    void stateChanged();
    void started();
    void moved(const QString &san);
    void finished();

  private:
    void begin(const QString &code, const QString &name, const QString &since);
    void listen();
    void send();
    void set(const QVariantMap &values);
    void start(const QString &other);
    bool play(const QString &uci);
    void show();
    void end(const QString &status, const QString &winner);
    void checkFlag();
    bool myTurn() const;

    QNetworkAccessManager *network_;
    QString relay_ = QStringLiteral("https://ntfy.sh"), code_, id_, name_, since_, other_;
    bool host_ = false, white_ = true, offered_ = false, refused_ = false, resend_ = false;
    int minutes_ = 0, increment_ = 0;
    QVariantMap state_{{"phase", "idle"}};
    Game game_;
    int node_ = 0;
    QStringList moves_;
    qint64 left_[2]{}; // Blancs, Noirs
    QElapsedTimer turn_;
    QTimer retry_, flag_, repost_;
    QByteArray buffer_;
    QPointer<QNetworkReply> stream_, sending_;
};
} // namespace t64
