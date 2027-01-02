// SPDX-License-Identifier: AGPL-3.0-or-later
#include "updater.h"
#include "signature.h"
#include "install.h"
extern "C" {
#include "../third_party/tweetnacl/tweetnacl.h"
}
#include <vector>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSettings>
#include <QSignalSpy>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <iostream>
int checks = 0;
void check(bool value, const char *message) {
    ++checks;
    if (!value)
        throw std::runtime_error(message);
}
template <class F> void rejects(F f) {
    bool caught = false;
    try {
        f();
    } catch (const std::exception &) {
        caught = true;
    }
    check(caught, "Unsafe operation accepted");
}
struct Response {
    int status = 200;
    QByteArray body;
    QUrl redirect;
};
class Reply : public QNetworkReply {
  public:
    QByteArray bytes;
    qint64 offset = 0;
    Reply(const QNetworkRequest &request, Response response, QObject *parent)
        : QNetworkReply(parent), bytes(response.body) {
        setRequest(request);
        setUrl(request.url());
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, response.status);
        if (!response.redirect.isEmpty())
            setAttribute(QNetworkRequest::RedirectionTargetAttribute, response.redirect);
        QTimer::singleShot(0, this, [this] {
            if (isFinished())
                return;
            emit readyRead();
            if (isFinished())
                return;
            setFinished(true);
            emit finished();
        });
    }
    void abort() override {
        if (isFinished())
            return;
        setError(OperationCanceledError, "Canceled");
        setFinished(true);
        emit finished();
    }
    qint64 bytesAvailable() const override { return bytes.size() - offset + QNetworkReply::bytesAvailable(); }

  protected:
    qint64 readData(char *data, qint64 max) override {
        auto n = std::min(max, bytes.size() - offset);
        if (!n)
            return -1;
        memcpy(data, bytes.constData() + offset, n);
        offset += n;
        return n;
    }
};
class Network : public QNetworkAccessManager {
  public:
    QList<Response> responses;
    QList<QNetworkRequest> requests;

  protected:
    QNetworkReply *createRequest(Operation, const QNetworkRequest &r, QIODevice *) override {
        requests << r;
        if (responses.empty())
            return new Reply(r, {500, {}, {}}, this);
        return new Reply(r, responses.takeFirst(), this);
    }
};
// Un site qui sait rendre une plage : la liste des blocs, une redirection, puis le paquet.
class RangeSite : public QNetworkAccessManager {
  public:
    QByteArray list, package;
    bool ranges = true;
    int asked = 0;
    qint64 served = 0;

