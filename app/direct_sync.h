// SPDX-License-Identifier: AGPL-3.0-or-later
// Synchroniser deux appareils du même réseau en scannant un code : ni dossier partagé, ni phrase
// de passe à retenir. L'échange a lieu une fois, puis la porte se referme.
#pragma once
#include <QObject>
#include <QTemporaryDir>
#include <QTimer>
#include <QVariantMap>
#include <memory>

class Controller;

namespace t64 {
class DirectLink;
class DirectSync : public QObject {
    Q_OBJECT
    // {stage: "" | "waiting" | "working" | "done", link, image, error}
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)
  public:
    explicit DirectSync(Controller &controller);
    QVariantMap state() const { return state_; }
    Q_INVOKABLE void open();
    Q_INVOKABLE void join(const QString &link);
    Q_INVOKABLE void close();
    Q_INVOKABLE static bool isLink(const QString &text);
  signals:
    void changed();

  private:
    Controller &controller_;
    DirectLink *link_;
    std::unique_ptr<QTemporaryDir> folder_;
    QTimer patience_;
    QVariantMap state_;
    QString code_;
    void show(const QVariantMap &state);
    void drop(const QString &error);
    bool ready();
    void merge(const QString &file, bool answer);
};
} // namespace t64
