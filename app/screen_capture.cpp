// SPDX-License-Identifier: AGPL-3.0-or-later
// Lire l'échiquier affiché ailleurs sur l'écran : une vidéo, un site, un livre dans un autre
// lecteur. L'image de l'écran reste en mémoire et disparaît avec la fenêtre de capture.
#include "controller.h"
#include "diagram_reader.h"
#include "scanned.h"
#include <algorithm>
#include <cmath>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QImageReader>
#include <QScreen>
#include <QTimer>
#include <QWindow>
#include <QtConcurrentRun>
#ifdef T64_HAVE_DBUS
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QRandomGenerator>
#endif

void Controller::captureScreen(QWindow *window) {
    if (capturing_)
        return;
#ifdef T64_HAVE_DBUS
    // Sous Wayland, une application ne voit pas l'écran : le bureau fait la capture, avec son
    // propre outil, et ne nous en donne que ce que l'utilisateur a choisi.
    if (QGuiApplication::platformName().startsWith("wayland")) {
        auto bus = QDBusConnection::sessionBus();
        const auto token = "trait64_" + QString::number(QRandomGenerator::global()->generate());
        const auto sender = bus.baseService().mid(1).replace('.', '_');
        const auto handle = "/org/freedesktop/portal/desktop/request/" + sender + '/' + token;
        bus.connect("org.freedesktop.portal.Desktop", handle, "org.freedesktop.portal.Request", "Response", this,
                    SLOT(portalAnswered(uint, QVariantMap)));
        auto call = QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                                                   "org.freedesktop.portal.Screenshot", "Screenshot");
        call << QString() << QVariantMap{{"handle_token", token}, {"interactive", true}};
        capturing_ = true;
        auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
            watcher->deleteLater();
            if (!watcher->isError())
                return;
            capturing_ = false;
            emit message(tr("Ce bureau ne permet pas la capture d’écran : faites-la vous-même, puis collez l’image dans l’éditeur de position."), true);
        });
        return;
    }
#endif
    // La fenêtre s'efface d'abord : ce qu'on veut lire est derrière elle.
    capturing_ = true;
    const auto state = window ? window->windowStates() : Qt::WindowStates();
    auto *screen = window && window->screen() ? window->screen() : QGuiApplication::primaryScreen();
    if (window)
        window->hide();
    QTimer::singleShot(350, this, [this, window = QPointer<QWindow>(window), screen = QPointer<QScreen>(screen), state] {
        const auto image = screen ? screen->grabWindow(0).toImage() : QImage();
        if (window) {
            window->setWindowStates(state);
            window->show();
            window->requestActivate();
        }
        capturing_ = false;
        if (image.isNull()) {
            emit message(tr("L’écran n’a pas pu être lu : faites la capture vous-même, puis collez l’image dans l’éditeur de position."), true);
            return;
        }
        reader_->holdScreen(image);
        emit screenCaptured();
    });
}
void Controller::portalAnswered(uint response, const QVariantMap &results) {
    capturing_ = false;
#ifdef T64_HAVE_DBUS
    if (response != 0)
        return; // annulé
    const auto path = QUrl(results.value("uri").toString()).toLocalFile();
    const auto image = QImageReader(path).read();
    QString why;
    const auto fen = t64::readDiagram(image, &why);
    if (fen.isEmpty())
        emit message(why, true);
    else
        emit screenRead(fen);
#else
    Q_UNUSED(response) Q_UNUSED(results)
#endif
}
// Une zone donnée en fractions de l'image, qui n'en sort jamais.
static QRect zoneOf(const QImage &image, double x, double y, double width, double height) {
    const auto inside = [](double value, int size) { return value > 0 ? int(std::lround(std::min(value, 1.) * size)) : 0; };
    const QPoint at(inside(x, image.width()), inside(y, image.height()));
    return QRect(at, QSize(std::min(inside(width, image.width()), image.width() - at.x()),
                           std::min(inside(height, image.height()), image.height() - at.y())));
}
// Un point de l'image, ou une zone tracée autour de l'échiquier ; en fractions de l'image.
void Controller::readCapture(double x, double y, double width, double height) {
    const auto image = reader_->heldScreen();
    if (image.isNull() || readingCapture_.isRunning())
        return;
    const auto zone = zoneOf(image, x, y, width, height);
    readingCapture_.setFuture(QtConcurrent::run([image, zone] {
        return zone.width() < 40 || zone.height() < 40 ? t64::readDiagramAt(image, zone.topLeft()) : t64::readDiagram(image.copy(zone));
    }));
}
// Une liste de coups affichée ailleurs : son texte part dans la feuille de partie, où chaque coup
// douteux se corrige avant d'ouvrir la partie.
void Controller::readCaptureText(double x, double y, double width, double height) {
    const auto image = reader_->heldScreen();
    const auto zone = zoneOf(image, x, y, width, height);
    if (image.isNull() || zone.width() < 30 || zone.height() < 12)
        return;
    if (t64::tesseractPath().isEmpty()) {
        emit message(tr("La lecture du texte demande Tesseract (gratuit) : installez-le, puis recommencez."), true);
        emit screenText({});
        return;
    }
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher] {
        watcher->deleteLater();
        emit screenText(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([part = image.copy(zone)]() -> QString {
        try {
            // Un écran a des lettres de dix pixels : Tesseract en veut trente.
            const int scale = part.width() < 700 ? 3 : 2;
            return t64::readScannedPage(part.scaled(part.size() * scale, Qt::KeepAspectRatio, Qt::SmoothTransformation)).text;
        } catch (const std::exception &) {
            return {};
        }
    }));
}
void Controller::dropCapture() { reader_->holdScreen({}); }
void Controller::setupCapture() {
    connect(&readingCapture_, &QFutureWatcher<QString>::finished, this, [this] { emit screenRead(readingCapture_.result()); });
}
