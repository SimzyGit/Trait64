// SPDX-License-Identifier: AGPL-3.0-or-later
#include "install.h"
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QProcess>
#include <QThread>
#include <stdexcept>
namespace t64 {
void swapFiles(const QString &fresh, const QString &folder, int patience) {
    const QDir source(fresh), target(folder), kept(folder + "/.previous");
    if (fresh.isEmpty() || !source.exists() || !target.exists())
        throw std::runtime_error("Dossier de mise à jour introuvable.");
    QStringList files;
    for (QDirIterator it(fresh, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories); it.hasNext();)
        files << source.relativeFilePath(it.next());
    QDir(kept).removeRecursively();
    QElapsedTimer clock;
    clock.start();
    // Windows garde un programme ouvert verrouillé quelques instants après sa fermeture.
    const auto insist = [&](auto action) {
        while (!action()) {
            if (clock.elapsed() >= patience)
                return false;
            QThread::msleep(200);
        }
        return true;
    };
    QStringList moved, placed;
    try {
        for (const auto &name : files) {
            const auto from = source.filePath(name), to = target.filePath(name), old = kept.filePath(name);
            QDir().mkpath(QFileInfo(to).path());
            if (QFileInfo::exists(to)) {
                QDir().mkpath(QFileInfo(old).path());
                if (!insist([&] { return QFile::rename(to, old); }))
                    throw std::runtime_error("Un fichier de Trait64 est encore utilisé.");
                moved << name;
            }
            if (!QFile::copy(from, to))
                throw std::runtime_error("Copie interrompue.");
            placed << name;
        }
    } catch (const std::exception &) {
        for (const auto &name : placed)
            QFile::remove(target.filePath(name));
        for (const auto &name : moved) {
            QFile::remove(target.filePath(name));
            QFile::rename(kept.filePath(name), target.filePath(name));
        }
        throw;
    }
}
QString macInstallScript() {
    return QStringLiteral(R"(set -e
mounted=$(mktemp -d)
/usr/bin/hdiutil attach -quiet -nobrowse -readonly -mountpoint "$mounted" "$1"
trap '/usr/bin/hdiutil detach -quiet "$mounted" || true' EXIT
rm -rf "$2.new"
/usr/bin/ditto "$mounted/trait64.app" "$2.new"
test -x "$2.new/Contents/MacOS/trait64"
rm -rf "$2.previous"
mv "$2" "$2.previous"
mv "$2.new" "$2" || { mv "$2.previous" "$2"; exit 1; })");
}
bool installOver(const QStringList &arguments) {
    const int at = arguments.indexOf("--install-over");
    if (at < 0 || at + 1 >= arguments.size())
        return false;
    const QString folder = arguments[at + 1], own = QCoreApplication::applicationDirPath();
    if (QDir(own) == QDir(folder))
        return false;
    try {
        swapFiles(own, folder, 30000);
    } catch (const std::exception &e) {
        qWarning().noquote() << "Trait64, mise à jour :" << QString::fromUtf8(e.what());
    }
    // Remplacé ou remis en place, c'est le programme habituel qui repart.
    QProcess::startDetached(folder + "/" + QFileInfo(QCoreApplication::applicationFilePath()).fileName(), {"--wait-for-unlock"});
    return true;
}
} // namespace t64
