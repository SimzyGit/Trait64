// SPDX-License-Identifier: AGPL-3.0-or-later
// Une manette de jeu, lue directement : /dev/input/js* sous Linux, XInput sous Windows. Aucune
// bibliothèque à installer, et rien ne tourne tant que le réglage n'est pas coché.
#pragma once
#include <QObject>
#include <QString>
#include <QTimer>
#include <array>
#include <memory>
class QFile;
class QLibrary;
class QSocketNotifier;

namespace t64 {
class Gamepad : public QObject {
    Q_OBJECT
  public:
    explicit Gamepad(QObject *parent = nullptr);
    ~Gamepad() override;
    static bool supported(); // pas sous macOS ; Android envoie déjà des touches
    void setActive(bool active);
    bool connected() const { return connected_; }
  signals:
    void pressed(const QString &button); // left, right, up, down, a, b, x, y, lb, rb
    void connectedChanged();

  private:
    void look();
    void readEvents();
    void release();
    void button(const QString &name, bool down);
    void setConnected(bool connected);
    QTimer search_, repeat_, poll_;
    QString held_; // la direction tenue : elle se répète, comme une touche
    std::unique_ptr<QFile> device_;
    QSocketNotifier *notifier_ = nullptr;
    std::unique_ptr<QLibrary> xinput_;
    int buttons_ = 0;
    std::array<int, 2> axes_{};
    bool connected_ = false;
};
} // namespace t64
