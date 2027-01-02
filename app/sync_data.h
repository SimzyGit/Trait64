// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce que deux appareils s'échangent : répertoires, études, annotations, profils et réglages.
// Le dossier partagé (sync.cpp) et la liaison directe (direct_sync.cpp) s'en servent.
#pragma once
#include <QMap>
#include <QVariantMap>

namespace t64 {
class Database;
using SyncFiles = QMap<QString, QByteArray>;
// Les réglages qui suivent l'utilisateur ; les chemins restent propres à chaque machine.
const QStringList &syncedPreferences();
// Fond dans la base ce que l'autre appareil envoie. Rend {applied, remote, repertoires, studies,
// annotated} ; rien n'est jamais retiré.
QVariantMap mergeSync(Database &db, const QString &data, const SyncFiles &files);
// Tout ce que cet appareil a, réglages de l'autre compris quand il vient de les reprendre.
SyncFiles gatherSync(Database &db, const QString &data, const QString &device, const QVariantMap &local,
                     const QVariantMap &remote = {});
// Deux jeux de réglages réunis : l'autre l'emporte, les listes s'additionnent.
QVariantMap uniteSettings(QVariantMap local, const QVariantMap &remote);
qint64 syncStamp(const SyncFiles &files, QString *device = nullptr);
} // namespace t64
