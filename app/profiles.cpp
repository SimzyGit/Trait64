// SPDX-License-Identifier: AGPL-3.0-or-later
// Profils de joueur, à la manière d'En Croissant : un même utilisateur rassemble sous un
// seul nom ses comptes Lichess et Chess.com et son profil FIDE. Les comptes continuent
// d'être enregistrés comme avant et portent seulement le nom de leur profil : la
// synchronisation existante n'en sait rien et n'a pas à changer.
#include "style.h"
#include "accuracy.h"
#include "book.h"
#include "controller.h"
#include "opening_names.h"
#include "crosstable.h"
#include "rating.h"
#include "require.h"
#include <QtConcurrent>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>
#include <algorithm>
#include <cmath>
using t64::require;

namespace {
// Un nom de profil sert de clé pour rattacher les comptes : il doit rester lisible et
// stable, donc ni vide, ni fait d'espaces, ni interminable.
QString cleanName(const QString &name) {
    return name.simplified().left(60);
}
} // namespace

QVariantList Controller::profiles() const {
    const auto saved = settings_.value("profiles").toList();
    const auto accounts = settings_.value("onlineAccounts").toList();
    QVariantList result;
    for (const auto &value : saved) {
        auto profile = value.toMap();
        // Les comptes rattachés sont recomposés à la lecture : une seule source de
        // vérité, donc aucun risque de voir les deux listes se contredire.
        QVariantList linked;
        for (int i = 0; i < accounts.size(); ++i) {
            const auto account = accounts[i].toMap();
            if (account["profile"].toString() == profile["name"].toString())
                linked << QVariantMap{{"index", i}, {"site", account["site"]}, {"user", account["user"]}};
        }
        profile["accounts"] = linked;
        result << profile;
    }
    return result;
}

