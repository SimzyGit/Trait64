// SPDX-License-Identifier: AGPL-3.0-or-later
// De quoi confier un message à un relais sans qu'il puisse le lire ni le modifier : la clé est
// dans l'invitation, le relais n'en connaît qu'une empreinte.
#pragma once
#include <QByteArray>
#include <QString>
#include <optional>
namespace t64 {
// Une clé de 160 bits, écrite en 32 lettres et chiffres sans ambiguïté.
QString freshInvitation();
// L'invitation recopiée à la main ou collée avec ses tirets ; vide si ce n'en est pas une.
QString cleanInvitation(const QString &text);
// Le nom du canal chez le relais : ne dit rien de la clé.
QString channelOf(const QString &invitation);
// HMAC-SHA256 en compteur pour chiffrer, un second HMAC, d'une autre clé, pour authentifier.
QByteArray seal(const QByteArray &clear, const QString &invitation);
std::optional<QByteArray> unseal(const QByteArray &sealed, const QString &invitation);
} // namespace t64
