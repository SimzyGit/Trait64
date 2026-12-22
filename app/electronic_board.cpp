// SPDX-License-Identifier: AGPL-3.0-or-later
#include "electronic_board.h"
#include <QCoreApplication>
#include <QHash>
#include <QIODevice>
#ifdef T64_HAVE_SERIAL
#include <QSerialPort>
#include <QSerialPortInfo>
#endif
#ifdef T64_HAVE_BLUETOOTH
#include <QBluetoothDeviceDiscoveryAgent>
#include <QBluetoothDeviceInfo>
#include <QLowEnergyController>
#include <QLowEnergyService>
#if defined(Q_OS_DARWIN) && QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
#include <QPermissions>
#endif
#endif

ElectronicBoard::ElectronicBoard(QObject *parent) : QObject(parent) {
    // Une pièce qu'on glisse ou une prise en deux gestes passe par des positions qui ne sont
    // pas des coups : on attend que la main soit partie.
    settle_.setSingleShot(true);
    settle_.setInterval(350);
    connect(&settle_, &QTimer::timeout, this, &ElectronicBoard::settled);
}
ElectronicBoard::~ElectronicBoard() {
    blockSignals(true);
    close();
}

bool ElectronicBoard::serialAvailable() {
#ifdef T64_HAVE_SERIAL
    return true;
#else
    return false;
#endif
}
bool ElectronicBoard::bluetoothAvailable() {
#ifdef T64_HAVE_BLUETOOTH
    return true;
#else
    return false;
#endif
}
const std::string &ElectronicBoard::placement() const {
    static const std::string none;
    return protocol_ ? protocol_->placement() : none;
}
bool ElectronicBoard::searching() const {
#ifdef T64_HAVE_BLUETOOTH
    return agent_ && agent_->isActive();
#else
    return false;
#endif
}

void ElectronicBoard::search() {
    devices_.clear();
#ifdef T64_HAVE_SERIAL
    for (const auto &port : QSerialPortInfo::availablePorts())
        // Une carte mère annonce des ports sans rien derrière : seuls ceux de l'USB comptent.
        if (port.hasVendorIdentifier())
            devices_ << QVariantMap{{"name", port.description().isEmpty() ? port.portName() : port.description()},
                                    {"detail", port.portName()},
                                    {"address", port.systemLocation()},
                                    {"kind", port.description().contains("DGT", Qt::CaseInsensitive) ? 0 : 2},
                                    {"bluetooth", false}};
#endif
    searchBluetooth();
    emit changed();
}

void ElectronicBoard::open(const QVariantMap &device, t64::BoardKind kind) {
    close();
    if (device["bluetooth"].toBool()) {
        kind_ = kind;
        openBluetooth(device);
        return;
    }
#ifdef T64_HAVE_SERIAL
    auto port = std::make_unique<QSerialPort>(device["address"].toString());
    const bool dgt = kind == t64::BoardKind::Dgt;
    port->setBaudRate(dgt ? QSerialPort::Baud9600 : QSerialPort::Baud38400);
    port->setDataBits(QSerialPort::Data8);
    port->setParity(QSerialPort::NoParity); // celle du ChessLink est déjà dans les octets
    port->setStopBits(QSerialPort::OneStop);
    if (!port->open(QIODevice::ReadWrite)) {
        emit failed(port->error() == QSerialPort::PermissionError
                        ? tr("Port refusé : sous Linux, votre compte doit appartenir au groupe « dialout ».")
                        : port->errorString());
        return;
    }
    connect(port.get(), &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError error) {
        if (error == QSerialPort::ResourceError) {
            QMetaObject::invokeMethod(this, &ElectronicBoard::close, Qt::QueuedConnection);
            emit failed(tr("L’échiquier a été débranché."));
        }
    });
    attach(std::move(port), kind);
#else
    emit failed(tr("Cette version de Trait64 est construite sans le port série."));
#endif
}

void ElectronicBoard::attach(std::unique_ptr<QIODevice> device, t64::BoardKind kind) {
    close();
    kind_ = kind;
    port_ = std::move(device);
    connect(port_.get(), &QIODevice::readyRead, this, [this] { received(port_->readAll()); });
    ready();
}

void ElectronicBoard::ready() {
    protocol_ = std::make_unique<t64::ElectronicBoardProtocol>(kind_);
    connected_ = true;
    send(protocol_->hello());
    emit changed();
}

void ElectronicBoard::close() {
    settle_.stop();
    const bool had = connected_ || central_;
    if (connected_)
        light({});
    connected_ = false;
    lit_.clear();
    protocol_.reset();
    if (port_) {
        port_->disconnect(this);
        port_->close();
        port_.release()->deleteLater();
    }
#ifdef T64_HAVE_BLUETOOTH
    if (central_) {
        central_->disconnect(this);
        central_->disconnectFromDevice();
        central_->deleteLater();
    }
#endif
    central_ = nullptr;
    writer_ = nullptr;
    if (had)
        emit changed();
}

void ElectronicBoard::received(const QByteArray &bytes) {
    if (protocol_ && protocol_->feed({bytes.constData(), size_t(bytes.size())}))
        settle_.start();
}

void ElectronicBoard::light(const std::vector<int> &squares) {
    if (!protocol_)
        return;
    auto bytes = protocol_->lights(squares);
    if (bytes == lit_)
        return;
    send(bytes);
    lit_ = std::move(bytes);
}

