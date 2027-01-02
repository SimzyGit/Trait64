// SPDX-License-Identifier: AGPL-3.0-or-later
#include "gamepad.h"
#include <QDir>
#include <QFile>
#include <QLibrary>
#include <QSocketNotifier>
#include <utility>
#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <linux/joystick.h>
#include <unistd.h>
#endif

namespace t64 {
namespace {
#ifdef Q_OS_WIN
// L'état que rend XInputGetState, tel que Microsoft le documente.
struct PadState {
    quint32 packet;
    quint16 buttons;
    quint8 triggers[2];
    qint16 sticks[4];
};
using GetState = quint32(__stdcall *)(quint32, PadState *);
constexpr std::pair<int, const char *> padButtons[]{{0x0001, "up"}, {0x0002, "down"}, {0x0004, "left"}, {0x0008, "right"}, {0x0100, "lb"},
                                                    {0x0200, "rb"}, {0x1000, "a"}, {0x2000, "b"}, {0x4000, "x"}, {0x8000, "y"}};
#endif
bool direction(const QString &name) {
    return name == "left" || name == "right";
}
} // namespace

Gamepad::Gamepad(QObject *parent) : QObject(parent) {
    search_.setInterval(4000); // une manette se branche à tout moment
    search_.setTimerType(Qt::VeryCoarseTimer);
    connect(&search_, &QTimer::timeout, this, &Gamepad::look);
    connect(&repeat_, &QTimer::timeout, this, [this] {
        repeat_.setInterval(110);
        emit pressed(held_);
    });
    poll_.setInterval(25);
    connect(&poll_, &QTimer::timeout, this, &Gamepad::readEvents);
}
Gamepad::~Gamepad() {
    release();
}

bool Gamepad::supported() {
#if (defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)) || defined(Q_OS_WIN)
    return true;
#else
    return false;
#endif
}

void Gamepad::setActive(bool active) {
    if (!supported() || active == (search_.isActive() || connected_))
        return;
    if (active) {
        search_.start();
        look();
    } else {
        search_.stop();
        release();
    }
}

void Gamepad::setConnected(bool connected) {
    if (std::exchange(connected_, connected) != connected)
        emit connectedChanged();
}

void Gamepad::release() {
    poll_.stop();
    repeat_.stop();
    delete std::exchange(notifier_, nullptr);
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    device_.reset();
#endif
    buttons_ = 0;
    axes_ = {};
    setConnected(false);
}

// Une direction tenue défile ; un bouton ne part qu'une fois.
void Gamepad::button(const QString &name, bool down) {
    if (!down) {
        if (held_ == name)
            repeat_.stop();
        return;
    }
    emit pressed(name);
    if (direction(name)) {
        held_ = name;
        repeat_.start(380);
    }
}

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
void Gamepad::look() {
    if (connected_)
        return;
    const QDir inputs("/dev/input");
    for (const auto &name : inputs.entryList({"js*"}, QDir::System | QDir::Files, QDir::Name)) {
        const int handle = ::open(QFile::encodeName(inputs.filePath(name)).constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (handle < 0)
            continue;
        device_ = std::make_unique<QFile>();
        if (!device_->open(handle, QIODevice::ReadOnly | QIODevice::Unbuffered, QFileDevice::AutoCloseHandle)) {
            ::close(handle);
            device_.reset();
            continue;
        }
        notifier_ = new QSocketNotifier(handle, QSocketNotifier::Read, this);
        connect(notifier_, &QSocketNotifier::activated, this, &Gamepad::readEvents);
        setConnected(true);
        return;
    }
}
void Gamepad::readEvents() {
    // L'ordre du noyau pour une manette Xbox ; sur une PlayStation, x est le triangle et y le carré.
    static constexpr const char *names[]{"a", "b", "x", "y", "lb", "rb"};
    js_event event;
    while (notifier_) {
        const auto got = ::read(device_->handle(), &event, sizeof event);
        if (got < 0 && (errno == EAGAIN || errno == EINTR))
            return;
        if (got != sizeof event) { // débranchée
            notifier_->setEnabled(false);
            notifier_->deleteLater();
            notifier_ = nullptr;
            release();
            return;
        }
        if (event.type & JS_EVENT_INIT)
            continue; // l'état de départ, pas un geste
        if (event.type == JS_EVENT_BUTTON && event.number < std::size(names))
            button(names[event.number], event.value != 0);
        else if (event.type == JS_EVENT_AXIS && (event.number == 6 || event.number == 7)) {
            // La croix est un axe : −1, 0 ou 1.
            static constexpr const char *ways[2][2]{{"left", "right"}, {"up", "down"}};
            const int axis = event.number - 6, now = event.value < -16000 ? -1 : event.value > 16000 ? 1 : 0;
            const int before = std::exchange(axes_[size_t(axis)], now);
            if (before && before != now)
                button(ways[axis][before > 0], false);
            if (now && before != now)
                button(ways[axis][now > 0], true);
        }
    }
}
#elif defined(Q_OS_WIN)
void Gamepad::look() {
    if (connected_)
        return;
    if (!xinput_) {
        xinput_ = std::make_unique<QLibrary>("xinput1_4");
        if (!xinput_->load())
            xinput_->setFileName("xinput9_1_0");
    }
    const auto state = reinterpret_cast<GetState>(xinput_->resolve("XInputGetState"));
    PadState now{};
    if (!state || state(0, &now) != 0)
        return;
    buttons_ = now.buttons;
    setConnected(true);
    poll_.start();
}
void Gamepad::readEvents() {
    const auto state = reinterpret_cast<GetState>(xinput_->resolve("XInputGetState"));
    PadState now{};
    if (!state || state(0, &now) != 0) {
        release();
        return;
    }
    const int before = std::exchange(buttons_, now.buttons);
    for (const auto &[mask, name] : padButtons)
        if ((before ^ now.buttons) & mask)
            button(name, now.buttons & mask);
}
#else
void Gamepad::look() {}
void Gamepad::readEvents() {}
#endif
} // namespace t64
