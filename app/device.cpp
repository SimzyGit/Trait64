// SPDX-License-Identifier: AGPL-3.0-or-later
#include "device.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QPalette>
#include <QStandardPaths>
#include <QStyleHints>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>
#endif

namespace t64::device {
#ifdef Q_OS_ANDROID
namespace {
constexpr auto helper = "io/github/simzygit/trait64/Device";
jobject activity() {
    return QNativeInterface::QAndroidApplication::context().object<jobject>();
}
} // namespace
bool share(const QString &text) {
    QJniObject::callStaticMethod<void>(helper, "share", "(Landroid/content/Context;Ljava/lang/String;)V", activity(),
                                       QJniObject::fromString(text).object<jstring>());
    return true;
}
void vibrate(bool strong) {
    QJniObject::callStaticMethod<void>(helper, "vibrate", "(Landroid/content/Context;Z)V", activity(), jboolean(strong));
}
void keepAwake(bool on) {
    QJniObject::callStaticMethod<void>(helper, "keepAwake", "(Landroid/content/Context;Z)V", activity(), jboolean(on));
}
void systemBars(const QColor &color, bool light) {
    QJniObject::callStaticMethod<void>(helper, "systemBars", "(Landroid/content/Context;IZ)V", activity(),
                                       jint(color.rgb()), jboolean(light));
}
bool darkSystem() {
    return QJniObject::callStaticMethod<jboolean>(helper, "dark", "(Landroid/content/Context;)Z", activity());
}
void remindDaily(int hour) {
    QJniObject::callStaticMethod<void>("io/github/simzygit/trait64/Reminder", "schedule", "(Landroid/content/Context;I)V", activity(), jint(hour));
}
QString inbox() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}
#else
bool share(const QString &) {
    return false;
}
void vibrate(bool) {
}
void keepAwake(bool) {
}
void systemBars(const QColor &, bool) {
}
void remindDaily(int) {
}
bool darkSystem() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#else
    return QGuiApplication::palette().color(QPalette::Window).lightness() < 128;
#endif
}
QString inbox() {
    return qEnvironmentVariable("T64_INBOX"); // les tests y déposent un partage
}
#endif
bool onBattery() {
#ifdef Q_OS_WIN
    SYSTEM_POWER_STATUS power;
    return GetSystemPowerStatus(&power) && power.ACLineStatus == 0;
#else
    const QDir supplies("/sys/class/power_supply");
    const auto read = [&](const QString &name) {
        QFile file(supplies.filePath(name));
        return file.open(QIODevice::ReadOnly) ? file.read(64).trimmed() : QByteArray();
    };
    bool discharging = false;
    for (const auto &name : supplies.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (read(name + "/online") == "1")
            return false; // branché quelque part
        // La pile d'une souris sans fil se déclare aussi : elle ne dit rien de l'ordinateur.
        discharging = discharging || (read(name + "/status") == "Discharging" && read(name + "/scope") != "Device");
    }
    return discharging;
#endif
}
} // namespace t64::device
