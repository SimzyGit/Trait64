// SPDX-License-Identifier: AGPL-3.0-or-later
// La liste des inscrits d'un tournoi, telle que Chess-Results l'exporte (.xlsx), ou un tableau
// enregistré en CSV. Les colonnes se reconnaissent à leur titre, dans la langue du site.
#pragma once
#include <QString>
#include <QVariantList>

namespace t64 {
// [{name, elo, fideId, federation, club}] dans l'ordre du fichier. Lève une exception avec un
// message lisible quand aucun joueur n'est reconnu.
QVariantList readEntrants(const QString &path, QString *title = nullptr);
} // namespace t64