void ElectronicBoard::send(const std::string &bytes) {
    if (bytes.empty())
        return;
    const QByteArray data(bytes.data(), qsizetype(bytes.size()));
    if (port_) {
        port_->write(data);
        return;
    }
#ifdef T64_HAVE_BLUETOOTH
    if (!writer_)
        return;
    const QBluetoothUuid target(kind_ == t64::BoardKind::Chessnut
                                    ? QStringLiteral("{1b7e8272-2877-41c3-b46e-cf057c562023}")
                                    : QStringLiteral("{49535343-8841-43f4-a8d4-ecbe34729bb3}"));
    // Vingt octets à la fois : la plus petite trame que tout Bluetooth LE accepte.
    for (qsizetype i = 0; i < data.size(); i += 20)
        writer_->writeCharacteristic(writer_->characteristic(target), data.mid(i, 20));
#endif
}

void ElectronicBoard::searchBluetooth() {
#ifdef T64_HAVE_BLUETOOTH
    if (!agent_) {
        agent_ = new QBluetoothDeviceDiscoveryAgent(this);
        agent_->setLowEnergyDiscoveryTimeout(8000);
        connect(agent_, &QBluetoothDeviceDiscoveryAgent::finished, this, &ElectronicBoard::changed);
        connect(agent_, &QBluetoothDeviceDiscoveryAgent::errorOccurred, this, &ElectronicBoard::changed);
        connect(agent_, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered, this, [this](const QBluetoothDeviceInfo &info) {
            const bool chessnut = info.name().contains("Chessnut", Qt::CaseInsensitive);
            if (!chessnut && !info.name().contains("MILLENNIUM", Qt::CaseInsensitive))
                return;
            const auto address = info.address().isNull() ? info.deviceUuid().toString() : info.address().toString();
            if (found_.contains(address))
                return;
            found_[address] = QVariant::fromValue(info);
            devices_ << QVariantMap{{"name", info.name()}, {"detail", "Bluetooth"}, {"address", address},
                                    {"kind", chessnut ? 1 : 2}, {"bluetooth", true}};
            emit changed();
        });
    }
    agent_->stop();
    found_.clear();
#if defined(Q_OS_DARWIN) && QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    // macOS demande l'accord au premier usage ; sans lui, la recherche échouerait en silence.
    qApp->requestPermission(QBluetoothPermission{}, this, [this](const QPermission &answer) {
        if (answer.status() == Qt::PermissionStatus::Granted)
            agent_->start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
        emit changed();
    });
#else
    agent_->start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
#endif
#endif
}

void ElectronicBoard::openBluetooth(const QVariantMap &device) {
#ifdef T64_HAVE_BLUETOOTH
    const auto info = found_.value(device["address"].toString());
    if (!info.isValid()) {
        emit failed(tr("Échiquier introuvable : relancez la recherche."));
        return;
    }
    if (agent_)
        agent_->stop();
    central_ = QLowEnergyController::createCentral(info.value<QBluetoothDeviceInfo>(), this);
    const bool chessnut = kind_ == t64::BoardKind::Chessnut;
    const auto reads = chessnut ? QStringLiteral("{1b7e8262-2877-41c3-b46e-cf057c562023}")
                                : QStringLiteral("{49535343-1e4d-4bd9-ba61-23c647249616}");
    const auto writes = chessnut ? QStringLiteral("{1b7e8272-2877-41c3-b46e-cf057c562023}")
                                 : QStringLiteral("{49535343-8841-43f4-a8d4-ecbe34729bb3}");
    const auto lost = [this] {
        close();
        emit failed(tr("Liaison Bluetooth perdue ou refusée."));
    };
    connect(central_, &QLowEnergyController::connected, central_, &QLowEnergyController::discoverServices);
    connect(central_, &QLowEnergyController::disconnected, this, lost, Qt::QueuedConnection);
    connect(central_, &QLowEnergyController::errorOccurred, this, lost, Qt::QueuedConnection);
    connect(central_, &QLowEnergyController::discoveryFinished, this, [this, reads, writes] {
        // L'écoute et l'écriture sont parfois dans deux services : on ouvre tout, puis on
        // parle dès que les deux caractéristiques sont là.
        auto listening = std::make_shared<bool>(false);
        for (const auto &uuid : central_->services()) {
            auto *service = central_->createServiceObject(uuid, central_);
            if (!service)
                continue;
            connect(service, &QLowEnergyService::stateChanged, this,
                    [this, service, reads, writes, listening](QLowEnergyService::ServiceState state) {
                        if (state != QLowEnergyService::RemoteServiceDiscovered)
                            return;
                        if (service->characteristic(QBluetoothUuid(writes)).isValid())
                            writer_ = service;
                        const auto source = service->characteristic(QBluetoothUuid(reads));
                        if (source.isValid()) {
                            connect(service, &QLowEnergyService::characteristicChanged, this,
                                    [this](const QLowEnergyCharacteristic &, const QByteArray &bytes) { received(bytes); });
                            service->writeDescriptor(
                                source.descriptor(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration),
                                QByteArray::fromHex("0100"));
                            *listening = true;
                        }
                        if (writer_ && *listening && !connected_)
                            ready();
                    });
            service->discoverDetails();
        }
    });
    central_->connectToDevice();
    emit changed();
#else
    Q_UNUSED(device)
    emit failed(tr("Cette version de Trait64 est construite sans le Bluetooth."));
#endif
}
