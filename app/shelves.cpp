// SPDX-License-Identifier: AGPL-3.0-or-later
// Ranger la bibliothèque : dossiers des bases, compactage, archives chiffrées de ChessBase, et
// marque-pages posés sur une position.
#include "cbz.h"
#include "controller.h"
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QLocale>
#include <QUrl>
#include <QtConcurrentRun>

void Controller::setBaseFolder(const QVariantList &ids, const QString &folder) {
    try {
        if (busy_)
            throw std::runtime_error("Attendez la fin du traitement.");
        db_->setFolder(ids, folder);
        refreshLibrary();
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::compactLibrary() {
    runLibraryTask("library", [](t64::Database &db, ImportResult &r) {
        const auto [before, after] = db.compact();
        const QLocale locale;
        r.detail = tr("Bibliothèque compactée : %1 avant, %2 après.")
                       .arg(locale.formattedDataSize(before), locale.formattedDataSize(after));
    });
}

void Controller::unlockArchive(const QString &url, const QString &password) {
    if (unlocking_)
        return;
    const QUrl source(url);
    const auto path = source.isLocalFile() ? source.toLocalFile() : url;
    unlocked_ = std::make_unique<QTemporaryDir>();
    if (!unlocked_->isValid()) {
        emit message(tr("Dossier temporaire impossible à créer."), true);
        return;
    }
    const auto output = unlocked_->filePath(QFileInfo(path).completeBaseName() + ".cbv");
    unlocking_ = true;
    emit unlockingChanged();
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, output] {
        watcher->deleteLater();
        unlocking_ = false;
        emit unlockingChanged();
        if (const auto error = watcher->result(); error.isEmpty())
            emit archiveUnlocked(QUrl::fromLocalFile(output).toString());
        else
            emit message(error, true);
    });
    watcher->setFuture(QtConcurrent::run([path, password, output] {
        try {
            t64::chessbase::decryptArchive(path, password, output);
            return QString();
        } catch (const std::exception &e) {
            return QString::fromUtf8(e.what());
        }
    }));
}

QVariantList Controller::bookmarks() const {
    try {
        return db_->bookmarks();
    } catch (const std::exception &) {
        return {};
    }
}

void Controller::addBookmark(const QString &name) {
    try {
        if (trainingActive())
            throw std::runtime_error("Terminez l’exercice en cours.");
        QStringList path;
        for (int n = node_; n > 0; n = game_.nodes[n].parent)
            path.prepend(QString::fromStdString(game_.nodes[n].uci));
        auto title = name.simplified().left(200);
        if (title.isEmpty()) {
            const auto white = playerLabel(game_.tags["White"], true), black = playerLabel(game_.tags["Black"], false);
            title = white + " – " + black;
            if (!path.isEmpty())
                title += tr(", coup %1").arg((path.size() + 1) / 2);
        }
        db_->addBookmark(title, QString::fromStdString(game_.nodes[node_].fen), gameId_, path);
        emit bookmarksChanged();
        emit message(tr("Marque-page posé : %1").arg(title));
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::removeBookmark(qint64 id) {
    try {
        db_->removeBookmark(id);
        emit bookmarksChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::openBookmark(qint64 id) {
    try {
        const auto mark = db_->bookmark(id);
        if (mark.isEmpty())
            throw std::runtime_error("Ce marque-page n’existe plus.");
        const auto game = mark["game"].toLongLong();
        if (game > 0) {
            replaceGame(db_->load(game), game);
            // La partie a pu être modifiée depuis : on suit le chemin tant qu'il existe.
            int at = 0;
            for (const auto &uci : mark["path"].toStringList()) {
                const auto wanted = uci.toStdString();
                const auto &next = game_.nodes[at].children;
                const auto found = std::find_if(next.begin(), next.end(),
                                                [&](int n) { return game_.nodes[n].uci == wanted; });
                if (found == next.end())
                    break;
                at = *found;
            }
            if (game_.nodes[at].fen == mark["fen"].toString().toStdString()) {
                navigate(at);
                return;
            }
        }
        setFen(mark["fen"].toString());
    } catch (const std::exception &e) {
        fail(e);
    }
}
