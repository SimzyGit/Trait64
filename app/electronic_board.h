// SPDX-License-Identifier: AGPL-3.0-or-later
// La liaison avec un échiquier électronique, par le port série ou par le Bluetooth.
#pragma once
#include "eboard.h"
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <memory>

class QIODevice;
class QLowEnergyController;
class QLowEnergyService;
class QBluetoothDeviceDiscoveryAgent;

class ElectronicBoard final : public QObject {
    Q_OBJECT
  public:
    explicit ElectronicBoard(QObject *parent = nullptr);
    ~ElectronicBoard() override;
    static bool serialAvailable();
    static bool bluetoothAvailable();
    // {name, kind, address, bluetooth} : les ports présents, puis ce que le Bluetooth trouve.
    QVariantList devices() const { return devices_; }
    void search();
    void open(const QVariantMap &device, t64::BoardKind kind);
    // Un appareil déjà ouvert : les essais y branchent un faux échiquier.
    void attach(std::unique_ptr<QIODevice> device, t64::BoardKind kind);
    void close();
    bool connected() const { return connected_; }
    bool searching() const;
    const std::string &placement() const;
    void light(const std::vector<int> &squares);

  signals:
    void changed();      // liste, liaison
    void settled();      // le placement n'a plus bougé depuis un instant
    void failed(const QString &reason);

  private:
    void received(const QByteArray &bytes);
    void ready();
    void send(const std::string &bytes);
    void openBluetooth(const QVariantMap &device);
    void searchBluetooth();
    QVariantList devices_;
    std::unique_ptr<t64::ElectronicBoardProtocol> protocol_;
    std::unique_ptr<QIODevice> port_;
    QTimer settle_;
    std::string lit_;
    bool connected_ = false;
    t64::BoardKind kind_ = t64::BoardKind::Dgt;
    QLowEnergyController *central_ = nullptr;
    QLowEnergyService *writer_ = nullptr;
    QBluetoothDeviceDiscoveryAgent *agent_ = nullptr;
    QHash<QString, QVariant> found_; // adresse → QBluetoothDeviceInfo
};
