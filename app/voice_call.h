// SPDX-License-Identifier: AGPL-3.0-or-later
// Parler pendant l'analyse à plusieurs : micro et haut-parleur autour de VoiceLink. Sur ordinateur.
#pragma once
#include <QObject>
#include <QVariantMap>
#include <QMutex>
#include <atomic>
#include <thread>

namespace t64 {
class VoiceLink;
class VoiceCall : public QObject {
    Q_OBJECT
    // {stage: "" | "ringing" | "calling" | "talking", muted, error, who}
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)
  public:
    explicit VoiceCall(QObject *parent = nullptr);
    ~VoiceCall() override;
    QVariantMap state() const;
    void call(const QString &invitation);
    void signal(const QString &who, const QStringList &addresses); // l'autre appelle, ou répond
    Q_INVOKABLE void hangUp();
    Q_INVOKABLE void mute(bool on);
  signals:
    void changed();
    void announce(const QStringList &addresses); // à faire passer par le relais

  private:
    void end(const QString &error);
    void openSound();
    void closeSound();
    VoiceLink *link_;
    QString stage_, error_, who_;
    QStringList offered_;
    std::thread microphone_, speaker_;
    std::atomic_bool sounding_{false}, muted_{false};
    QMutex mutex_;
    QByteArray heard_;
};
} // namespace t64
