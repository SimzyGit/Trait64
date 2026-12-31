// SPDX-License-Identifier: AGPL-3.0-or-later
#include "startup.h"
#include "ui_translator.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocalSocket>
#include <QLocale>
#include <QMutex>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QSettings>
#include <QStorageInfo>
#include <QUrl>
#include <QWindow>
#include <cstdlib>
#include <thread>
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID) && __has_include(<execinfo.h>)
#define T64_BACKTRACE
#include <csignal>
#include <execinfo.h>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace t64 {
namespace {
// Le journal du lancement en cours ; celui d'avant reste à côté, c'est lui qui raconte un plantage.
QFile *journal = nullptr;
QtMessageHandler console = nullptr;
void record(QtMsgType type, const QMessageLogContext &context, const QString &text) {
    static QMutex mutex;
    if (QMutexLocker lock(&mutex); journal && journal->size() < 1024 * 1024) {
        journal->write((QDateTime::currentDateTime().toString("HH:mm:ss.zzz ") + text + '\n').toUtf8());
        journal->flush();
    }
    if (console)
        console(type, context, text);
}
#ifdef T64_BACKTRACE
int journalHandle = -1;
void onFatalSignal(int number) {
    // Rien que des appels permis dans un gestionnaire de signal.
    void *frames[48];
    const char text[] = "Arret brutal, pile d'appels :\n";
    if (write(journalHandle, text, sizeof text - 1) > 0)
        backtrace_symbols_fd(frames, backtrace(frames, 48), journalHandle);
    std::signal(number, SIG_DFL);
    std::raise(number);
}
#endif
void openJournal(const QString &folder) {
    const QString path = folder + "/journal.txt", before = folder + "/journal-precedent.txt";
    QFile::remove(before);
    QFile::rename(path, before);
    static QFile file;
    file.setFileName(path);
    if (!file.open(QIODevice::WriteOnly))
        return; // disque plein ou dossier protégé : l'explication viendra à l'écran
    journal = &file;
    console = qInstallMessageHandler(record);
#ifdef T64_BACKTRACE
    journalHandle = file.handle();
    void *warm[1];
    backtrace(warm, 1); // la première fois charge une bibliothèque : pas dans le gestionnaire
    // Une pile à part : quand c'est un appel sans fin qui a rempli l'autre, il en faut une
    // pour l'écrire.
    static char spare[64 * 1024];
    stack_t stack{};
    stack.ss_sp = spare;
    stack.ss_size = sizeof spare;
    sigaltstack(&stack, nullptr);
    struct sigaction action {};
    action.sa_handler = onFatalSignal;
    action.sa_flags = SA_ONSTACK;
    for (int number : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL})
        sigaction(number, &action, nullptr);
#endif
}
QFileInfoList automaticCopies(const QString &data) {
    return QDir(data + "/backups").entryInfoList({"auto-*"}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
}
} // namespace