  protected:
    QNetworkReply *createRequest(Operation, const QNetworkRequest &r, QIODevice *) override {
        const auto path = r.url().path();
        if (path.endsWith("/list"))
            return new Reply(r, {200, list, {}}, this);
        if (r.url().host() == "api.github.com")
            return new Reply(r, {302, {}, QUrl("https://release-assets.githubusercontent.com/paquet")}, this);
        ++asked;
        if (!ranges)
            return new Reply(r, {200, package, {}}, this);
        const auto bounds = r.rawHeader("Range").mid(6).split('-');
        const auto part = package.mid(bounds[0].toLongLong(), bounds[1].toLongLong() - bounds[0].toLongLong() + 1);
        served += part.size();
        return new Reply(r, {206, part, {}}, this);
    }
};
// La même liste que packaging/blocks.py.
QByteArray blockList(const QByteArray &data, qint32 block) {
    QByteArray out("T64BLOC1");
    QDataStream to(&out, QIODevice::Append);
    to << qint64(data.size()) << block;
    for (qsizetype at = 0; at < data.size(); at += block) {
        const auto part = data.mid(at, block);
        quint32 a = 1, b = 0;
        for (const char c : part) {
            a = (a + quint8(c)) % 65521;
            b = (b + a) % 65521;
        }
        to << (b << 16 | a);
        const auto strong = QCryptographicHash::hash(part, QCryptographicHash::Sha256).left(16);
        to.writeRawData(strong.constData(), int(strong.size()));
    }
    return out;
}
void deltaChecks() {
    QTemporaryDir dir;
    QByteArray old(900000, 0);
    quint32 seed = 7;
    for (auto &byte : old)
        byte = char((seed = seed * 1664525 + 1013904223) >> 24);
    // La nouvelle version : un morceau déplacé, un changé, un ajouté, et une fin plus courte.
    const auto fresh = old.mid(400000, 300000) + QByteArray(5000, 'n') + old.left(390000) + QByteArray(50, 'z') + old.mid(390050, 9000);
    const auto path = dir.filePath("old"), made = dir.filePath("new");
    QFile file(path);
    check(file.open(QIODevice::WriteOnly) && file.write(old) == old.size(), "Old package written");
    file.close();
    const auto rebuild = [&](RangeSite &site) {
        QFile out(made);
        check(out.open(QIODevice::WriteOnly | QIODevice::Truncate), "New package opened");
        t64::DeltaDownload delta(&site);
        QSignalSpy done(&delta, &t64::DeltaDownload::finished);
        delta.start(QUrl("https://api.github.com/list"), QUrl("https://api.github.com/package"), fresh.size(), path, &out);
        check(QTest::qWaitFor([&] { return !done.isEmpty(); }, 10000), "The rebuilding ends");
        out.close();
        if (!done.first().first().toBool())
            return false;
        check(out.open(QIODevice::ReadOnly) && out.readAll() == fresh, "The rebuilt package is the published one");
        return true;
    };
    RangeSite site;
    site.package = fresh;
    site.list = blockList(fresh, 4096);
    check(rebuild(site) && site.served < 60000 && site.asked <= 4, "Only what changed is downloaded");
    RangeSite whole;
    whole.package = fresh;
    whole.list = site.list;
    whole.ranges = false;
    check(!rebuild(whole), "A server without ranges sends us back to the whole file");
    for (const auto &broken : {QByteArray(), site.list.left(100), site.list + 'x', "XXXXXXXX" + site.list.mid(8), blockList(old, 4096), blockList(fresh, 512)}) {
        RangeSite bad;
        bad.package = fresh;
        bad.list = broken;
        check(!rebuild(bad), "A broken list is ignored");
    }
    // Une liste mensongère : le fichier sort faux, et c'est l'empreinte signée qui l'arrête.
    check(t64::knownBlocks(dir.filePath("absent"), t64::BlockList::parse(site.list, fresh.size()))[0] == -1, "No old package, nothing known");
}
// Le nom de la pièce jointe doit porter le suffixe de la machine qui joue le test :
// l'AppImage en dur ne disait rien à Windows, qui ne trouvait donc aucune mise à jour.
// Une clé de publication propre aux tests : les versions de test sont signées comme le
// fait la CI, et la clé publique de Trait64 est remplacée le temps du test.
unsigned char testSecretKey[crypto_sign_SECRETKEYBYTES];
QString signatureLine(const QString &tag, const QString &name, const QString &hash) {
    const auto message = t64::updateSignedMessage(tag, name, hash);
    std::vector<unsigned char> signedMessage(size_t(message.size()) + crypto_sign_BYTES);
    unsigned long long length = 0;
    crypto_sign(signedMessage.data(), &length, reinterpret_cast<const unsigned char *>(message.constData()),
                static_cast<unsigned long long>(message.size()), testSecretKey);
    const QByteArray signature(reinterpret_cast<const char *>(signedMessage.data()), crypto_sign_BYTES);
    return "<!-- trait64-signature " + name + " " + QString::fromLatin1(signature.toBase64()) + " -->";
}
QJsonObject release(QString version, bool prerelease, QString hash = QString(64, 'a'),
                    QString suffix = "-linux-x86_64.AppImage", bool sign = true) {
    const auto name = "Trait64-" + version + suffix;
    return {{"tag_name", version},
            {"prerelease", prerelease},
            {"draft", false},
            {"published_at", "2026-10-10T00:00:00Z"},
            {"body", "Release notes\n" + (sign ? signatureLine(version, name, hash) : QString())},
            {"assets", QJsonArray{QJsonObject{{"id", 42},
                                              {"name", name},
                                              {"state", "uploaded"},
                                              {"size", 100},
                                              {"digest", "sha256:" + hash}}}}};
}
void wait(t64::Updater &u) {
    for (int i = 0; i < 100 && u.state()["busy"].toBool(); ++i)
        QTest::qWait(10);
    check(!u.state()["busy"].toBool(), "Updater timed out");
}
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName("Trait64Tests");
    app.setApplicationName("Updates");
    app.setApplicationVersion("1.0.0");
    QTemporaryDir dir;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    // Sous Linux, l'essai se fait passer pour une AppImage posée dans un dossier à lui.
    qputenv("APPIMAGE", QFile::encodeName(dir.path() + "/Trait64-essai.AppImage"));
    unsigned char testPublicKey[crypto_sign_PUBLICKEYBYTES];
    crypto_sign_keypair(testPublicKey, testSecretKey);
    const auto officialKey = t64::updatePublicKey();
    t64::setUpdatePublicKey(QByteArray(reinterpret_cast<const char *>(testPublicKey), sizeof testPublicKey));
    try {
        check(officialKey.size() == 32, "The publication key is built in");
        check(t64::Version::parse("v1.2.10")->compare(*t64::Version::parse("1.2.9")) > 0,
              "Numeric semantic comparison");
        check(t64::Version::parse("1.2.0-beta.10")->compare(*t64::Version::parse("1.2.0-beta.2")) > 0,
              "Numeric prerelease comparison");
        check(t64::Version::parse("1.2.0")->compare(*t64::Version::parse("1.2.0-rc.1")) > 0,
              "Stable follows prerelease");
        for (auto text : {"1.2", "1.02.0", "1.2.0-beta.01", "1.2.0-dev..3", "1.2.0+bad..metadata", "garbage"})
            check(!t64::Version::parse(text), "Invalid version rejected");
        QJsonArray releases{release("v1.1.0", false), release("v1.2.0-beta.1", true),
                            release("v1.3.0-dev.3", true)};
        const QString suffix = "-linux-x86_64.AppImage";
        check(t64::selectRelease(releases, "1.0.0", "stable", suffix).version == "v1.1.0",
              "Stable excludes all prereleases");
        check(t64::selectRelease(releases, "1.0.0", "beta", suffix).version == "v1.2.0-beta.1",
              "Beta excludes development");
        check(t64::selectRelease(releases, "1.0.0", "development", suffix).version == "v1.3.0-dev.3",
              "Development chooses highest SemVer");
        check(!t64::selectRelease(releases, "2.0.0", "stable", suffix).valid(), "Never downgrade");
        // Cas réel : une bêta publiée comme « dernière version » (case préversion décochée),
        // au milieu de versions de développement plus anciennes.
        const QJsonArray published{release("v0.4.0-dev.313", true), release("v0.6.0-beta.7", false),
                                   release("v0.6.0-beta.6", false)};
        check(t64::selectRelease(published, "0.6.0-beta.6", "beta", suffix).version == "v0.6.0-beta.7",
              "A beta published as latest is offered on the beta channel");
        check(!t64::selectRelease(published, "0.6.0-beta.6", "stable", suffix).valid(),
              "A beta published as latest stays off the stable channel");
        check(!t64::selectRelease(releases, "1.0.0", "stable", suffix, {"v1.1.0"}).valid(),
              "Ignored release excluded");
        auto draft = release("v9.0.0", false);
        draft["draft"] = true;
        check(!t64::selectRelease({draft}, "1.0.0", "stable", suffix).valid(), "Draft not offered");
        check(!t64::selectRelease({release("v9.0.0", false, "")}, "1.0.0", "stable", suffix).valid(),
              "Missing digest not offered");
        // Signature : absente, faite pour un autre paquet, une autre version ou une autre
        // empreinte, ou par une autre clé, la version n'est pas proposée.
        check(!t64::selectRelease({release("v9.0.0", false, QString(64, 'a'), suffix, false)}, "1.0.0", "stable", suffix).valid(),
              "An unsigned release is not offered");
        {
            auto forged = release("v9.0.0", false);
            forged["body"] = "Notes\n" + signatureLine("v9.0.0", "Trait64-v9.0.0" + suffix, QString(64, 'b'));
            check(!t64::selectRelease({forged}, "1.0.0", "stable", suffix).valid(),
                  "A signature for another digest is refused");
            forged["body"] = "Notes\n" + signatureLine("v8.0.0", "Trait64-v9.0.0" + suffix, QString(64, 'a'));
            check(!t64::selectRelease({forged}, "1.0.0", "stable", suffix).valid(),
                  "A signature for another version is refused");
            const auto good = t64::selectRelease({release("v9.0.0", false)}, "1.0.0", "stable", suffix);
            check(good.valid() && !good.notes.contains("trait64-signature"),
                  "A signed release is offered, its signature kept out of the notes");
            t64::setUpdatePublicKey(officialKey);
            check(!t64::selectRelease({release("v9.0.0", false)}, "1.0.0", "stable", suffix).valid(),
                  "A release signed by another key is refused");
            t64::setUpdatePublicKey(QByteArray(reinterpret_cast<const char *>(testPublicKey), sizeof testPublicKey));
        }
        check(!t64::trustedUpdateUrl(QUrl("https://api.github.com.evil.test/file")),
              "Deceptive host refused");
        check(!t64::trustedUpdateUrl(QUrl("http://github.com/file")), "TLS downgrade refused");
        check(!t64::trustedUpdateUrl(QUrl("https://user:pass@github.com/file")), "URL credentials refused");
        check(t64::trustedUpdateUrl(QUrl("https://release-assets.githubusercontent.com/file")),
              "GitHub asset redirect permitted");
        QByteArray binary(100, 'x');
        binary.replace(0, 4,
                       QByteArray("\x7f"
                                  "ELF",
                                  4));
        binary.replace(8, 3, QByteArray("AI\x02", 3));
        const auto hash =
            QString::fromLatin1(QCryptographicHash::hash(binary, QCryptographicHash::Sha256).toHex());
        QFile source(dir.path() + "/new.AppImage");
        source.open(QIODevice::WriteOnly);
        source.write(binary);
        source.close();
        QFile old(dir.path() + "/Trait64.AppImage");
        old.open(QIODevice::WriteOnly);
        old.write("old executable");
        old.close();
        rejects([&] { t64::replaceAppImage(source.fileName(), old.fileName(), QString(64, 'a'), 100); });
        old.open(QIODevice::ReadOnly);
        check(old.readAll() == "old executable", "Bad update preserves executable");
        old.close();
        t64::replaceAppImage(source.fileName(), old.fileName(), hash, 100);
        check(t64::verifyFile(old.fileName(), hash, 100), "Atomic replacement verified");
        QFile previous(old.fileName() + ".previous");
        check(previous.open(QIODevice::ReadOnly) && previous.readAll() == "old executable",
              "Previous executable preserved");
        {
            // Quel paquet pour quelle machine. Aucune de ces combinaisons n'est joignable
            // depuis une seule plateforme : c'est pourquoi la décision est une fonction.
            auto p = [](const char *os, const char *arch, bool appImage, bool systemPath,
                        const char *debian = "") {
                return t64::packagingFor(os, arch, appImage, systemPath, debian);
            };
            check(p("windows", "x86_64", false, false).suffix == "-windows-x86_64.zip" &&
                      p("windows", "x86_64", false, false).kind == "manual",
                  "Windows is offered its archive, to install by hand");
            check(p("windows", "arm64", false, false).suffix == "-windows-arm64.zip", "Windows on ARM is offered its own archive");
            check(p("macos", "arm64", false, false).suffix == "-macos-arm64.dmg",
                  "An Apple Silicon Mac is offered its disk image");
            check(p("android", "arm64", false, false).suffix == "-android-arm64.apk" &&
                      p("android", "arm64", false, false).kind == "manual",
                  "An Android phone is offered its APK, to install by hand");
            check(p("macos", "x86_64", false, false).suffix == "-macos-x86_64.dmg", "An Intel Mac is offered its own disk image");
            check(p("linux", "x86_64", true, false).suffix == "-linux-x86_64.AppImage" &&
                      p("linux", "x86_64", true, false).kind == "AppImage",
                  "A running AppImage updates itself");
            check(p("linux", "x86_64", false, true, "12.9").suffix == "_debian12_amd64.deb",
                  "A system install on Debian 12 takes the Debian 12 package");
            check(p("linux", "x86_64", false, true, "13.1\n").suffix == "_debian13_amd64.deb",
                  "The release file is read past its minor number and its newline");
            check(p("linux", "x86_64", false, true, "trixie/sid").kind == "page" &&
                      p("linux", "x86_64", false, true).suffix == "-linux-x86_64.AppImage",
                  "A system install on another distribution hears of the release without a foreign deb");
            check(t64::packagingFor("linux", "x86_64", false, true, "trixie/sid", "debian13").suffix ==
                          "_debian13_amd64.deb" &&
                      t64::packagingFor("linux", "arm64", false, true, "13.1", "debian12").suffix ==
                          "_debian12_arm64.deb" &&
                      t64::packagingFor("linux", "x86_64", false, true, "trixie/sid", "autre").kind == "page",
                  "On Ubuntu the package already installed is the one updated");
            check(p("linux", "arm64", true, false).suffix == "-linux-aarch64.AppImage" &&
                      p("linux", "arm64", false, true, "12").suffix == "_debian12_arm64.deb" &&
                      p("linux", "riscv64", true, false).suffix.isEmpty(),
                  "An ARM computer is offered ARM packages, and an unknown one nothing");
            check(p("store", "x86_64", false, false).kind == "store" &&
                      p("store", "x86_64", false, false).suffix.isEmpty(),
                  "Flatpak and Snap leave updates to their store");
            check(p("linux", "x86_64", false, false).kind == "AppImage",
                  "An executable outside /usr/bin is treated as an AppImage install");
        }
        {
            // Remplacement d'un dossier (Windows) : les données posées à côté restent.
            const auto write = [&](const QString &name, const QByteArray &text) {
                QDir().mkpath(QFileInfo(dir.path() + "/" + name).path());
                QFile f(dir.path() + "/" + name);
                check(f.open(QIODevice::WriteOnly) && f.write(text) == text.size(), "Write fixture");
            };
            const auto read = [&](const QString &name) {
                QFile f(dir.path() + "/" + name);
                return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("absent");
            };
            write("app/trait64.exe", "old");
            write("app/plugins/a.dll", "old a");
            write("app/Trait64-donnees/library.sqlite", "games");
            write("new/trait64.exe", "new");
            write("new/plugins/a.dll", "new a");
            write("new/plugins/b.dll", "new b");
            t64::swapFiles(dir.path() + "/new", dir.path() + "/app");
            check(read("app/trait64.exe") == "new" && read("app/plugins/a.dll") == "new a" &&
                      read("app/plugins/b.dll") == "new b" && read("app/Trait64-donnees/library.sqlite") == "games" &&
                      read("app/.previous/trait64.exe") == "old",
                  "Program files are replaced, portable data stays");
            // Un fichier là où il faut un dossier : la copie échoue, tout revient.
            write("bad/trait64.exe", "bad");
            write("bad/doc/zz", "x");
            write("app/doc", "y");
            rejects([&] { t64::swapFiles(dir.path() + "/bad", dir.path() + "/app"); });
            check(read("app/trait64.exe") == "new" && read("app/plugins/b.dll") == "new b",
                  "A failed replacement puts everything back");
            rejects([&] { t64::swapFiles(dir.path() + "/nowhere", dir.path() + "/app"); });
        }
        {
            // Toutes les versions publiées sont des préversions : avec « stable » par
            // défaut, aucune mise à jour n'était jamais proposée à personne.
            QSettings settings;
            settings.remove("updates/channel");
            const auto restore = QCoreApplication::applicationVersion();
            Network quiet;
            QCoreApplication::setApplicationVersion("0.3.0-dev.139");
            check(t64::Updater(dir.path(), nullptr, &quiet).state()["channel"] == "development",
                  "A development build looks for development updates by default");
            QCoreApplication::setApplicationVersion("1.2.0-beta.1");
            check(t64::Updater(dir.path(), nullptr, &quiet).state()["channel"] == "beta",
                  "A beta build looks for beta updates by default");
            QCoreApplication::setApplicationVersion("1.2.0");
            check(t64::Updater(dir.path(), nullptr, &quiet).state()["channel"] == "stable",
                  "A stable build stays on stable");
            // Le réglage choisi garde la main : on ne ramène personne sur un canal.
            settings.setValue("updates/channel", "development");
            check(t64::Updater(dir.path(), nullptr, &quiet).state()["channel"] == "development",
                  "A chosen channel outranks the default");
            settings.remove("updates/channel");
            QCoreApplication::setApplicationVersion(restore);
        }
        deltaChecks();
        Network network;
        t64::Updater updater(dir.path(), nullptr, &network);
        QSignalSpy offers(&updater, &t64::Updater::offered);
        // La mise à jour automatique ne vise que les paquets publiés pour Linux x86_64.
        // Ailleurs — un Mac à puce Apple, par exemple — il n'y a rien à installer, et
        // c'est le refus qui est le bon comportement, pas l'offre d'une mise à jour.
        const bool packaged = !updater.state()["packageSuffix"].toString().isEmpty();
        if (!packaged) {
            updater.check();
            wait(updater);
            check(offers.isEmpty() && !updater.state()["available"].toBool() &&
                      updater.state()["status"] == "error",
                  "Without a package for this machine the updater refuses instead of offering one");
            std::cout << "Skipping update-delivery checks: no published package for "
                      << QSysInfo::currentCpuArchitecture().toStdString() << '\n';
        } else {
            const auto suffix = updater.state()["packageSuffix"].toString();
            // Windows et macOS téléchargent et vérifient, puis s'arrêtent : y déployer le
            // fichier relève du système. Seul Linux installe lui-même, et lui seul passe
            // par la sauvegarde.
            const bool installs = updater.state()["kind"].toString() != "manual" && updater.state()["kind"].toString() != "page";
            network.responses << Response{
                200, QJsonDocument(QJsonArray{release("v1.1.0", false, hash, suffix)}).toJson(), {}};
            updater.check();
            wait(updater);
            check(offers.size() == 1 && updater.state()["available"].toBool(),
                  "Real asynchronous check offers release");
            bool backed = false;
            updater.beforeInstall = [&]() -> QString {
                backed = true;
                throw std::runtime_error("Backup intentionally unavailable");
            };
            // Les refus d'abord : une fois le fichier téléchargé et remis, l'installateur
            // se tait, et plus rien ne s'éprouverait là où Trait64 n'installe pas lui-même.
            network.responses << Response{200, QByteArray(100, 'z'), {}};
            updater.downloadAndInstall();
            wait(updater);
            check(!backed && updater.state()["message"].toString().contains("SHA-256"),
                  "Tampering blocked before backup/installation");
            network.responses << Response{302, {}, QUrl("https://evil.test/file")};
            updater.downloadAndInstall();
            wait(updater);
            check(!backed && updater.state()["status"] == "error", "Untrusted redirect blocked");
            network.responses << Response{404, "{}", {}};
            updater.check();
            wait(updater);
            check(updater.state()["status"] == "error", "A missing page is not reported as up to date");
            network.responses << Response{200, "not json", {}};
            updater.check();
            wait(updater);
            check(updater.state()["status"] == "error", "Malformed metadata rejected");
            network.responses << Response{200, "[]", {}};
            updater.check();
            updater.cancel();
            QTest::qWait(20);
            check(updater.state()["status"] == "idle", "Cancellation ignores stale callbacks");
            // La remise du fichier en dernier : là où Trait64 n'installe pas lui-même,
            // elle laisse l'installateur en « installé », qui refuse tout ce qui suit.
            network.responses << Response{
                200, QJsonDocument(QJsonArray{release("v1.1.0", false, hash, suffix)}).toJson(), {}};
            updater.check();
            wait(updater);
            network.responses << Response{302, {}, QUrl("https://release-assets.githubusercontent.com/test")}
                              << Response{200, binary, {}};
            updater.downloadAndInstall();
            wait(updater);
            check(installs ? (backed && updater.state()["status"] == "error")
                           : (!backed && updater.state()["status"] == "installed"),
                  installs ? "Backup failure blocks installation"
                           : "Without self-installation the file is downloaded, verified and handed over");
        }
        if (packaged) {
            // Le logiciel reste ouvert des jours : une version publiée entre-temps doit
            // être proposée sans attendre le prochain lancement.
            QTemporaryDir longRun;
            Network quiet;
            t64::Updater running(longRun.path(), nullptr, &quiet);
            QSignalSpy proposed(&running, &t64::Updater::offered);
            const auto suffix = running.state()["packageSuffix"].toString();
            const auto nothing = QJsonDocument(QJsonArray{}).toJson();
            const auto fresh =
                QJsonDocument(QJsonArray{release("v9.0.0-dev.1", true, QString(64, 'b'), suffix)}).toJson();
            // Au démarrage, rien de neuf ; à la vérification suivante, une version est là.
            quiet.responses << Response{200, nothing, {}} << Response{200, fresh, {}};
            running.setChannel("development");
            running.startAutomaticCheck(10, 120);
            for (int i = 0; i < 300 && proposed.isEmpty(); ++i)
                QTest::qWait(10);
            check(proposed.size() == 1 && running.state()["version"] == "v9.0.0-dev.1" &&
                      quiet.requests.size() == 2,
                  "A version published while the software runs is offered without a restart");
            QTest::qWait(400);
            {
                // Sans réseau au démarrage, on réessaie sans attendre la vérification suivante.
                Network late;
                t64::Updater patient(longRun.path(), nullptr, &late);
                patient.retryDelay = 20;
                QSignalSpy found(&patient, &t64::Updater::offered);
                late.responses << Response{500, {}, {}} << Response{500, {}, {}} << Response{200, fresh, {}};
                patient.startAutomaticCheck(10, 3600 * 1000);
                for (int i = 0; i < 300 && found.isEmpty(); ++i)
                    QTest::qWait(10);
                check(found.size() == 1 && late.requests.size() == 3, "A missed check is retried soon after");
                check(patient.state()["page"].toString().endsWith("/releases/tag/v9.0.0-dev.1"), "The offer links to its page");
            }
            check(quiet.requests.size() == 2 && proposed.size() == 1,
                  "An offer already on the table is not asked for again, nor made twice");
        }
        check(t64::debianVersion("v0.3.0-beta.2") == "0.3.0~beta.2", "Debian prerelease ordering");
        std::cout << checks << " update checks passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