void Controller::addProfile(const QString &name) {
    try {
        const auto wanted = cleanName(name);
        require(!wanted.isEmpty(), "Donnez un nom à ce profil.");
        auto list = settings_.value("profiles").toList();
        require(list.size() < 32, "32 profils au maximum.");
        for (const auto &value : list)
            require(value.toMap()["name"].toString().compare(wanted, Qt::CaseInsensitive) != 0,
                    "Ce profil existe déjà.");
        list << QVariantMap{{"name", wanted}};
        settings_.setValue("profiles", list);
        emit profilesChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}

namespace {
// Les mesures suivies ; « lower » quand moins vaut mieux.
const QHash<QString, bool> &goalMetrics() {
    static const QHash<QString, bool> metrics{{"games", false},   {"score", false},  {"accuracy", false},
                                              {"blunders", true}, {"zeitnot", true}, {"puzzles", false}};
    return metrics;
}
} // namespace

void Controller::setProfileGoal(int index, const QString &metric, double target) {
    try {
        auto list = settings_.value("profiles").toList();
        require(index >= 0 && index < list.size(), "Profil introuvable.");
        require(goalMetrics().contains(metric), "Objectif inconnu.");
        auto profile = list[index].toMap();
        auto goals = profile["goals"].toMap();
        if (target > 0)
            goals[metric] = target;
        else
            goals.remove(metric);
        profile["goals"] = goals;
        list[index] = profile;
        settings_.setValue("profiles", list);
        emit profilesChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::requestGoals() {
    struct Aim {
        QStringList names;
        QVariantMap goals, head;
    };
    std::vector<Aim> aims;
    const auto all = profiles();
    for (int index = 0; index < all.size(); ++index)
        if (const auto profile = all[index].toMap(); !profile["goals"].toMap().isEmpty())
            aims.push_back({profileNames(index), profile["goals"].toMap(),
                            {{"profile", profile["name"].toString().trimmed()}, {"profileIndex", index}}});
    if (aims.empty() && !sheets_[5].running) {
        emit goalsReady({});
        return;
    }
    readSheet(5, [aims = std::move(aims)](t64::Database &db) {
        QVariantList report;
        for (const auto &[names, goals, head] : aims) {
            const auto weeks = db.weeklyProgress(names, QDate::currentDate(), 8);
            QVariantList rows;
            for (auto it = goals.cbegin(); it != goals.cend(); ++it) {
                const bool lower = goalMetrics().value(it.key());
                const double target = it.value().toDouble();
                QVariantList values, met;
                int streak = 0;
                for (const auto &week : weeks) {
                    const auto value = week.toMap()[it.key()];
                    values << value;
                    const bool ok = value.isValid() && !value.isNull() &&
                                    (lower ? value.toDouble() <= target : value.toDouble() >= target);
                    met << ok;
                }
                // La série en cours, semaine passée comprise : la semaine entamée ne la casse pas.
                for (qsizetype i = met.size() - 1; i >= 0; --i) {
                    if (met[i].toBool())
                        ++streak;
                    else if (i != met.size() - 1)
                        break;
                }
                rows << QVariantMap{{"metric", it.key()}, {"target", target}, {"lower", lower},
                                    {"values", values}, {"met", met}, {"streak", streak}};
            }
            auto one = head;
            one["goals"] = rows;
            report << one;
        }
        return QVariantMap{{"report", report}};
    }, [this](const QVariantMap &found) { emit goalsReady(found["report"].toList()); });
}

void Controller::renameProfile(int index, const QString &name) {
    try {
        const auto wanted = cleanName(name);
        require(!wanted.isEmpty(), "Donnez un nom à ce profil.");
        auto list = settings_.value("profiles").toList();
        require(index >= 0 && index < list.size(), "Profil introuvable.");
        const auto previous = list[index].toMap()["name"].toString();
        if (previous == wanted)
            return;
        for (int i = 0; i < list.size(); ++i)
            require(i == index ||
                        list[i].toMap()["name"].toString().compare(wanted, Qt::CaseInsensitive) != 0,
                    "Ce profil existe déjà.");
        auto profile = list[index].toMap();
        profile["name"] = wanted;
        list[index] = profile;
        settings_.setValue("profiles", list);
        // Les comptes désignent leur profil par son nom : les suivre évite qu'un
        // renommage les détache en silence.
        auto accounts = settings_.value("onlineAccounts").toList();
        bool moved = false;
        for (int i = 0; i < accounts.size(); ++i) {
            auto account = accounts[i].toMap();
            if (account["profile"].toString() != previous)
                continue;
            account["profile"] = wanted;
            accounts[i] = account;
            moved = true;
        }
        if (moved)
            settings_.setValue("onlineAccounts", accounts);
        emit profilesChanged();
        emit accountsChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::removeProfile(int index) {
    try {
        auto list = settings_.value("profiles").toList();
        require(index >= 0 && index < list.size(), "Profil introuvable.");
        const auto name = list[index].toMap()["name"].toString();
        list.removeAt(index);
        settings_.setValue("profiles", list);
        // Retirer un profil ne retire ni les comptes ni les parties : ils redeviennent
        // simplement non rattachés, et restent synchronisables comme avant.
        auto accounts = settings_.value("onlineAccounts").toList();
        bool detached = false;
        for (int i = 0; i < accounts.size(); ++i) {
            auto account = accounts[i].toMap();
            if (account["profile"].toString() != name)
                continue;
            account.remove("profile");
            accounts[i] = account;
            detached = true;
        }
        if (detached)
            settings_.setValue("onlineAccounts", accounts);
        emit profilesChanged();
        emit accountsChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::setAccountProfile(int accountIndex, const QString &profileName) {
    try {
        auto accounts = settings_.value("onlineAccounts").toList();
        require(accountIndex >= 0 && accountIndex < accounts.size(), "Compte introuvable.");
        const auto wanted = cleanName(profileName);
        if (!wanted.isEmpty()) {
            bool known = false;
            for (const auto &value : settings_.value("profiles").toList())
                known |= value.toMap()["name"].toString() == wanted;
            require(known, "Profil introuvable.");
        }
        auto account = accounts[accountIndex].toMap();
        if (wanted.isEmpty())
            account.remove("profile");
        else
            account["profile"] = wanted;
        accounts[accountIndex] = account;
        settings_.setValue("onlineAccounts", accounts);
        emit profilesChanged();
        emit accountsChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::addProfileAccount(int profileIndex, const QString &site, const QString &user) {
    try {
        const auto profiles = settings_.value("profiles").toList();
        require(profileIndex >= 0 && profileIndex < profiles.size(), "Profil introuvable.");
        const auto name = user.trimmed();
        require(QStringList{"lichess", "chesscom"}.contains(site) && t64::OnlineGames::validUser(name),
                "Pseudo invalide : lettres, chiffres, - et _ uniquement.");
        const auto owner = profiles[profileIndex].toMap()["name"].toString();
        auto accounts = settings_.value("onlineAccounts").toList();
        int found = -1;
        for (int i = 0; i < accounts.size(); ++i) {
            const auto account = accounts[i].toMap();
            if (account["site"] == site && account["user"].toString().compare(name, Qt::CaseInsensitive) == 0)
                found = i;
        }
        const bool created = found < 0;
        if (created) {
            accounts << QVariantMap{{"site", site}, {"user", name}, {"games", 0}};
            found = int(accounts.size()) - 1;
        }
        auto account = accounts[found].toMap();
        account["profile"] = owner;
        accounts[found] = account;
        settings_.setValue("onlineAccounts", accounts);
        emit accountsChanged();
        emit profilesChanged();
        if (created)
            syncOnlineAccount(found);
    } catch (const std::exception &e) {
        fail(e);
    }
}

// La vignette d'un portrait dans le dossier de données ; son chemin.
QString Controller::keepPortrait(const QString &source) const {
    QImageReader reader(source);
    // On lit les dimensions avant de décoder : une image de 20 000 pixels de côté
    // ne doit pas être dépliée en mémoire pour finir en vignette.
    require(reader.canRead(), "Image illisible.");
    const auto size = reader.size();
    require(size.isValid() && size.width() <= 8000 && size.height() <= 8000,
            "Image trop grande (8000 pixels de côté au maximum).");
    reader.setScaledSize(size.scaled(256, 256, Qt::KeepAspectRatio));
    const auto image = reader.read();
    require(!image.isNull(), "Image illisible.");
    const auto folder = dataPath_ + "/avatars";
    require(QDir().mkpath(folder), "Dossier des portraits impossible à créer.");
    // Un nom neuf à chaque fois : QML garde l'ancienne image en cache tant que
    // l'adresse ne change pas, et le portrait ne se serait pas rafraîchi.
    const auto destination =
        folder + "/" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
    require(image.save(destination, "PNG"), "Enregistrement du portrait impossible.");
    return destination;
}

void Controller::setProfilePhoto(int index, const QString &url) {
    try {
        auto list = settings_.value("profiles").toList();
        require(index >= 0 && index < list.size(), "Profil introuvable.");
        auto profile = list[index].toMap();
        const auto previous = profile["photo"].toString();
        if (url.trimmed().isEmpty()) {
            profile.remove("photo");
        } else {
            profile["photo"] = keepPortrait(localPath(url));
        }
        // L'ancienne copie ne sert plus personne : la garder ferait grossir le dossier
        // de données à chaque changement de portrait.
        if (!previous.isEmpty() && previous.startsWith(dataPath_ + "/avatars/"))
            QFile::remove(previous);
        list[index] = profile;
        settings_.setValue("profiles", list);
        emit profilesChanged();
        emit message(url.trimmed().isEmpty() ? tr("Portrait retiré.") : tr("Portrait enregistré."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::setFideDetails(int index, const QString &fideId, const QString &fideName, int standard,
                                int rapid, int blitz, const QString &title, const QString &federation) {
    try {
        auto list = settings_.value("profiles").toList();
        require(index >= 0 && index < list.size(), "Profil introuvable.");
        const auto id = fideId.trimmed();
        // Un identifiant FIDE est un nombre ; on le refuse plutôt que d'enregistrer une
        // saisie qui ne désignera jamais personne.
        require(id.isEmpty() || (id.size() <= 12 &&
                                 std::all_of(id.cbegin(), id.cend(), [](QChar c) { return c.isDigit(); })),
                "L’identifiant FIDE ne contient que des chiffres.");
        auto rating = [](int value) {
            // 0 se lit « pas de classement dans cette cadence », ce qui est courant.
            return value <= 0 ? QVariant() : QVariant(std::clamp(value, 1000, 3000));
        };
        auto profile = list[index].toMap();
        profile["fideId"] = id;
        profile["fideName"] = fideName.simplified().left(100);
        // Saisissables à la main : télécharger la liste mensuelle pour le seul titre
        // coûterait des dizaines de mégaoctets. Une lecture de la liste les écrasera.
        profile["fideTitle"] = title.simplified().left(6).toUpper();
        profile["fideCountry"] = federation.simplified().left(3).toUpper();
        profile["fideStandard"] = rating(standard);
        profile["fideRapid"] = rating(rapid);
        profile["fideBlitz"] = rating(blitz);
        // Un chiffre saisi à la main est tenu pour voulu : il perd la marque de doute
        // qu'un téléchargement précédent aurait pu lui laisser.
        for (const auto &key : QStringList{"fideStandardStale", "fideRapidStale", "fideBlitzStale"})
            profile[key] = false;
        profile["fideUpdated"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        list[index] = profile;
        settings_.setValue("profiles", list);
        emit profilesChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::fetchFideRatings(int index, const QStringList &speeds) {
    try {
        auto list = settings_.value("profiles").toList();
        require(index >= 0 && index < list.size(), "Profil introuvable.");
        const auto id = list[index].toMap()["fideId"].toString();
        require(t64::FideList::validId(id), "Renseignez d’abord l’identifiant FIDE de ce profil.");
        require(!fide_ || !fide_->busy(), "Un téléchargement FIDE est déjà en cours.");
        if (!fide_) {
            fide_ = new t64::FideSync(this);
            connect(fide_, &t64::FideSync::progress, this,
                    [this](const QString &speed, int position, int count, qint64 received, qint64 total) {
                        fideSync_ = {{"busy", true},       {"speed", speed},       {"index", position},
                                     {"count", count},     {"received", received}, {"total", total},
                                     {"status", QString()}};
                        emit fideSyncChanged();
                    });
            connect(fide_, &t64::FideSync::failed, this, [this](const QString &text) {
                fideSync_ = {{"busy", false}, {"status", text}};
                emit fideSyncChanged();
                emit message(text, true);
            });
            connect(fide_, &t64::FideSync::finished, this, [this](const QVariantMap &player) {
                fideSync_ = {{"busy", false}, {"status", QString()}};
                emit fideSyncChanged();
                applyFideRatings(fideProfile_, fideSpeeds_, player);
            });
        }
        fideProfile_ = index;
        // Retenu pour distinguer, au retour, une cadence cherchée sans succès — donc
        // douteuse — d'une cadence simplement pas demandée, qui reste intacte.
        fideSpeeds_ = speeds;
        // Le dossier de données accueille les listes le temps de les lire ; elles sont
        // effacées aussitôt, car une liste complète ne sert à rien hors de cette lecture.
        QDir().mkpath(dataPath_ + "/downloads");
        fideSync_ = {{"busy", true}, {"status", QString()}};
        emit fideSyncChanged();
        fide_->fetch(id, speeds, dataPath_ + "/downloads");
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::cancelFideRatings() {
    if (fide_)
        fide_->cancel();
}

void Controller::applyFideRatings(int index, const QStringList &requested, const QVariantMap &player) {
    try {
        auto list = settings_.value("profiles").toList();
        require(index >= 0 && index < list.size(), "Profil introuvable.");
        if (!player["found"].toBool()) {
            emit message(tr("Ce numéro FIDE ne figure dans aucune des listes téléchargées."), true);
            return;
        }
        auto profile = list[index].toMap();
        // Le nom publié par la fédération remplace une saisie approximative, mais on ne
        // vide pas un champ que la liste ne fournit pas.
        for (const auto &key : QStringList{"name", "country", "title"})
            if (!player[key].toString().isEmpty())
                profile["fide" + key.mid(0, 1).toUpper() + key.mid(1)] = player[key];
        for (const auto &speed : QStringList{"standard", "rapid", "blitz"}) {
            const auto key = "fide" + speed.mid(0, 1).toUpper() + speed.mid(1);
            if (player.contains(speed)) {
                profile[key] = player[speed];
                profile[key + "Stale"] = false;
                continue;
            }
            // Cadence cherchée sans y trouver le joueur : le chiffre connu est conservé
            // mais marqué douteux, car il n'est plus confirmé par la liste du mois. Une
            // cadence qui n'a pas été demandée, elle, n'apprend rien et reste intacte.
            if (requested.contains(speed) && profile.value(key).isValid())
                profile[key + "Stale"] = true;
        }
        profile["fideUpdated"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        list[index] = profile;
        settings_.setValue("profiles", list);
        emit profilesChanged();
        emit message(tr("Classements FIDE à jour pour %1.").arg(profile["name"].toString()));
    } catch (const std::exception &e) {
        fail(e);
    }
}

QStringList Controller::profileAccountNames(int profileIndex) const {
    const auto all = profiles();
    if (profileIndex < 0 || profileIndex >= all.size())
        return {};
    // Les parties sont rangées sous le nom du joueur : un profil réunit les pseudos de ses
    // comptes en ligne, son nom FIDE et les graphies de ses parties à la pendule (TWIC,
    // Lumbra, PGN de club…) qu'on lui a ajoutées.
    const auto profile = all[profileIndex].toMap();
    QStringList names;
    for (const auto &value : profile["accounts"].toList())
        names << value.toMap()["user"].toString();
    names << profile["fideName"].toString().simplified() << profile["aliases"].toStringList();
    names.removeAll(QString());
    names.removeDuplicates();
    return names;
}
QStringList Controller::profileNames(int profileIndex) const {
    auto names = profileAccountNames(profileIndex);
    const auto own = profiles().value(profileIndex).toMap()["name"].toString().trimmed();
    if (!own.isEmpty() && !names.contains(own, Qt::CaseInsensitive))
        names << own;
    return names;
}
void Controller::setProfileAliases(int index, const QStringList &aliases) {
    auto list = settings_.value("profiles").toList();
    if (index < 0 || index >= list.size())
        return;
    QStringList clean;
    for (const auto &alias : aliases)
        if (const auto name = alias.simplified().left(100);
            !name.isEmpty() && !clean.contains(name, Qt::CaseInsensitive) && clean.size() < 20)
            clean << name;
    auto profile = list[index].toMap();
    profile["aliases"] = clean;
    list[index] = profile;
    settings_.setValue("profiles", list);
    emit profilesChanged();
    emit libraryChanged();
}
QString Controller::profileOtbName(int profileIndex) const {
    const auto profile = profiles().value(profileIndex).toMap();
    const auto fide = profile["fideName"].toString().simplified();
    return fide.isEmpty() ? profile["name"].toString().simplified() : fide;
}
std::pair<QVariantMap, QStringList> Controller::otbTarget(int profileIndex) const {
    // La base OTB d'un profil, ou celle de l'adversaire en préparation, et les noms sous
    // lesquels ses parties comptent. En cas d'échec : une base vide et le message.
    if (profileIndex >= 0) {
        const auto profile = profiles().value(profileIndex).toMap();
        if (profile.isEmpty())
            return {{}, {tr("Profil introuvable.")}};
        const auto name = profile["name"].toString();
        return {{{"id", "otb:" + name.toLower()}, {"title", tr("Parties OTB — %1").arg(name)},
                 {"license", tr("Parties personnelles")}},
                QStringList{profileOtbName(profileIndex), name} + profileAccountNames(profileIndex)};
    }
    const auto name = opponent_["name"].toString();
    if (name.isEmpty())
        return {{}, {tr("Aucun adversaire en préparation.")}};
    return {{{"id", "otb:prep:" + name.toLower()}, {"title", tr("Parties OTB — %1").arg(name)},
             {"license", tr("Parties saisies à la main")}},
            QStringList{name} + opponent_["names"].toStringList()};
}
void Controller::importOtbFile(int profileIndex, const QString &url) {
    const auto [source, owners] = otbTarget(profileIndex);
    if (source.isEmpty()) {
        emit message(owners.value(0), true);
        return;
    }
    importSourceFile(url, source);
}
QString Controller::addOtbGame(int profileIndex, const QVariantMap &info) {
    auto text = [&](const char *key) { return info.value(key).toString().simplified().left(200); };
    const auto white = text("white"), black = text("black");
    if (white.isEmpty() || black.isEmpty())
        return tr("Indiquez les deux joueurs.");
    const auto [source, owners] = otbTarget(profileIndex);
    if (source.isEmpty())
        return owners.value(0);
    // La partie doit être la sienne : sinon elle ne compterait nulle part.
    if (!owners.contains(white, Qt::CaseInsensitive) && !owners.contains(black, Qt::CaseInsensitive))
        return tr("L’un des deux joueurs doit être %1 (ou un nom ajouté au profil).").arg(owners.value(0));
    t64::Game game;
    if (info.value("fromBoard").toBool()) {
        game = t64::Game(game_.nodes[0].fen, game_.chess960);
        // Les coups de l'échiquier, ligne principale seulement.
        int cursor = 0;
        try {
            for (const int node : game_.mainline())
                if (node > 0)
                    cursor = game.play(cursor, game_.nodes[size_t(node)].uci);
        } catch (const std::exception &e) {
            return QString::fromUtf8(e.what());
        }
    } else {
        std::string error;
        game = t64::gameFromMoves(info.value("moves").toString().toStdString(), error);
        if (error == "-")
            return tr("Aucun coup saisi.");
        if (!error.empty())
            return tr("Coup refusé : %1. Vérifiez la feuille à cet endroit.").arg(QString::fromStdString(error));
    }
    if (game.nodes.size() < 2)
        return tr("Aucun coup saisi.");
    const QString result = QStringList{"1-0", "0-1", "1/2-1/2"}.contains(text("result")) ? text("result") : "*";
    auto date = text("date");
    date.replace('-', '.').replace('/', '.');
    // « 14.03.2026 », comme on l'écrit en France, devient « 2026.03.14 ».
    if (const auto parts = date.split('.'); parts.size() == 3 && parts[2].size() == 4)
        date = parts[2] + '.' + parts[1].rightJustified(2, '0') + '.' + parts[0].rightJustified(2, '0');
    // Une date illisible (« mars 2026 ») ne part pas telle quelle dans le PGN.
    static const QRegularExpression pgnDate(R"(^\d{4}\.(\d{2}|\?\?)\.(\d{2}|\?\?)$)");
    if (!pgnDate.match(date).hasMatch())
        date.clear();
    const std::map<std::string, QString> tags{{"Event", text("event").isEmpty() ? tr("Partie OTB") : text("event")},
                                              {"Site", text("site").isEmpty() ? "OTB" : text("site")},
                                              {"Date", date.isEmpty() ? "????.??.??" : date},
                                              {"Round", text("round").isEmpty() ? "?" : text("round")},
                                              {"White", white},
                                              {"Black", black},
                                              {"Result", result},
                                              {"WhiteElo", text("whiteElo")},
                                              {"BlackElo", text("blackElo")},
                                              {"TimeControl", text("timeControl")}};
    for (const auto &[key, value] : tags)
        if (!value.isEmpty())
            game.tags[key] = value.toStdString();
    try {
        const auto id = db_->addGameToSource(source, game);
        if (id <= 0)
            return tr("Partie non enregistrée.");
        refreshLibrary();
        if (profileIndex < 0)
            finishOpponent(opponent_["name"].toString(), opponent_["names"].toStringList(), opponent_["source"].toLongLong());
        emit message(tr("Partie enregistrée : %1 – %2.").arg(white, black));
        return {};
    } catch (const std::exception &e) {
        return QString::fromUtf8(e.what());
    }
}
QVariantList Controller::profileNameSuggestions(int index) const {
    // Les graphies de la bibliothèque qui ressemblent au nom du profil ou à son nom FIDE
    // (« Feuvrier, S. », « Simhon Feuvrier »…), pas encore réunies dans le profil.
    const auto profile = profiles().value(index).toMap();
    const auto taken = profileAccountNames(index);
    QStringList seen;
    QVariantList out;
    try {
        QStringList bases{profile["fideName"].toString().simplified(), profile["name"].toString().simplified()};
        bases.removeAll(QString());
        bases.removeDuplicates();
        for (const auto &base : std::as_const(bases))
            for (const auto &name : db_->playerSpellings(base))
                if (!taken.contains(name, Qt::CaseInsensitive) && !seen.contains(name, Qt::CaseInsensitive)) {
                    seen << name;
                    out << QVariantMap{{"name", name}, {"games", db_->playerGameCount(name)}};
                }
    } catch (const std::exception &e) {
        qWarning("profileNameSuggestions : %s", e.what());
    }
    return out.mid(0, 12);
}
void Controller::readSheet(int sheet, std::function<QVariantMap(t64::Database &)> read, std::function<void(QVariantMap)> deliver) {
    auto &line = sheets_[size_t(sheet)];
    if (line.running) { // une lecture à la fois par fiche ; la dernière demandée suit
        line.next = [this, sheet, read = std::move(read), deliver = std::move(deliver)] { readSheet(sheet, read, deliver); };
        return;
    }
    line.running = true;
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher, sheet, deliver = std::move(deliver)] {
        watcher->deleteLater();
        auto &done = sheets_[size_t(sheet)];
        done.running = false;
        deliver(watcher->result());
        if (const auto next = std::exchange(done.next, nullptr))
            next();
    });
    watcher->setFuture(QtConcurrent::run([path = db_->path(), read = std::move(read)]() -> QVariantMap {
        try {
            t64::Database db(path, t64::Database::readOnceKib);
            return read(db);
        } catch (const std::exception &e) {
            qWarning("readSheet : %s", e.what());
            return {{"ready", false}, {"reason", QString::fromUtf8(e.what())}};
        }
    }));
}
namespace {
QVariantMap readFideRecord(const QString &path) {
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly) || file.size() > 32 * 1024 * 1024)
        return {};
    return QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
}
std::vector<t64::LogGame> ratedGames(const t64::Database &db, const QStringList &names, const QVariantMap &record) {
    QVariantList events;
    const auto sheets = record["events"].toMap();
    for (const auto &sheet : sheets)
        events += sheet.toList();
    return t64::withOfficialGames(db.boardGames(names), events);
}
} // namespace
QString Controller::fideRecordPath(int profileIndex) const {
    const auto id = profiles().value(profileIndex).toMap()["fideId"].toString();
    return t64::FideList::validId(id) ? dataPath_ + "/fide/" + id + ".json" : QString();
}
void Controller::fetchFideRecord(int profileIndex) {
    try {
        const auto path = fideRecordPath(profileIndex);
        require(!path.isEmpty(), "Renseignez d’abord l’identifiant FIDE de ce profil.");
        if (fideRecord_ && fideRecord_->busy())
            return;
        if (!fideRecord_)
            fideRecord_ = new t64::FideRecord(this);
        fideRecord_->disconnect(this);
        const auto state = [this, profileIndex](bool busy, int done, int count) {
            fideRecordState_ = {{"busy", busy}, {"profile", profileIndex}, {"done", done}, {"count", count}};
            emit fideRecordChanged();
        };
        connect(fideRecord_, &t64::FideRecord::progress, this, [state](int done, int count) { state(true, done, count); });
        connect(fideRecord_, &t64::FideRecord::failed, this, [this, state](const QString &text) {
            state(false, 0, 0);
            if (!text.isEmpty())
                emit message(text, true);
        });
        connect(fideRecord_, &t64::FideRecord::finished, this, [this, state, path](const QVariantMap &record, int missed) {
            QDir().mkpath(QFileInfo(path).path());
            QSaveFile file(path);
            const auto bytes = QJsonDocument(QJsonObject::fromVariantMap(record)).toJson(QJsonDocument::Compact);
            const bool saved = file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
            state(false, 0, 0);
            if (!saved)
                emit message(file.errorString(), true);
            else if (missed && !fideRecordStopped_)
                emit message(tr("Fiches FIDE sans réponse : %1. Relancez pour compléter.").arg(missed), true);
            else if (record["events"].toMap().isEmpty() && !missed)
                emit message(tr("La FIDE ne donne aucune partie classée pour ce joueur."));
        });
        fideRecordStopped_ = false;
        fideRecord_->fetch(QFileInfo(path).baseName(), readFideRecord(path), QDate::currentDate());
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::cancelFideRecord() {
    fideRecordStopped_ = true;
    if (fideRecord_)
        fideRecord_->cancel();
}
void Controller::requestTournaments(int profileIndex) {
    readSheet(0, [names = profileNames(profileIndex), record = fideRecordPath(profileIndex)](t64::Database &db) {
        return QVariantMap{{"events", t64::tournamentLog(ratedGames(db, names, readFideRecord(record)))}};
    }, [this, profileIndex](const QVariantMap &log) { emit tournamentsReady(profileIndex, log["events"].toList()); });
}
void Controller::requestPerformances(int profileIndex, int speed) {
    readSheet(1, [names = profileNames(profileIndex), record = fideRecordPath(profileIndex), speed](t64::Database &db) {
        const auto known = readFideRecord(record);
        auto report = t64::performanceReport(ratedGames(db, names, known), QDate::currentDate().toString("yyyy.MM.dd"), speed);
        report["updated"] = known["updated"];
        return report;
    }, [this, profileIndex](const QVariantMap &report) { emit performancesReady(profileIndex, report); });
}
void Controller::requestYearReview(int profileIndex, int year) {
    readSheet(2, [names = profileNames(profileIndex), year](t64::Database &db) { return db.yearReview(names, year); },
              [this, profileIndex, year](QVariantMap review) {
        for (const auto *key : {"whiteOpening", "blackOpening"}) {
            auto opening = review[key].toMap();
            opening["name"] = t64::openingName(ecoName(opening["eco"].toString()), translator_->language());
            review[key] = opening;
        }
        emit yearReviewReady(profileIndex, year, review);
    });
}
QVariantMap Controller::ratingForecast(const QVariantMap &player, const QVariantList &rows) const {
    const int elo = player["elo"].toInt();
    std::vector<t64::RatedGame> games;
    int finished = 0;
    double change = 0, expected = 0, score = 0;
    for (const auto &value : rows) {
        const auto row = value.toMap();
        t64::RatedGame game{row["elo"].toInt(), row.value("score", -1).toDouble(),
                            row["title"].toString().toUpper().toStdString(),
                            row["federation"].toString().toUpper().toStdString()};
        if (elo > 0 && game.opponent > 0) {
            const double hope = t64::expectedScore(elo, game.opponent);
            expected += hope;
            if (game.score >= 0)
                ++finished, score += game.score, change += game.score - hope;
        }
        games.push_back(std::move(game));
    }
    const int k = player["k"].toInt() > 0
                      ? player["k"].toInt()
                      : t64::developmentCoefficient(elo, player["newcomer"].toBool(), player["junior"].toBool(),
                                                    player["reached2400"].toBool(), finished);
    const auto performance = t64::performance(games);
    QVariantList norms;
    for (const auto &norm : t64::normChecks(games, player["federation"].toString().toUpper().toStdString()))
        norms << QVariantMap{{"title", QString::fromStdString(norm.title)},
                             {"performance", norm.performance},
                             {"average", norm.average},
                             {"needed", norm.needed},
                             {"achieved", norm.achieved},
                             {"games", norm.enoughGames},
                             {"titled", norm.titled},
                             {"masters", norm.enoughMasters},
                             {"countries", norm.enoughCountries},
                             {"strong", norm.strongOpponents}};
    return {{"k", k},
            {"finished", finished},
            {"score", score},
            {"expected", expected},
            {"change", std::round(k * change * 10) / 10},
            {"rating", elo > 0 ? int(std::lround(elo + k * change)) : 0},
            {"initial", elo > 0 ? 0 : t64::initialRating(games)},
            {"performance", performance.rating},
            {"low", performance.low},
            {"high", performance.high},
            {"average", performance.average},
            {"norms", norms}};
}
namespace {
QVariantMap measureStats(const QString &path, const QStringList &names, const t64::StatsFilter &filter) {
    try {
        t64::Database db(path, t64::Database::readOnceKib);
        auto stats = db.personalStats(names, QDate::currentDate(), filter);
        // La pendule, lue dans les [%clk] : temps par phase, zeitnot, parties perdues au temps.
        // Elle se compte sur toutes les parties : un filtre la rendrait trompeuse.
        if (filter.empty())
            stats["clock"] = db.clockReport(names);
        stats["ready"] = true;
        return stats;
    } catch (const std::exception &e) {
        return {{"ready", false}, {"error", QString::fromUtf8(e.what())}};
    }
}
} // namespace

void Controller::requestStats(int profileIndex, const QVariantMap &filter) {
    const auto all = profiles();
    if (profileIndex < 0 || profileIndex >= all.size()) {
        emit statsReady(profileIndex, {{"ready", false}});
        return;
    }
    if (statsWorker_.isRunning()) { // un seul calcul à la fois ; le dernier demandé suit
        statsNext_ = {profileIndex, filter};
        return;
    }
    const auto profile = all[profileIndex].toMap();
    const auto known = profileNames(profileIndex);
    const auto account = filter["account"].toString();
    const auto names = known.contains(account, Qt::CaseInsensitive) ? QStringList{account} : known;
    const t64::StatsFilter kept{filter["days"].toInt(), filter["side"].toInt(), filter["cadence"].toString(),
                                filter["ending"].toString(), filter["strength"].toString()};
    disconnect(&statsWorker_, nullptr, this, nullptr);
    connect(&statsWorker_, &QFutureWatcher<QVariantMap>::finished, this, [this, profileIndex, profile, known] {
        // Un filtre changé entre-temps : cette réponse ne vaut plus rien.
        if (const auto next = std::exchange(statsNext_, std::nullopt)) {
            requestStats(next->first, next->second);
            return;
        }
        auto stats = statsWorker_.result();
        stats["accounts"] = known;
        // Le nom de chaque ouverture, pas seulement son code ECO.
        for (const auto *list : {"openings", "leaks"}) {
            QVariantList rows;
            for (const auto &item : stats[list].toList()) {
                auto row = item.toMap();
                row["name"] = t64::openingName(ecoName(row["eco"].toString()), translator_->language());
                rows << row;
            }
            stats[list] = rows;
        }
        stats["name"] = profile["name"].toString().trimmed();
        QVariantMap fide;
        for (const auto &speed : QStringList{"Standard", "Rapid", "Blitz"})
            if (profile.contains("fide" + speed))
                fide[speed.toLower()] = profile["fide" + speed];
        stats["fide"] = fide;
        emit statsReady(profileIndex, stats);
    });
    statsWorker_.setFuture(QtConcurrent::run(measureStats, db_->path(), names, kept));
}

namespace {
// Le style mesuré sur sept cents parties relues : calculé hors du fil de l'interface.
QVariantMap measureStyle(const QString &path, const QStringList &names) {
    try {
        const t64::Database db(path, t64::Database::readOnceKib);
        t64::StyleCounts mine, others;
        for (const auto &[pgn, white] : db.playerPgns(names, 300))
            for (const auto &game : t64::parsePgn(pgn.toStdString(), 1))
                mine.add(game, white);
        if (mine.games < 5)
            return {{"ready", false}, {"games", mine.games}};
        // La référence : les deux couleurs de chaque partie de l'échantillon.
        for (const auto &pgn : db.samplePgns(400))
            for (const auto &game : t64::parsePgn(pgn.toStdString(), 1)) {
                others.add(game, true);
                others.add(game, false);
            }
        const auto metric = [](const char *key, double value, double reference) {
            return QVariantMap{{"key", key}, {"value", qRound(value * 10) / 10.}, {"reference", qRound(reference * 10) / 10.}};
        };
        const QVariantList metrics{
            metric("checks", mine.perMove(mine.checks), others.perMove(others.checks)),
            metric("captures", mine.perMove(mine.captures), others.perMove(others.captures)),
            metric("pawnPushes", double(mine.pawnPushes) / mine.games, others.games ? double(others.pawnPushes) / others.games : 0),
            metric("shortCastle", mine.rate(mine.shortCastle), others.rate(others.shortCastle)),
            metric("longCastle", mine.rate(mine.longCastle), others.rate(others.longCastle)),
            metric("oppositeCastle", mine.rate(mine.oppositeCastle), others.rate(others.oppositeCastle)),
            metric("queensOff", mine.rate(mine.queensOff), others.rate(others.queensOff)),
            metric("endgames", mine.rate(mine.endgames), others.rate(others.endgames)),
            metric("length", mine.plies / 2.0 / mine.games, others.games ? others.plies / 2.0 / others.games : 0),
            metric("decisive", mine.rate(mine.decisive), others.rate(others.decisive))};
        // Un trait n'est retenu que s'il s'écarte nettement de la référence.
        QStringList traits;
        const auto above = [&](int i, double factor) {
            const auto m = metrics[i].toMap();
            return m["reference"].toDouble() > 0 && m["value"].toDouble() > m["reference"].toDouble() * factor;
        };
        const auto below = [&](int i, double factor) {
            const auto m = metrics[i].toMap();
            return m["value"].toDouble() < m["reference"].toDouble() * factor;
        };
        if (above(0, 1.2) || above(2, 1.3) || above(5, 1.4))
            traits << "attacker";
        if (below(0, 0.8) && below(1, 0.9))
            traits << "positional";
        if (above(6, 1.3))
            traits << "queenTrader";
        if (above(7, 1.2))
            traits << "endgame";
        if (above(8, 1.15))
            traits << "patient";
        if (above(9, 1.1))
            traits << "fighter";
        else if (below(9, 0.85))
            traits << "solid";
        if (above(4, 1.5))
            traits << "longCastler";
        return {{"ready", true}, {"games", mine.games}, {"referenceGames", others.games / 2},
                {"winRate", qRound(mine.rate(mine.wins))}, {"metrics", metrics}, {"traits", traits}};
    } catch (const std::exception &e) {
        return {{"ready", false}, {"error", QString::fromUtf8(e.what())}};
    }
}
} // namespace

void Controller::requestStyle(int profileIndex) {
    const auto all = profiles();
    if (profileIndex < 0 || profileIndex >= all.size()) {
        emit styleReady(profileIndex, {{"ready", false}});
        return;
    }
    if (styleWorker_.isRunning()) { // un seul calcul à la fois ; le dernier demandé suit
        styleNext_ = profileIndex;
        return;
    }
    const auto names = profileNames(profileIndex);
    styleNext_ = -1;
    disconnect(&styleWorker_, nullptr, this, nullptr);
    connect(&styleWorker_, &QFutureWatcher<QVariantMap>::finished, this, [this, profileIndex] {
        emit styleReady(profileIndex, styleWorker_.result());
        if (const int next = std::exchange(styleNext_, -1); next >= 0)
            requestStyle(next);
    });
    styleWorker_.setFuture(QtConcurrent::run(measureStyle, db_->path(), names));
}

namespace {
// Chaque domaine comparé aux adversaires des mêmes parties, du plus fort au plus faible.
void rankSkills(QVariantMap &skills) {
    const auto rivals = skills["opponents"].toMap();
    QVariantList ranked;
    for (const auto *key : {"tactics", "strategy", "conversion", "defense", "endgame", "openingExit"}) {
        const auto mine = skills[key], theirs = rivals[key];
        if (mine.isValid() && theirs.isValid())
            ranked << QVariantMap{{"key", key}, {"gap", qRound(10 * (mine.toDouble() - theirs.toDouble())) / 10.}};
    }
    std::ranges::sort(ranked, std::greater{}, [](const QVariant &row) { return row.toMap()["gap"].toDouble(); });
    if (ranked.size() >= 2) {
        skills["strongest"] = ranked.first().toMap()["key"];
        skills["weakest"] = ranked.last().toMap()["key"];
    }
    skills["ranked"] = ranked;
}
} // namespace

QString Controller::weakestSkill() const {
    try {
        const auto names = profileNames(0);
        if (names.isEmpty())
            return {};
        auto skills = db_->skillProfile(names);
        rankSkills(skills);
        const auto last = skills["ranked"].toList().value(skills["ranked"].toList().size() - 1).toMap();
        return last["gap"].toDouble() < 0 ? last["key"].toString() : QString();
    } catch (const std::exception &e) {
        qWarning("weakestSkill : %s", e.what());
        return {};
    }
}

namespace {
QVariantMap skillSheet(const t64::Database &db, const QStringList &names, const QString &name) {
    const auto summary = db.reviewSummary(names);
    if (summary["games"].toInt() == 0)
        return {{"ready", false}, {"reason", "noReview"}, {"name", name}, {"accounts", names}};
    auto history = db.reviewHistory(names, 13);
    // Comparaison à soi-même : le mois le plus récent contre la moyenne, pondérée par
    // les coups, des mois antérieurs. Sans passé, il n'y a rien à comparer, et un
    // écart inventé vaudrait moins que pas d'écart du tout.
    QVariant trend;
    if (history.size() >= 2) {
        const auto latest = history.first().toMap();
        double weighted = 0;
        qint64 moves = 0;
        for (int i = 1; i < history.size(); ++i) {
            const auto row = history[i].toMap();
            if (row["accuracy"].isValid()) {
                weighted += row["accuracy"].toDouble() * row["moves"].toDouble();
                moves += row["moves"].toLongLong();
            }
        }
        if (moves > 0 && latest["accuracy"].isValid())
            trend = qRound(10 * (latest["accuracy"].toDouble() - weighted / double(moves))) / 10.;
    }
    auto result = summary;
    result["ready"] = true;
    // Le bilan ne porte que sur les parties passées par le moteur : dire sur combien
    // en tout, pour qu'un compte de 670 parties ne semble pas réduit à 19.
    result["profileGames"] = db.gamesCountFor(names);
    result["name"] = name;
    result["accounts"] = names;
    result["history"] = history;
    result["trend"] = trend;
    // Les fautes se lisent par cent coups : un total brut ne dit rien tant qu'on ne
    // sait pas sur combien de coups il porte.
    const auto moves = summary["moves"].toLongLong();
    auto rate = [moves](qint64 count) {
        return moves > 0 ? QVariant(qRound(1000.0 * double(count) / double(moves)) / 10.) : QVariant();
    };
    result["blunderRate"] = rate(summary["blunders"].toLongLong());
    result["mistakeRate"] = rate(summary["mistakes"].toLongLong());
    result["inaccuracyRate"] = rate(summary["inaccuracies"].toLongLong());
    // L'« Elo des gaffes » : la précision du joueur ramenée à l'Elo qu'ont, dans la
    // bibliothèque, les joueurs aussi précis. Sans étalonnage possible, rien.
    const auto fit = t64::fitStrength(db.accuracyEloSamples());
    QVariantMap strength{{"samples", fit.samples}};
    if (fit.ok && summary["all"].isValid()) {
        strength["elo"] = t64::estimateElo(fit, summary["all"].toDouble());
        strength["spread"] = int(std::lround(fit.spread / 10)) * 10;
    }
    result["strength"] = strength;
    // La tactique ne vient pas des parties mais des exercices résolus : c'est la
    // seule mesure directe d'une compétence, les parties n'en donnant que le reflet.
    result["tactics"] = db.puzzleStats();
    // Ce qui a décidé les défaites, à la manière de BlunderFind.
    result["findings"] = db.lossFindings(names);
    // Où tombent ses fautes, ses pièces perdues et ses mats, case par case.
    result["heatmaps"] = db.squareHeatmaps(names);
    // Domaines de jeu : le point fort et le point faible sont ceux qui s'écartent le plus
    // des adversaires des mêmes parties.
    auto skills = db.skillProfile(names);
    rankSkills(skills);
    result["skills"] = skills;
    return result;
}
} // namespace
void Controller::requestSkills(int profileIndex) {
    const auto all = profiles();
    // Un code plutôt qu'une phrase : ces trois cas se produisent sur une
    // installation neuve, et l'interface doit pouvoir les dire dans sa langue.
    if (profileIndex < 0 || profileIndex >= all.size()) {
        emit skillsReady(profileIndex, {{"ready", false}, {"reason", "noProfile"}});
        return;
    }
    const auto name = all[profileIndex].toMap()["name"].toString();
    // Comme les statistiques : les comptes en ligne, plus le nom du profil, sous lequel
    // sont souvent rangées les parties jouées sur l'échiquier.
    const auto names = profileNames(profileIndex);
    if (names.isEmpty()) {
        emit skillsReady(profileIndex, {{"ready", false}, {"reason", "noAccount"}, {"name", name}});
        return;
    }
    readSheet(3, [names, name](t64::Database &db) { return skillSheet(db, names, name); },
              [this, profileIndex](const QVariantMap &report) { emit skillsReady(profileIndex, report); });
}

QVariantMap Controller::repertoireGap(qint64 repertoireId, int profileIndex) const {
    try {
        const auto all = profiles();
        if (profileIndex < 0 || profileIndex >= all.size())
            return {{"ready", false}, {"reason", "noProfile"}};
        const auto names = profileNames(profileIndex);
        if (names.isEmpty())
            return {{"ready", false}, {"reason", "noAccount"}};
        auto gap = db_->repertoireGap(repertoireId, names);
        gap["ready"] = true;
        return gap;
    } catch (const std::exception &e) {
        return {{"ready", false}, {"reason", QString::fromUtf8(e.what())}};
    }
}

// Le nom d'un code ECO : celui de la ligne la plus courte qui le porte dans les tables
// d'ouvertures, la plus générale (A40 : « Queen's Pawn Game »). Lu une fois.
QString Controller::ecoName(const QString &eco) {
    static const QHash<QString, QString> names = [] {
        QHash<QString, QString> found;
        QHash<QString, int> length;
        for (const auto *volume : {"a", "b", "c", "d", "e"}) {
            QFile file(":/assets/openings/" + QString(volume) + ".tsv");
            if (!file.open(QIODevice::ReadOnly))
                continue;
            while (!file.atEnd()) {
                const auto columns = QString::fromUtf8(file.readLine()).trimmed().split('\t');
                if (columns.size() < 3 || columns[0] == "eco")
                    continue;
                const int plies = int(columns[2].count(' '));
                if (!found.contains(columns[0]) || plies < length[columns[0]]) {
                    found[columns[0]] = columns[1];
                    length[columns[0]] = plies;
                }
            }
        }
        return found;
    }();
    return names.value(eco.left(3).toUpper());
}
