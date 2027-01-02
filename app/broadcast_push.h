// SPDX-License-Identifier: AGPL-3.0-or-later
// Diffuser sa partie dans une ronde de retransmission Lichess : chaque coup joué ici y part.
#pragma once
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantMap>

class QNetworkAccessManager;
class QNetworkReply;

namespace t64 {
class BroadcastPush : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed) // {on, round, sent, error}
  public:
    explicit BroadcastPush(QObject *parent = nullptr, const QString &site = QStringLiteral("https://lichess.org"));
    // L'identifiant de la ronde, lu dans son adresse ; vide si ce n'en est pas une.
    static QString roundOf(const QString &address);
    void start(const QString &round, const QString &token);
    void offer(const QString &pgn);
    Q_INVOKABLE void stop();
    bool on() const { return !round_.isEmpty(); }
    QVariantMap state() const { return {{"on", on()}, {"round", round_}, {"sent", sent_}, {"error", error_}}; }
  signals:
    void changed();

  private:
    void send();
    QNetworkAccessManager *network_ = nullptr;
    QPointer<QNetworkReply> reply_;
    QTimer wait_;
    QString site_, round_, token_, pgn_, done_, error_;
    int sent_ = 0;
};
} // namespace t64
