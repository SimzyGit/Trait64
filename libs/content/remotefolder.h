// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QString>
#include <QUrl>

namespace t64 {
// Un dossier sur un serveur, en WebDAV (Nextcloud, ownCloud, un NAS…) ou en FTP. Il ne sert
// qu'à déposer et à reprendre un fichier. Les appels attendent la réponse : ils se font
// depuis un fil de travail, jamais depuis celui de la fenêtre.
class RemoteFolder {
  public:
    RemoteFolder(const QUrl &url, const QString &user, const QString &password);
    // Une adresse que l'on sait servir, le dossier terminé par « / » ; vide sinon, avec le
    // motif. Un mot de passe ne part pas en clair sur Internet : http n'est accepté que
    // vers une machine du réseau local.
    static QUrl checked(const QString &text, QString *error);
    static bool isRemote(const QString &text);

    // Reprend `name` dans le fichier local `path`. `found` dit s'il existait. Rend un
    // message d'erreur, vide si tout va bien.
    QString download(const QString &name, const QString &path, bool *found);
    // Dépose le fichier local. Si un autre appareil l'a réécrit depuis download(), rien
    // n'est écrasé et l'erreur le dit (en WebDAV, où le serveur sait le vérifier).
    QString upload(const QString &path, const QString &name);

  private:
    QString ftp(const QString &name, const QString &path, bool sending, bool *found);
    QUrl url_;
    QString user_, password_;
    QByteArray version_; // l'ETag lu par download()
    bool known_ = false, existed_ = false;
};
} // namespace t64