Startup::Startup(const QString &data) : data_(data), lock_(data + "/trait64.lock") {
    connect(&server_, &QLocalServer::newConnection, this, [this] {
        while (auto *client = server_.nextPendingConnection()) {
            connect(client, &QLocalSocket::disconnected, client, [this, client] {
                // Tout est arrivé : une seconde fenêtre dit ce qu'elle voulait ouvrir et s'en va.
                if (show_)
                    show_(QString::fromUtf8(client->readAll().left(4096)));
                client->deleteLater();
            });
            client->write("ici");
            client->flush();
        }
    });
}
Startup::~Startup() {
    if (owned_)
        QFile::remove(marker()); // fermé dans l'ordre, même tout de suite
}
QString Startup::serverName() const {
    const auto digest = QCryptographicHash::hash(QDir(data_).canonicalPath().toUtf8(), QCryptographicHash::Sha256);
    return "trait64-" + QString::fromLatin1(digest.toHex().left(16));
}
bool Startup::acquire(bool successor, const QString &target) {
#ifdef Q_OS_ANDROID
    // Une seule instance d'office ; et le verrou d'une application tuée en arrière-plan
    // bloquerait le lancement suivant, son numéro étant réutilisé hors de notre vue.
    Q_UNUSED(successor)
    Q_UNUSED(target)
    openJournal(data_);
    return true;
#else
    // Seul un verrou tenu par un autre arrête le lancement. Un disque plein ou un dossier
    // protégé empêchent aussi de l'écrire : la suite dira pourquoi, au lieu d'accuser une
    // fenêtre qui n'existe pas.
    if (!lock_.tryLock(0) && lock_.error() == QLockFile::LockFailedError) {
        if (!successor) {
            QLocalSocket other;
            other.connectToServer(serverName());
            if (other.waitForConnected(500) && other.waitForReadyRead(2000)) {
                other.write(target.toUtf8());
                other.disconnectFromServer();
                if (other.state() != QLocalSocket::UnconnectedState)
                    other.waitForDisconnected(2000);
                return false;
            }
        }
        if (!lock_.tryLock(successor ? 15000 : 6000) && lock_.error() == QLockFile::LockFailedError) {
            kind_ = "running";
            return false;
        }
    }
    owned_ = true;
    QLocalServer::removeServer(serverName());
    server_.setSocketOptions(QLocalServer::UserAccessOption);
    server_.listen(serverName());
    openJournal(data_);
    QFile file(marker());
    if (file.open(QIODevice::ReadOnly))
        crashes_ = file.readAll().trimmed().toInt();
    file.close();
    if (file.open(QIODevice::WriteOnly))
        file.write(QByteArray::number(crashes_ + 1));
    return true;
#endif
}
void Startup::settled() {
    QFile::remove(marker());
}
QString Startup::copies() const {
    qint64 bytes = 0;
    const auto folders = automaticCopies(data_);
    for (qsizetype i = 1; i < folders.size(); ++i) // la plus récente reste
        for (QDirIterator it(folders[i].absoluteFilePath(), QDir::Files); it.hasNext();)
            bytes += QFileInfo(it.next()).size();
    return bytes ? QLocale().formattedDataSize(bytes) : QString();
}
void Startup::freeSpace() {
    const auto folders = automaticCopies(data_);
    for (qsizetype i = 1; i < folders.size(); ++i)
        QDir(folders[i].absoluteFilePath()).removeRecursively();
    emit copiesChanged();
}
void Startup::openFolder() const {
    QDesktopServices::openUrl(QUrl::fromLocalFile(data_));
}
void Startup::retry() {
    retry_ = true;
    QCoreApplication::exit(0);
}
bool Startup::explain(const QString &error) {
    if (kind_ != "running") {
        const auto room = QStorageInfo(data_).bytesAvailable();
        kind_ = room >= 0 && room < 64 * 1024 * 1024 ? "space" : "error";
    }
    detail_ = error;
    if (!error.isEmpty())
        qCritical().noquote() << "Trait64 :" << error;
    retry_ = false;
    UiTranslator translator;
    translator.setLanguage(QSettings().value("language", "auto").toString());
    detail_ = translator.display(error);
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"startup", QVariant::fromValue<QObject *>(this)}});
    engine.load(QUrl("qrc:/ui/StartupProblem.qml"));
    if (engine.rootObjects().isEmpty()) {
        // Même cette fenêtre ne s'ouvre pas : celle du bureau, s'il en a une.
        const auto text = detail_.isEmpty() ? translator.display("Trait64 est encore ouvert") : detail_;
        const std::pair<const char *, QStringList> tools[]{{"kdialog", {"--title", "Trait64", "--error", text}},
                                                           {"zenity", {"--error", "--title=Trait64", "--no-markup", "--text=" + text}},
                                                           {"xmessage", {"-center", text}},
                                                           {"notify-send", {"Trait64", text}}};
        for (const auto &[tool, arguments] : tools)
            if (QProcess::execute(tool, arguments) >= 0)
                break;
        return false;
    }
    QGuiApplication::exec();
    if (retry_ && kind_ == "running")
        kind_.clear();
    return retry_;
}
void limitShutdown(int ms) {
    std::thread([ms] {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
        std::_Exit(0);
    }).detach();
}
} // namespace t64
