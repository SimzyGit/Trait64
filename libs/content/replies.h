// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
// Ce que toute demande au réseau doit respecter, quel que soit le site.
#include <QNetworkReply>
#include <QNetworkRequest>

namespace t64 {
// Une réponse se garde en mémoire avant d'être lue : au-delà de cette taille, on raccroche.
inline void limitReply(QNetworkReply *reply, qint64 most) {
    QObject::connect(reply, &QNetworkReply::downloadProgress, reply, [reply, most](qint64 received, qint64 total) {
        if (std::max(received, total) > most)
            reply->abort();
    });
}
// Le jeton ne suit jamais une redirection vers un autre site : Qt recopierait l'en-tête.
inline void authorize(QNetworkRequest &request, const QString &token) {
    request.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
}
} // namespace t64
