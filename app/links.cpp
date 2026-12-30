// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce qu'on demande à Trait64 d'ouvrir de l'extérieur : un fichier, ou un lien.
//   trait64://fen/rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR_b_KQkq_-_0_1
//   trait64://partie/1234      la partie 1234 de la bibliothèque
#include "controller.h"
#include <QDir>
#include <QFileInfo>
#include <QUrl>

QString Controller::targetOf(const QStringList &arguments) {
    for (const auto &argument : arguments.mid(1)) {
        if (argument.startsWith("trait64:", Qt::CaseInsensitive))
            return argument;
        // Le chemin est rendu entier : une fenêtre déjà ouverte a un autre dossier courant.
        const QUrl url(argument);
        const auto path = url.isLocalFile() ? url.toLocalFile() : argument;
        if (!argument.startsWith('-') && QFileInfo(path).isFile())
            return QFileInfo(path).absoluteFilePath();
    }
    return {};
}
void Controller::openTarget(const QString &target) {
    if (target.isEmpty())
        return;
    if (!target.startsWith("trait64:", Qt::CaseInsensitive)) {
        importFile(QUrl::fromLocalFile(target).toString());
        return;
    }
    const QUrl url(target);
    const auto rest = url.path(QUrl::FullyDecoded).mid(1);
    if (url.host() == "fen") {
        setFen(QString(rest).replace('_', ' '));
        return;
    }
    bool number = false;
    const auto id = rest.toLongLong(&number);
    if (number && id > 0 && (url.host() == "partie" || url.host() == "game"))
        loadGame(id);
    else
        emit message(tr("Ce lien Trait64 n’est pas reconnu."), true);
}
