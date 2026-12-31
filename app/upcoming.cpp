// SPDX-License-Identifier: AGPL-3.0-or-later
// Où jouer bientôt : les tournois déclarés à la FIDE, fédération par fédération. Rien ne part
// tant qu'on n'ouvre pas la fenêtre, et seule la fédération demandée est envoyée.
#include "controller.h"
#include "upcoming.h"
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSaveFile>
#include <QUrlQuery>

namespace {
constexpr const char *kFederations[] = {
    "ALB", "ALG", "AND", "ARG", "ARM", "AUS", "AUT", "AZE", "BAN", "BEL", "BIH", "BLR", "BOL", "BRA", "BUL", "CAN",
    "CHI", "CHN", "CIV", "COL", "CRC", "CRO", "CUB", "CYP", "CZE", "DEN", "DOM", "ECU", "EGY", "ENG", "ESP", "EST",
    "FIN", "FRA", "GEO", "GER", "GRE", "HUN", "INA", "IND", "IRI", "IRL", "ISL", "ISR", "ITA", "JPN", "KAZ", "KGZ",
    "KOR", "KOS", "LAT", "LTU", "LUX", "MAD", "MAR", "MAS", "MDA", "MEX", "MGL", "MKD", "MLT", "MNC", "MNE", "NED",
    "NGR", "NOR", "NZL", "PER", "PHI", "POL", "POR", "ROU", "RSA", "RUS", "SCO", "SEN", "SGP", "SLO", "SRB", "SRI",
    "SUI", "SVK", "SWE", "THA", "TKM", "TUN", "TUR", "UAE", "UKR", "URU", "USA", "UZB", "VEN", "VIE", "WLS"};
} // namespace

QVariantList Controller::federations() const {
    QVariantList list;
    for (const QString code : kFederations)
        list << QVariantMap{{"code", code}, {"name", QString(countryName(code) + " · " + code)}};
    std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["name"].toString().localeAwareCompare(b.toMap()["name"].toString()) < 0;
    });
    return list;
}

QString Controller::homeFederation() const {
    if (const auto chosen = settings_.value("tournamentFederation").toString(); !chosen.isEmpty())
        return chosen;
    for (const auto &profile : profiles())
        if (const auto code = profile.toMap()["fideCountry"].toString(); !code.isEmpty())
            return code;
    const auto country = QLocale::territoryToCode(QLocale::system().territory());
    for (const QString code : kFederations)
        if (t64::isoCountry(code).left(2) == country)
            return code;
    return "FRA";
}

void Controller::fetchTournaments(const QString &federation) {
    const auto known = std::ranges::any_of(kFederations, [&](const char *code) { return federation == QLatin1String(code); });
    if (!known || upcoming_["running"].toBool())
        return;
    settings_.setValue("tournamentFederation", federation);
    // Une fois par heure suffit : la liste bouge peu, et le serveur est à tout le monde.
    if (upcoming_["federation"] == federation && !upcoming_.contains("error") &&
        upcoming_["at"].toDateTime().secsTo(QDateTime::currentDateTime()) < 3600)
        return;
    upcoming_ = {{"running", true}, {"federation", federation}};
    emit upcomingChanged();
    if (!upcomingNetwork_)
        upcomingNetwork_ = new QNetworkAccessManager(this);
    QUrl url(qEnvironmentVariable("T64_FIDE_TOURNAMENTS", "https://ratings.fide.com/a_tournaments.php"));
    QUrlQuery query;
    query.addQueryItem("country", federation);
    url.setQuery(query);
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "Mozilla/5.0 (compatible; Trait64)");
    request.setRawHeader("X-Requested-With", "XMLHttpRequest");
    request.setTransferTimeout(20000);
    auto *reply = upcomingNetwork_->get(request);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > 8 * 1024 * 1024)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, federation] {
        reply->deleteLater();
        upcoming_ = {{"running", false}, {"federation", federation}, {"at", QDateTime::currentDateTime()}};
        try {
            if (reply->error() != QNetworkReply::NoError)
                throw std::runtime_error((tr("La FIDE ne répond pas : ") + reply->errorString()).toStdString());
            upcoming_["rows"] = t64::upcomingTournaments(reply->readAll(), QDate::currentDate());
        } catch (const std::exception &e) {
            upcoming_["error"] = tr(e.what());
        }
        emit upcomingChanged();
    });
}

void Controller::saveTournament(const QVariantMap &tournament, const QString &url) {
    try {
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        QSaveFile output(path);
        const auto bytes = t64::tournamentEvent(tournament);
        if (!output.open(QIODevice::WriteOnly) || output.write(bytes) != bytes.size() || !output.commit())
            throw std::runtime_error(output.errorString().toStdString());
        emit message(tr("Tournoi enregistré : ouvrez le fichier pour l’ajouter à votre agenda."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
