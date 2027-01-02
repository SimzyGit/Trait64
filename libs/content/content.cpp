// SPDX-License-Identifier: AGPL-3.0-or-later
#include "content.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QStorageInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSysInfo>
#include <QVersionNumber>
#include <QtConcurrent>
#ifdef __GLIBC__
#include <gnu/libc-version.h>
#endif

namespace t64 {
Content::Content(const QString &root, QObject *parent)
    : QObject(parent), root_(root), canceled_(std::make_shared<std::atomic_bool>(false)) {
    QDir().mkpath(root_);
    QFile file(":/assets/content/catalog.json");
    if (file.open(QIODevice::ReadOnly))
        entries_ = expand(QJsonDocument::fromJson(file.readAll()).array().toVariantList(),
                          QDate::currentDate());
    connect(&worker_, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        const auto result = worker_.result();
        catalog_.clear();
        file_.reset();
        temporary_.reset();
        busy_ = false;
        if (result.contains("error"))
            status_ = result["error"].toString();
        else {
            status_ = active_["kind"] == "engine"
                          ? "Moteur installé ; profil ajouté. Démarrez-le depuis les paramètres."
                          : "PGN reçu ; import dans la bibliothèque…";
            emit ready(result["path"].toString(), result);
        }
        active_.clear();
        emit catalogChanged();
        emit changed();
    });
}
Content::~Content() {
    canceled_->store(true);
    if (reply_) {
        disconnect(reply_, nullptr, this, nullptr);
        reply_->abort();
    }
    worker_.waitForFinished();
}
bool Content::allowedUrl(const QUrl &url, bool engine) {
    if (url.scheme() != "https" || !url.userInfo().isEmpty() || url.port(443) != 443 || url.hasFragment())
        return false;
    const auto host = url.host().toLower();
    if (engine)
        return host == "github.com" || host == "release-assets.githubusercontent.com" ||
               host == "objects.githubusercontent.com";
    // Lichess : les retransmissions officielles (une partie par ronde) pour les matchs
    // récents, que PGN Mentor n'a pas encore.
    // TWIC et la base élite de Lichess : les grandes bases OTB et en ligne en un clic.
    return host == "www.pgnmentor.com" || host == "pgnmentor.com" || host == "theweekinchess.com" ||
           host == "database.nikonoel.fr" ||
           (host == "database.lichess.org" && url.path() == "/lichess_db_puzzle.csv.zst") ||
           (host == "database.lichess.org" && !url.path().contains("..") &&
            url.path().startsWith("/broadcast/")) ||
           (host == "lichess.org" && !url.path().contains("..") && url.path().startsWith("/api/broadcast/"));
}
namespace {
// Un morceau d'une série : ce qui le nomme dans l'adresse, et sa date de parution.
struct Issue {
    QString name;
    QDate date;
    double age = 1; // 0 pour le premier morceau de la série, 1 pour le dernier
};
// « month » : 2026-11, paru au début du mois suivant. « week » : les numéros de TWIC, un
// chaque lundi, comptés depuis le n° 920 du 25 juin 2012.
QList<Issue> issues(const QVariantMap &series, const QDate &today) {
    QList<Issue> list;
    if (series["every"] == "month") {
        const auto last = series.contains("last")
                              ? QDate::fromString(series["last"].toString() + "-01", Qt::ISODate)
                              : today.addDays(-4).addMonths(-1);
        for (auto month = QDate::fromString(series["first"].toString() + "-01", Qt::ISODate);
             month.isValid() && month <= last; month = month.addMonths(1))
            list << Issue{month.toString("yyyy-MM"), month};
    } else if (series["every"] == "week") {
        const int first = series["first"].toInt();
        for (int number = first;; ++number) {
            const auto monday = QDate(2012, 6, 25).addDays(7 * (number - 920));
            if (monday.addDays(1) > today || number > first + 5000)
                break;
            list << Issue{QString::number(number), monday};
        }
    }
    for (qsizetype i = 0; i < list.size(); ++i)
        list[i].age = list.size() > 1 ? double(i) / double(list.size() - 1) : 1;
    return list;
}
// Les fichiers grossissent d'année en année : « bytes » et « games » donnent le premier et le
// dernier de la série, le reste s'estime entre les deux.
qint64 estimate(const QVariantList &ends, const QList<Issue> &chosen) {
    double sum = 0;
    for (const auto &issue : chosen)
        sum += ends.value(0).toDouble() * (1 - issue.age) + ends.value(1).toDouble() * issue.age;
    return qint64(sum);
}
// Le texte du catalogue et ses mots restent à côté du résultat : l'écran les traduit, puis les
// remplit à son tour.
QVariantMap spell(QVariantMap entry, const QVariantMap &words) {
    entry["texts"] = QVariantMap{{"title", entry["title"]}, {"description", entry["description"]}};
    entry["words"] = words;
    for (const auto *key : {"id", "title", "description"}) {
        auto text = entry[key].toString();
        for (auto word = words.begin(); word != words.end(); ++word)
            text.replace('{' + word.key() + '}', word.value().toString());
        entry[key] = text;
    }
    return entry;
}
QVariantMap fill(QVariantMap entry, const QVariantMap &series, const QList<Issue> &chosen,
                 const QString &year = {}) {
    QStringList urls;
    for (const auto &issue : chosen)
        urls << series["pattern"].toString().arg(issue.name);
    const auto games = estimate(series["games"].toList(), chosen);
    entry = spell(entry, {{"year", year},
                          {"first", chosen.first().name},
                          {"last", chosen.last().name},
                          {"games", QLocale().toString(games - games % 1000)}});
    entry["version"] = chosen.last().name;
    entry["url"] = urls.first();
    entry["urls"] = urls;
    entry["approxBytes"] = estimate(series["bytes"].toList(), chosen);
    entry.remove("series");
    return entry;
}
} // namespace
QVariantList Content::expand(const QVariantList &entries, const QDate &today) {
    QVariantList result;
    for (const auto &value : entries) {
        const auto entry = value.toMap();
        const auto series = entry["series"].toMap();
        if (series.isEmpty()) {
            result << spell(entry, entry["words"].toMap());
            continue;
        }
        const auto all = issues(series, today);
        if (all.isEmpty())
            continue;
        if (series.value("byYear").toBool()) {
            for (int year = all.last().date.year(); year >= all.first().date.year(); --year) {
                QList<Issue> chosen;
                for (const auto &issue : all)
                    if (issue.date.year() == year)
                        chosen << issue;
                if (!chosen.isEmpty())
                    result << fill(entry, series, chosen, QString::number(year));
            }
        } else
            result << fill(entry, series,
                           series.contains("latest")
                               ? all.last(std::min<qsizetype>(all.size(), series["latest"].toInt()))
                               : all);
    }
    return result;
}
bool Content::compatible(const QVariantMap &entry) {
    if (entry["kind"] != "engine")
        return true;
    if (QSysInfo::kernelType() != "linux" || QSysInfo::currentCpuArchitecture() != "x86_64")
        return false;
#ifdef __GLIBC__
    return QVersionNumber::compare(QVersionNumber::fromString(QString::fromLatin1(gnu_get_libc_version())),
                                   QVersionNumber::fromString(entry.value("minGlibc", "2.36").toString())) >=
           0;
#else
    return false;
#endif
}
QVariantMap Content::entry(const QString &id) const {
    for (const auto &item : entries_)
        if (item.toMap()["id"] == id)
            return item.toMap();
    return {};
}
QString Content::receiptPath(const QString &id) const {
    return root_ + '/' + id + ".json";
}
QString Content::importedVersion(const QString &id) const {
    QFile file(root_ + '/' + id + ".imported");
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.read(100)).trimmed() : QString();
}
void Content::markImported(const QString &id, const QString &version) {
    if (entry(id).isEmpty() || version.isEmpty())
        return;
    QSaveFile file(root_ + '/' + id + ".imported");
    if (file.open(QIODevice::WriteOnly) && file.write(version.toUtf8()) > 0 && file.commit()) {
        catalog_.clear();
        emit catalogChanged();
    }
}
QVariantMap Content::receipt(const QString &id) const {
    if (entry(id).isEmpty())
        return {};
    QFile file(receiptPath(id));
    if (!file.open(QIODevice::ReadOnly) || file.size() > 128 * 1024)
        return {};
    auto result = QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
    const auto folder = result["folder"].toString();
    if (!folder.startsWith(id + '-') || !QRegularExpression("^[A-Za-z0-9._-]+$").match(folder).hasMatch())
        return {};
    const auto directory = root_ + '/' + folder;
    const auto path = result["path"].toString();
    if (QFileInfo(directory).isSymLink() || QFileInfo(path).isSymLink() || !QFileInfo(path).isFile() ||
        QFileInfo(path).absolutePath() != QDir(directory).absolutePath())
        return {};
    return result;
}
// QML relit la propriété à chaque élément qu'il parcourt : sans cette copie, filtrer le
// catalogue rouvrait tous les reçus autant de fois qu'il a de lignes.
QVariantList Content::catalog() const {
    if (!catalog_.isEmpty())
        return catalog_;
    for (const auto &value : entries_) {
        auto row = value.toMap();
#ifdef Q_OS_ANDROID
        // Stockfish est livré dans l'application ; les autres moteurs du catalogue sont pour Linux.
        if (row["kind"] == "engine")
            continue;
#endif
        const auto installed = receipt(row["id"].toString());
        // Une base importée dont le PGN a été effacé garde sa version : elle peut se mettre à jour.
        if (row["kind"] == "database")
            row["importedVersion"] = importedVersion(row["id"].toString());
        row["installed"] = !installed.empty();
        row["installedVersion"] = installed["version"];
        row["path"] = installed["path"];
        row["downloadedBytes"] = installed.value("bytes", 0);
        row["compatible"] = compatible(row);
        // Un moteur se compare à son empreinte ; une base, à la date de sa collection : le
        // catalogue d'une nouvelle version la propose alors en « Mettre à jour ».
        row["update"] = !installed.empty() && (row["kind"] == "engine" ? row["sha256"] != installed["sha256"]
                                                                        : row["version"] != installed["version"]);
        catalog_ << row;
    }
    return catalog_;
}
void Content::fail(const QString &reason) {
    if (reply_) {
        auto old = reply_;
        reply_ = nullptr;
        disconnect(old, nullptr, this, nullptr);
        old->abort();
        old->deleteLater();
    }
    retry_.stop();
    file_.reset();
    temporary_.reset();
    pending_.clear();
    busy_ = false;
    active_.clear();
    status_ = reason;
    emit changed();
}
void Content::install(const QString &id, bool onlyMissing) {
    if (busy_)
        return;
    active_ = entry(id);
    if (active_.empty()) {
        fail("Contenu introuvable dans le catalogue.");
        return;
    }
    // Une base « externe » (Lumbra's GigaBase) se télécharge depuis son site, licence acceptée.
    if (active_["kind"] == "external") {
        active_.clear();
        fail("Cette base se télécharge depuis la page de son éditeur, puis s’importe telle quelle.");
        return;
    }
    if (!compatible(active_)) {
        fail("Ce téléchargement nécessite Linux x86_64 et glibc ≥ " + active_["minGlibc"].toString() + '.');
        return;
    }
    const auto existing = receipt(id);
    if (active_["kind"] == "engine" && !existing.empty() && existing["sha256"] == active_["sha256"]) {
        active_.clear();
        useInstalled(id);
        return;
    }
    if (const auto since = importedVersion(id); onlyMissing && !since.isEmpty()) {
        // Les adresses d'une série se suivent : la suite commence après la dernière importée.
        const auto urls = active_["urls"].toStringList();
        for (qsizetype i = 0; i + 1 < urls.size(); ++i)
            if (urls[i].contains(since)) {
                active_["urls"] = urls.mid(i + 1);
                active_["approxBytes"] = active_["approxBytes"].toLongLong() / urls.size() * (urls.size() - i - 1);
                break;
            }
    }
    canceled_->store(false);
    received_ = 0;
    total_ = active_.value("bytes", active_.value("approxBytes", 0)).toLongLong();
    redirects_ = tries_ = 0;
    partStart_ = lastReceived_ = 0;
    validator_.clear();
    // Mieux vaut le dire avant que d'échouer au bout d'une heure ; l'extraction double la place.
    if (const auto free = QStorageInfo(root_).bytesAvailable(); free > 0 && total_ > 0 && free < total_ * 2) {
        fail(QString("Place insuffisante : il faut environ %1 Mo libres.").arg(total_ * 2 / 1000000));
        return;
    }
    temporary_ = std::make_unique<QTemporaryDir>(root_ + "/.download-XXXXXX");
    if (!temporary_->isValid()) {
        fail("Impossible de préparer le téléchargement.");
        return;
    }
    file_ = std::make_unique<QFile>(temporary_->path() + "/payload");
    if (!file_->open(QIODevice::WriteOnly)) {
        fail(file_->errorString());
        return;
    }
    busy_ = true;
    status_ = "Téléchargement : " + active_["title"].toString();
    progressTimer_.start();
    emit changed();
    // « urls » : un contenu en plusieurs fichiers (une ronde de retransmission chacun),
    // reçus à la suite dans le même PGN.
    pending_ = active_["urls"].toStringList();
    if (pending_.isEmpty())
        pending_ << active_["url"].toString();
    origin_ = QUrl(pending_.takeFirst());
    request(origin_);
}
void Content::request(const QUrl &url) {
    if (!allowedUrl(url, active_["kind"] == "engine")) {
        fail("Adresse de téléchargement non autorisée.");
        return;
    }
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(30000);
    request.setRawHeader("User-Agent", "Trait64-content/1.0");
    request.setRawHeader("Accept-Encoding", "identity");
    const auto already = file_->size() - partStart_;
    if (already > 0) {
        request.setRawHeader("Range", "bytes=" + QByteArray::number(already) + '-');
        if (!validator_.isEmpty())
            request.setRawHeader("If-Range", validator_);
    }
    reply_ = network_->get(request);
    reply_->setReadBufferSize(256 * 1024);
    connect(reply_, &QNetworkReply::metaDataChanged, this, [this, already] {
        const int code = reply_ ? reply_->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() : 0;
        if (code == 200 && already > 0 && file_->size() > partStart_) {
            // Le serveur renvoie tout : la reprise n'est pas possible, ou le fichier a changé.
            received_ -= file_->size() - partStart_;
            file_->resize(partStart_);
            file_->seek(partStart_);
        } else if (code == 206 && !reply_->rawHeader("Content-Range").startsWith("bytes " + QByteArray::number(already) + '-'))
            fail("Taille reçue non conforme au catalogue.");
        if (reply_ && code == 200) {
            validator_ = reply_->rawHeader("ETag");
            if (validator_.isEmpty() || validator_.startsWith("W/"))
                validator_ = reply_->rawHeader("Last-Modified");
        }
    });
    auto receive = [this, already] {
        const int code = reply_ ? reply_->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() : 0;
        if (!file_ || (code != 200 && code != 206))
            return;
        const auto bytes = reply_->readAll();
        const auto length = reply_->header(QNetworkRequest::ContentLengthHeader).toLongLong();
        const auto declared = length > 0 && code == 206 ? length + already : length;
        const auto expected = active_.value("bytes", 0).toLongLong();
        // Une grande base en plusieurs archives peut atteindre 4 Gio au total ; les problèmes de Lichess, 1 Gio ; le reste, 256 Mio.
        const qint64 cap = (active_["urls"].toStringList().size() > 1 ? 4096LL
                            : active_["kind"] == "puzzles"            ? 1024LL
                                                                      : 256LL) * 1024 * 1024;
        if (declared > cap || (expected && declared > 0 && expected != declared) ||
            received_ + bytes.size() > (expected ? expected : cap)) {
            fail("Taille reçue non conforme au catalogue.");
            return;
        }
        if (file_->write(bytes) != bytes.size()) {
            fail(file_->errorString());
            return;
        }
        received_ += bytes.size();
        // Plusieurs archives : la taille approximative du catalogue sert de total.
        total_ = expected ? expected : active_.value("approxBytes", declared).toLongLong();
        if (progressTimer_.elapsed() >= 100) {
            progressTimer_.restart();
            emit changed();
        }
    };
    connect(reply_, &QNetworkReply::readyRead, this, receive);
    connect(reply_, &QNetworkReply::finished, this, [this, receive] {
        if (!reply_)
            return;
        const auto redirect = reply_->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
        if (!redirect.isEmpty()) {
            const auto target = reply_->url().resolved(redirect);
            reply_->deleteLater();
            reply_ = nullptr;
            if (++redirects_ > 5) {
                fail("Trop de redirections.");
                return;
            }
            this->request(target);
            return;
        }
        const int code = reply_->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply_->error() != QNetworkReply::NoError || (code != 200 && code != 206)) {
            // Le réseau a lâché en route (tunnel, veille du téléphone) : on garde ce qui est reçu.
            const bool dropped = reply_->error() != QNetworkReply::NoError && reply_->error() < 100;
            if (dropped)
                receive();
            if (!reply_ || (dropped && retryLater(origin_)))
                return;
            fail("Téléchargement impossible : " + reply_->errorString());
            return;
        }
        receive();
        if (!reply_)
            return;
        reply_->deleteLater();
        reply_ = nullptr;
        if (!pending_.isEmpty()) {
            // Des PGN se mettent bout à bout ; des archives, chacune dans son fichier.
            if (active_["format"] == "pgn") {
                if (file_->write("\n\n") != 2) {
                    fail(file_->errorString());
                    return;
                }
                received_ += 2;
            } else {
                const auto part = active_["urls"].toStringList().size() - pending_.size();
                if (!file_->flush()) {
                    fail(file_->errorString());
                    return;
                }
                file_ = std::make_unique<QFile>(temporary_->path() + "/payload." + QString::number(part));
                if (!file_->open(QIODevice::WriteOnly)) {
                    fail(file_->errorString());
                    return;
                }
            }
            redirects_ = 0;
            partStart_ = file_->size();
            validator_.clear();
            origin_ = QUrl(pending_.takeFirst());
            this->request(origin_);
            return;
        }
        if (!file_->flush()) {
            fail(file_->errorString());
            return;
        }
        file_->close();
        status_ = "Vérification et extraction…";
        emit changed();
        const auto entry = active_;
        const auto path = temporary_->path() + "/payload";
        const auto root = root_;
        const auto canceled = canceled_;
        worker_.setFuture(QtConcurrent::run([entry, path, root, canceled] {
            try {
                return installPackage(entry, path, root, canceled);
            } catch (const std::exception &e) {
                return QVariantMap{{"error", QString::fromUtf8(e.what())}};
            }
        }));
    });
}
// Vrai si l'on reprendra : après une pause qui s'allonge, tant que chaque essai apporte quelque
// chose, et six fois au plus sans rien recevoir.
bool Content::retryLater(const QUrl &url) {
    if (received_ == 0)
        return false; // rien n'a jamais marché : ce n'est pas une coupure
    tries_ = received_ > lastReceived_ ? 1 : tries_ + 1;
    lastReceived_ = received_;
    if (tries_ > 6)
        return false;
    reply_->deleteLater();
    reply_ = nullptr;
    redirects_ = 0;
    status_ = "Connexion perdue : reprise du téléchargement…";
    emit changed();
    retry_.setSingleShot(true);
    retry_.disconnect(this);
    connect(&retry_, &QTimer::timeout, this, [this, url] {
        status_ = "Téléchargement : " + active_["title"].toString();
        request(url);
    });
    retry_.start(retryPause_ << (tries_ - 1));
    return true;
}
void Content::cancel() {
    if (!busy_)
        return;
    canceled_->store(true);
    if (reply_ || retry_.isActive())
        fail("Téléchargement annulé.");
    else {
        status_ = "Annulation de l’extraction…";
        emit changed();
    }
}
void Content::useInstalled(const QString &id) {
    if (busy_)
        return;
    const auto installed = receipt(id);
    if (installed.empty()) {
        fail("Contenu local introuvable. Téléchargez-le à nouveau.");
        return;
    }
    emit ready(installed["path"].toString(), installed);
}
void Content::remove(const QString &id) {
    if (busy_)
        return;
    const auto installed = receipt(id);
    if (installed.empty())
        return;
    emit aboutToRemove(installed["path"].toString());
    if (!QDir(root_ + '/' + installed["folder"].toString()).removeRecursively()) {
        fail("Impossible de supprimer les fichiers locaux.");
        return;
    }
    QFile::remove(receiptPath(id));
    catalog_.clear();
    emit catalogChanged();
    status_ = "Fichiers téléchargés supprimés. Les parties importées restent dans la bibliothèque.";
    emit changed();
}
} // namespace t64
