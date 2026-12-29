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
// Le code FIDE, et celui du pays pour en écrire le nom dans sa langue.
constexpr std::pair<const char *, const char *> kFederations[] = {
    {"ALB", "AL"}, {"ALG", "DZ"}, {"AND", "AD"}, {"ARG", "AR"}, {"ARM", "AM"}, {"AUS", "AU"}, {"AUT", "AT"}, {"AZE", "AZ"},
    {"BAN", "BD"}, {"BEL", "BE"}, {"BIH", "BA"}, {"BLR", "BY"}, {"BOL", "BO"}, {"BRA", "BR"}, {"BUL", "BG"}, {"CAN", "CA"},
    {"CHI", "CL"}, {"CHN", "CN"}, {"CIV", "CI"}, {"COL", "CO"}, {"CRC", "CR"}, {"CRO", "HR"}, {"CUB", "CU"}, {"CYP", "CY"},
    {"CZE", "CZ"}, {"DEN", "DK"}, {"DOM", "DO"}, {"ECU", "EC"}, {"EGY", "EG"}, {"ENG", "GB"}, {"ESP", "ES"}, {"EST", "EE"},
    {"FIN", "FI"}, {"FRA", "FR"}, {"GEO", "GE"}, {"GER", "DE"}, {"GRE", "GR"}, {"HUN", "HU"}, {"INA", "ID"}, {"IND", "IN"},
    {"IRI", "IR"}, {"IRL", "IE"}, {"ISL", "IS"}, {"ISR", "IL"}, {"ITA", "IT"}, {"JPN", "JP"}, {"KAZ", "KZ"}, {"KGZ", "KG"},
    {"KOR", "KR"}, {"KOS", "XK"}, {"LAT", "LV"}, {"LTU", "LT"}, {"LUX", "LU"}, {"MAD", "MG"}, {"MAR", "MA"}, {"MAS", "MY"},
    {"MDA", "MD"}, {"MEX", "MX"}, {"MGL", "MN"}, {"MKD", "MK"}, {"MLT", "MT"}, {"MNC", "MC"}, {"MNE", "ME"}, {"NED", "NL"},
    {"NGR", "NG"}, {"NOR", "NO"}, {"NZL", "NZ"}, {"PER", "PE"}, {"PHI", "PH"}, {"POL", "PL"}, {"POR", "PT"}, {"ROU", "RO"},
    {"RSA", "ZA"}, {"RUS", "RU"}, {"SCO", "GB"}, {"SEN", "SN"}, {"SGP", "SG"}, {"SLO", "SI"}, {"SRB", "RS"}, {"SRI", "LK"},
    {"SUI", "CH"}, {"SVK", "SK"}, {"SWE", "SE"}, {"THA", "TH"}, {"TKM", "TM"}, {"TUN", "TN"}, {"TUR", "TR"}, {"UAE", "AE"},
    {"UKR", "UA"}, {"URU", "UY"}, {"USA", "US"}, {"UZB", "UZ"}, {"VEN", "VE"}, {"VIE", "VN"}, {"WLS", "GB"}};
} // namespace

QVariantList Controller::federations() const {
    QVariantList list;
    for (const auto &[code, country] : kFederations) {
        const QString id = code;
        // Les fédérations britanniques partagent un pays ; elles gardent leur propre nom.
        const QString name = id == "ENG"   ? QStringLiteral("England")
                          : id == "SCO" ? QStringLiteral("Scotland")
                          : id == "WLS" ? QStringLiteral("Wales")
                                        : QLocale::territoryToString(QLocale::codeToTerritory(QString::fromLatin1(country)));
        list << QVariantMap{{"code", id}, {"name", QString(name + " · " + id)}};
    }
    std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["name"].toString() < b.toMap()["name"].toString();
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
    for (const auto &[code, own] : kFederations)
        if (country == QLatin1String(own))
            return code;
    return "FRA";
}

void Controller::fetchTournaments(const QString &federation) {
    const auto known = std::ranges::any_of(kFederations, [&](const auto &f) { return federation == QLatin1String(f.first); });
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
