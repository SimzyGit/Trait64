// SPDX-License-Identifier: AGPL-3.0-or-later
#include "updater.h"
#include "install.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QSysInfo>
#include <QTimer>
namespace t64 {
static const QString repo = "SimzyGit/Trait64";
static const QString api = "https://api.github.com/repos/" + repo;
Updater::Updater(const QString &path, QObject *parent, QNetworkAccessManager *network)
    : QObject(parent), network_(network ? network : new QNetworkAccessManager(this)), dataPath_(path) {
    const auto appImage = qEnvironmentVariable("APPIMAGE");
    const auto executable = QCoreApplication::applicationFilePath();
    const auto home = QDir::homePath() + "/.local/bin/trait64";
    // Le fichier lui-même, pas le raccourci qui y mène : c'est lui qu'on remplace.
    const auto image = QFileInfo(appImage).canonicalFilePath();
    target_ = !appImage.isEmpty() ? (image.isEmpty() ? QFileInfo(appImage).absoluteFilePath() : image) : executable;
    QString debianRelease;
    QFile debian("/etc/debian_version");
    if (debian.open(QIODevice::ReadOnly))
        debianRelease = QString::fromLatin1(debian.readAll());
    // Posé par nos paquets : sous Ubuntu, Mint ou Voyager, /etc/debian_version ne dit pas
    // lequel des deux est installé.
    QString installedPackage;
    QFile tag("/usr/share/trait64/package");
    if (tag.open(QIODevice::ReadOnly))
        installedPackage = QString::fromLatin1(tag.read(32)).trimmed();
    const QString os =
#if defined(Q_OS_WIN)
        "windows";
#elif defined(Q_OS_MACOS)
        "macos";
#elif defined(Q_OS_ANDROID)
        "android";
#else
        "linux";
#endif
    const bool sandboxed = qEnvironmentVariableIsSet("FLATPAK_ID") || qEnvironmentVariableIsSet("SNAP");
    const auto packaging = packagingFor(sandboxed ? QStringLiteral("store") : os, QSysInfo::currentCpuArchitecture(), !appImage.isEmpty(),
                                        executable == "/usr/bin/trait64", debianRelease, installedPackage);
    kind_ = packaging.kind;
    suffix_ = packaging.suffix;
    // Un dossier protégé, ou un programme compilé ailleurs : on annonce la version sans rien remplacer.
    if (kind_ == "AppImage" &&
        (appImage.isEmpty() ? executable != home : !QFileInfo(QFileInfo(target_).absolutePath()).isWritable()))
        kind_ = "page";
    // Windows : le dossier du programme. macOS : l'application, hors de l'emplacement en
    // lecture seule où le système lance ce qui vient d'être téléchargé.
    if (kind_ == "manual" && os == "windows" && QFileInfo(QCoreApplication::applicationDirPath()).isWritable()) {
        kind_ = "folder";
        target_ = QCoreApplication::applicationDirPath();
    }
    if (const int end = executable.indexOf(".app/Contents/MacOS/"); kind_ == "manual" && os == "macos" && end > 0) {
        const auto bundle = executable.left(end + 4);
        if (QFileInfo(QFileInfo(bundle).absolutePath()).isWritable()) {
            kind_ = "bundle";
            target_ = bundle;
        }
    }
    if (kind_ == "manual" || kind_ == "page" || kind_ == "store")
        target_.clear();
    connect(&installer_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus exit) {
        if (status_ != "installing")
            return;
        if (code != 0 || exit != QProcess::NormalExit) {
            fail("Installation refusée ou interrompue. La sauvegarde reste disponible : " + backup_);
            return;
        }
        if (kind_ == "folder" && !QFileInfo::exists(stagedProgram())) {
            fail("Fichier de mise à jour incomplet : installation annulée.");
            return;
        }
        status_ = "installed";
        message_ = "Mise à jour installée. Redémarrez Trait64 pour l’utiliser.";
        emit changed();
    });
    connect(&installer_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (status_ == "installing")
            fail("Impossible de lancer l’installateur du système.");
    });
}
Updater::~Updater() {
    ++epoch_;
    delta_.reset();
    // QProcess destruction can emit signals after our QString members have been destroyed.
    disconnect(&installer_, nullptr, this, nullptr);
    if (reply_) {
        disconnect(reply_, nullptr, this, nullptr);
        reply_->abort();
        reply_->deleteLater();
    }
}
QString Updater::channel() const {
    // Par défaut, le canal de la version installée. « stable » pour tout le monde ne
    // proposait jamais rien : toutes les versions publiées sont des préversions, et
    // selectRelease les écarte hors du canal correspondant. Qui a installé une
    // préversion en attend les suites ; qui tourne sur une version stable n'y est pas
    // ramené, puisque le réglage choisi par l'utilisateur garde la main.
    const auto installed = Version::parse(QCoreApplication::applicationVersion());
    const QString natural = !installed || installed->pre.isEmpty() ? QStringLiteral("stable")
                            : installed->pre.first() == "dev"      ? QStringLiteral("development")
                                                                   : QStringLiteral("beta");
    return settings_.value("updates/channel", natural).toString();
}
bool Updater::busy() const {
    return QStringList{"checking", "downloading", "installing"}.contains(status_);
}
QVariantMap Updater::state() const {
    return {{"status", status_},
            {"message", message_},
            {"busy", busy()},
            {"version", candidate_.version},
            {"page", candidate_.valid() ? "https://github.com/" + repo + "/releases/tag/" + candidate_.version : QString()},
            {"current", QCoreApplication::applicationVersion()},
            {"notes", candidate_.notes},
            {"available", candidate_.valid()},
            {"progress", expected_ ? double(received_) / expected_ : 0.},
            {"channel", channel()},
            {"automatic", settings_.value("updates/automatic", true)},
            {"lastChecked", settings_.value("updates/lastChecked")},
            {"kind", kind_},
            // Vide là où aucun paquet n'est publié pour la machine. Trait64 n'installe
            // lui-même que sous Linux ; ailleurs il télécharge et vérifie.
            {"packageSuffix", suffix_},
            {"target", target_},
            {"backup", backup_}};
}
void Updater::setAutomatic(bool v) {
    settings_.setValue("updates/automatic", v);
    emit changed();
}
void Updater::setChannel(const QString &c) {
    if (busy() || !QStringList{"stable", "beta", "development"}.contains(c))
        return;
    settings_.setValue("updates/channel", c);
    candidate_ = {};
    status_ = "idle";
    message_.clear();
    emit changed();
}
void Updater::startAutomaticCheck(int firstDelay, int interval) {
    retriesLeft_ = 3;
    if (settings_.value("updates/automatic", true).toBool())
        QTimer::singleShot(firstDelay, this, [this] { check(false); });
    // Une fois au démarrage ne suffit pas : un logiciel d'échecs reste ouvert des jours,
    // et une version publiée entre-temps n'était proposée qu'au lancement suivant. Le
    // réglage est relu à chaque passage — le couper prend effet sans redémarrer.
    auto *again = new QTimer(this);
    again->setInterval(interval);
    connect(again, &QTimer::timeout, this, [this] {
        // Une version déjà proposée et laissée de côté n'est pas redemandée : le
        // « plus tard » de l'utilisateur vaut jusqu'à son terme.
        if (settings_.value("updates/automatic", true).toBool() && status_ != "available")
            check(false);
    });
    again->start();
}
void Updater::fail(const QString &msg) {
    const bool checking = status_ == "checking";
    status_ = "error";
    message_ = msg;
    download_.reset();
    emit changed();
    // Au démarrage de la session, le réseau arrive souvent après Trait64 : sans nouvel
    // essai, la version n'était annoncée que six heures plus tard.
    if (checking && !manual_ && retriesLeft_ > 0) {
        --retriesLeft_;
        QTimer::singleShot(retryDelay, this, [this] {
            if (status_ == "error" && settings_.value("updates/automatic", true).toBool())
                check(false);
        });
    }
}
void Updater::check(bool manual) {
    if (busy() || status_ == "installed")
        return;
    if (!manual && settings_.value("updates/snooze").toDateTime() > QDateTime::currentDateTimeUtc())
        return;
    candidate_ = {};
    manual_ = manual;
    ++epoch_;
    message_.clear();
    if (kind_ == "store") {
        status_ = "idle";
        if (manual)
            message_ = "Les mises à jour arrivent par votre logithèque (Flathub ou Snap Store).";
        emit changed();
        return;
    }
    if (suffix_.isEmpty()) {
        fail("Pas de paquet compatible avec cette distribution ou cette architecture.");
        return;
    }
    status_ = "checking";
    fetchReleases();
    emit changed();
}
void Updater::fetchReleases() {
    // Les plus récentes suffisent : les versions sont rangées de la plus neuve à la plus ancienne.
    request(QUrl(api + "/releases?per_page=30"), false);
}
void Updater::request(const QUrl &url, bool binary, int redirects) {
    if (!trustedUpdateUrl(url) || redirects > 8) {
        fail("Redirection de mise à jour non autorisée.");
        return;
    }
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setTransferTimeout(binary ? 120000 : 15000);
    req.setRawHeader("User-Agent", "Trait64-Updater");
    req.setRawHeader("Accept", binary ? "application/octet-stream" : "application/vnd.github+json");
    if (url.host() == "api.github.com")
        req.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    auto *reply = network_->get(req);
    reply_ = reply;
    const auto e = epoch_;
    auto buffer = std::make_shared<QByteArray>();
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, buffer, binary, e] {
        if (e != epoch_)
            return;
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (code != 200) {
            reply->readAll();
            return;
        }
        while (reply->bytesAvailable() > 0) {
            const auto bytes = reply->read(65536);
            if (binary) {
                received_ += bytes.size();
                if (!download_ || received_ > candidate_.size || download_->write(bytes) != bytes.size()) {
                    reply->abort();
                    fail("Téléchargement incomplet ou trop volumineux.");
                    return;
                }
            } else {
                buffer->append(bytes);
                if (buffer->size() > 4 * 1024 * 1024) {
                    reply->abort();
                    fail("Réponse GitHub trop volumineuse.");
                    return;
                }
            }
        }
        if (binary)
            emit changed();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, buffer, binary, redirects, e] {
        reply->deleteLater();
        if (e != epoch_ || status_ == "error")
            return;
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (code >= 300 && code < 400) {
            const auto target =
                reply->url().resolved(reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl());
            request(target, binary, redirects + 1);
            return;
        }
        if (code == 403 || code == 429) {
            fail("GitHub limite le nombre de demandes par heure. Réessayez plus tard.");
            return;
        }
        if (code != 200 || reply->error() != QNetworkReply::NoError) {
            fail("Vérification/téléchargement impossible. Vérifiez la connexion et réessayez ; le logiciel "
                 "reste utilisable hors ligne.");
            return;
        }
        if (!binary) {
            fetched(*buffer);
            return;
        }
        if (received_ != candidate_.size) {
            fail("Fichier incomplet : installation annulée.");
            return;
        }
        downloaded(false);
    });
}
// Le fichier est là, entier ou reconstitué : dans les deux cas, seule son empreinte signée décide.
void Updater::downloaded(bool rebuilt) {
    if (!download_ || !download_->commit()) {
        fail("Fichier incomplet : installation annulée.");
        return;
    }
    download_.reset();
    if (!verifyFile(downloadPath_, candidate_.sha256, candidate_.size)) {
        QFile::remove(downloadPath_);
        if (rebuilt) {
            downloadWhole();
            return;
        }
        fail("Empreinte SHA-256 incorrecte : installation annulée.");
        return;
    }
    forgetPackages(candidate_.name);
    install();
}
void Updater::fetched(const QByteArray &body) {
    QJsonParseError error;
    const auto json = QJsonDocument::fromJson(body, &error);
    if (error.error != QJsonParseError::NoError || !json.isArray()) {
        fail("Réponse de versions GitHub invalide.");
        return;
    }
    retriesLeft_ = 3;
    candidate_ = selectRelease(json.array(), QCoreApplication::applicationVersion(), channel(), suffix_,
                               manual_ ? QStringList()
                                       : settings_.value("updates/ignored/" + channel()).toStringList());
    settings_.setValue("updates/lastChecked", QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    status_ = candidate_.valid() ? "available" : "current";
    message_ = candidate_.valid() ? "Une nouvelle version est disponible."
                                  : "Trait64 est à jour.";
    emit changed();
    if (candidate_.valid())
        emit offered();
}
void Updater::later() {
    if (busy())
        return;
    settings_.setValue("updates/snooze", QDateTime::currentDateTimeUtc().addSecs(24 * 3600));
    emit changed();
}
void Updater::ignore() {
    if (busy() || !candidate_.valid())
        return;
    auto ignored = settings_.value("updates/ignored/" + channel()).toStringList();
    ignored.append(candidate_.version);
    while (ignored.size() > 100)
        ignored.removeFirst();
    settings_.setValue("updates/ignored/" + channel(), ignored);
    candidate_ = {};
    status_ = "idle";
    message_ = "Version ignorée sur ce canal.";
    emit changed();
}
void Updater::cancel() {
    if (status_ == "installing" || status_ == "installed")
        return;
    ++epoch_;
    if (reply_)
        reply_->abort();
    delta_.reset();
    download_.reset();
    status_ = "idle";
    message_ = "Opération annulée.";
    emit changed();
}
void Updater::downloadAndInstall() {
    if (busy() || !candidate_.valid() || status_ == "installed" || kind_ == "page")
        return;
    QDir dir(dataPath_ + "/updates");
    if (!dir.mkpath(".")) {
        fail("Dossier de téléchargement inaccessible.");
        return;
    }
    QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    downloadPath_ = dir.filePath(candidate_.name);
    if (!openDownload())
        return;
    status_ = "downloading";
    message_ = "Téléchargement et vérification SHA-256…";
    ++epoch_;
    const auto old = olderPackage();
    if (!candidate_.blocksId || old.isEmpty()) {
        downloadWhole();
        return;
    }
    emit changed();
    const auto asset = [](qint64 id) { return QUrl(api + "/releases/assets/" + QString::number(id)); };
    delta_ = std::make_unique<DeltaDownload>(network_);
    connect(delta_.get(), &DeltaDownload::progress, this, [this](qint64 done, qint64 total) {
        received_ = done;
        expected_ = total;
        emit changed();
    });
    // En file : l'objet n'est pas détruit dans son propre signal.
    connect(delta_.get(), &DeltaDownload::finished, this, [this, e = epoch_](bool rebuilt) {
        if (e != epoch_)
            return;
        delta_.reset();
        rebuilt ? downloaded(true) : downloadWhole();
    }, Qt::QueuedConnection);
    delta_->start(asset(candidate_.blocksId), asset(candidate_.assetId), candidate_.size, old, download_.get());
}
bool Updater::openDownload() {
    download_ = std::make_unique<QSaveFile>(downloadPath_);
    download_->setDirectWriteFallback(false);
    received_ = 0;
    expected_ = candidate_.size;
    if (download_->open(QIODevice::WriteOnly))
        return true;
    fail("Impossible de créer le fichier de mise à jour.");
    return false;
}
void Updater::downloadWhole() {
    if (!openDownload())
        return;
    emit changed();
    request(QUrl(api + "/releases/assets/" + QString::number(candidate_.assetId)), true);
}
// Ce qui peut servir de base : l'AppImage en service, ou le paquet de la mise à jour précédente.
QString Updater::olderPackage() const {
    if (kind_ == "AppImage" && QFileInfo(target_).isFile())
        return target_;
    for (const auto &file : QDir(dataPath_ + "/updates").entryInfoList({"Trait64-*" + suffix_}, QDir::Files | QDir::NoSymLinks, QDir::Time))
        if (file.fileName() != candidate_.name)
            return file.absoluteFilePath();
    return {};
}
// Un seul paquet est gardé, pour la fois suivante ; les autres ne servent plus à rien.
void Updater::forgetPackages(const QString &kept) const {
    for (const auto &file : QDir(dataPath_ + "/updates").entryInfoList({"*" + suffix_}, QDir::Files | QDir::NoSymLinks))
        if (file.fileName() != kept)
            QFile::remove(file.absoluteFilePath());
}
void Updater::install() {
    try {
        if (kind_ == "manual") {
            // Le fichier est téléchargé et vérifié ; le déployer relève du système, pas
            // de nous. On dit où il est plutôt que de laisser l'utilisateur le chercher.
            status_ = "installed";
            message_ = "Fichier téléchargé et vérifié : " + QDir::toNativeSeparators(downloadPath_) +
                       ". Installez-le vous-même, Trait64 ne le fait pas sur ce système.";
            emit changed();
            return;
        }
        if (!beforeInstall)
            throw std::runtime_error("La sauvegarde avant installation n’est pas configurée.");
        backup_ = beforeInstall();
        if (backup_.isEmpty())
            throw std::runtime_error("Sauvegarde non confirmée, installation annulée.");
        // La sauvegarde a pu durer : le fichier est relu juste avant de recevoir des droits.
        if (!verifyFile(downloadPath_, candidate_.sha256, candidate_.size))
            throw std::runtime_error("Le fichier a changé depuis son téléchargement, installation annulée.");
        if (kind_ == "AppImage") {
            QDir().mkpath(QFileInfo(target_).absolutePath());
            replaceAppImage(downloadPath_, target_, candidate_.sha256, candidate_.size);
            QFile::remove(downloadPath_); // l'AppImage en place servira de base à la suivante
            status_ = "installed";
            message_ = "AppImage installée ; l’ancien exécutable est conservé avec le suffixe .previous.";
            emit changed();
            return;
        }
        if (kind_ == "folder" || kind_ == "bundle") {
            status_ = "installing";
            message_ = "Installation en cours. Les données ont été sauvegardées.";
            emit changed();
            if (kind_ == "bundle") {
                installer_.start("/bin/sh", {"-c", macInstallScript(), "sh", downloadPath_, target_});
                return;
            }
            const auto staging = dataPath_ + "/updates/new";
            QDir(staging).removeRecursively();
            QDir().mkpath(staging);
            // tar est livré avec Windows 10 et lit les archives zip.
            installer_.start(qEnvironmentVariable("SystemRoot", "C:/Windows") + "/System32/tar.exe",
                             {"-xf", QDir::toNativeSeparators(downloadPath_), "-C", QDir::toNativeSeparators(staging)});
            return;
        }
        QProcess inspect;
        inspect.start("/usr/bin/dpkg-deb", {"--field", downloadPath_, "Package", "Version", "Architecture"});
        if (!inspect.waitForFinished(5000) || inspect.exitCode() != 0)
            throw std::runtime_error("Paquet Debian illisible.");
        const auto fields = inspect.readAllStandardOutput();
        if (!fields.contains("Package: trait64\n") || !fields.contains(suffix_.endsWith("_arm64.deb") ? "Architecture: arm64\n" : "Architecture: amd64\n") ||
            !fields.contains("Version: " + debianVersion(candidate_.version).toUtf8() + "\n"))
            throw std::runtime_error("Identité du paquet Debian incorrecte.");
        status_ = "installing";
        message_ = "Autorisez l’installation dans la fenêtre système. Les données ont été sauvegardées.";
        emit changed();
        installer_.start("/usr/bin/pkexec",
                         {"/usr/bin/apt-get", "--assume-yes", "--no-remove", "install", downloadPath_});
    } catch (const std::exception &e) {
        fail(QString::fromUtf8(e.what()));
    }
}
QString Updater::stagedProgram() const { return dataPath_ + "/updates/new/Trait64/trait64.exe"; }
void Updater::restart() {
    if (status_ != "installed" || target_.isEmpty())
        return;
    QProcess next;
    next.setProgram(kind_ == "bundle" ? "/usr/bin/open" : kind_ == "folder" ? stagedProgram() : target_);
    // Un programme ouvert ne peut pas se remplacer sous Windows : la nouvelle version, lancée
    // depuis son dossier d'attente, prend la place de l'ancienne puis repart.
    next.setArguments(kind_ == "bundle"   ? QStringList{"-n", target_, "--args", "--wait-for-unlock"}
                      : kind_ == "folder" ? QStringList{"--install-over", target_}
                                          : QStringList{"--wait-for-unlock"});
    auto env = QProcessEnvironment::systemEnvironment();
    for (const auto &key : QStringList{"APPIMAGE", "APPDIR", "LD_LIBRARY_PATH", "QT_PLUGIN_PATH",
                                       "QML2_IMPORT_PATH", "QML_IMPORT_PATH"})
        env.remove(key);
    next.setProcessEnvironment(env);
    if (next.startDetached())
        QCoreApplication::quit();
    else
        fail("Redémarrage impossible ; fermez puis relancez Trait64.");
}
} // namespace t64
