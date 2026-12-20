// SPDX-License-Identifier: AGPL-3.0-or-later
#include "voice_input.h"
#include "sounds.h"
#include "unpack.h"
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSysInfo>
#include <QtConcurrent>

namespace t64 {
namespace {
using ModelNew = void *(*)(const char *);
using ModelFree = void (*)(void *);
using RecognizerNew = void *(*)(void *, float, const char *);
using Accept = int (*)(void *, const char *, int);
using Result = const char *(*)(void *);
using RecognizerFree = void (*)(void *);
using LogLevel = void (*)(int);

constexpr int sampleRate = 16000;
const QString version = QStringLiteral("0.3.45");

QString libraryFile() {
#ifdef Q_OS_WIN
    return "libvosk.dll";
#elif defined(Q_OS_MACOS)
    return "libvosk.dylib";
#else
    return "libvosk.so";
#endif
}
} // namespace

VoiceInput::VoiceInput(const QString &root, QObject *parent) : QObject(parent), root_(root) {}

VoiceInput::~VoiceInput() {
    stop();
    if (model_ && library_.isLoaded())
        reinterpret_cast<ModelFree>(library_.resolve("vosk_model_free"))(model_);
}

QString VoiceInput::modelLanguage(const QString &language) { return language.startsWith("fr") ? "fr" : "en"; }

// Les archives officielles de Vosk, figées par leur empreinte : un fichier modifié en route
// ou sur le serveur est refusé avant d'être ouvert.
QList<VoiceInput::Part> VoiceInput::parts(const QString &language) const {
    QList<Part> list;
    const auto release = "https://github.com/alphacep/vosk-api/releases/download/v";
    const auto arch = QSysInfo::currentCpuArchitecture();
#ifdef Q_OS_WIN
    if (arch == "x86_64")
        list << Part{release + version + "/vosk-win64-" + version + ".zip",
                     "f1dcc9cca460630f81ea8f71794f69c80bed6556d2a4e6237b5785e1d2dff34b", "lib"};
#elif defined(Q_OS_MACOS)
    // Une bibliothèque universelle (Intel et Apple Silicon), dernière publiée pour macOS.
    list << Part{QString(release) + "0.3.42/vosk-osx-0.3.42.zip",
                 "65395f196c9d0583d79949142b25560acaf9c295f36284e18433097f3adb0ea1", "lib"};
#else
    if (arch == "x86_64")
        list << Part{release + version + "/vosk-linux-x86_64-" + version + ".zip",
                     "bbdc8ed85c43979f6443142889770ea95cbfbc56cffb5c5dcd73afa875c5fbb2", "lib"};
    else if (arch == "arm64")
        list << Part{release + version + "/vosk-linux-aarch64-" + version + ".zip",
                     "45e95d37755deb07568e79497d7feba8c03aee5a9e071df29961aa023fd94541", "lib"};
#endif
    if (list.isEmpty())
        return list;
    if (modelLanguage(language) == "fr")
        list << Part{"https://alphacephei.com/vosk/models/vosk-model-small-fr-0.22.zip",
                     "cabf6180e177eb9b3a9a9d43a437bd5e549f3a7d09525e5d69a3fed787be12ad", "model-fr"};
    else
        list << Part{"https://alphacephei.com/vosk/models/vosk-model-small-en-us-0.15.zip",
                     "30f26242c4eb449f948e42cb302dd7a686cb29a3423a8367f99ff41780942498", "model-en"};
    return list;
}

// Un dossier fini porte l'empreinte de son archive : une nouvelle version le remplace.
bool VoiceInput::done(const Part &part) const {
    QFile stamp(root_ + '/' + part.folder + "/.sha256");
    return stamp.open(QIODevice::ReadOnly) && stamp.readAll() == part.sha256.toLatin1();
}

QString VoiceInput::state() const {
    if (listening_)
        return "listening";
    if (downloading_)
        return "downloading";
    return parts("fr").isEmpty() ? "unsupported" : "ready";
}

bool VoiceInput::installed(const QString &language) const {
    const auto list = parts(language);
    return !list.isEmpty() && std::all_of(list.begin(), list.end(), [this](const Part &p) { return done(p); });
}

void VoiceInput::install(const QString &language) {
    if (downloading_)
        return;
    queue_.clear();
    for (const auto &part : parts(language))
        if (!done(part))
            queue_ << part;
    downloading_ = true;
    progress_ = 0;
    emit changed();
    next();
}

void VoiceInput::next() {
    if (queue_.isEmpty()) {
        downloading_ = false;
        emit changed();
        return;
    }
    QDir().mkpath(root_);
    file_ = std::make_unique<QFile>(root_ + "/download.part");
    if (!file_->open(QIODevice::WriteOnly | QIODevice::Truncate))
        return fail(file_->errorString());
    hash_ = std::make_unique<QCryptographicHash>(QCryptographicHash::Sha256);
    QNetworkRequest request{QUrl(queue_.first().url)};
    request.setRawHeader("User-Agent", "Trait64 (https://github.com/SimzyGit/Trait64)");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(60000);
    reply_ = network_.get(request);
    connect(reply_, &QNetworkReply::readyRead, this, [this] {
        const auto bytes = reply_->readAll();
        hash_->addData(bytes);
        file_->write(bytes);
    });
    connect(reply_, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
        if (total > 0 && int(received * 100 / total) != progress_) {
            progress_ = int(received * 100 / total);
            emit changed();
        }
    });
    connect(reply_, &QNetworkReply::finished, this, &VoiceInput::finishPart);
}

void VoiceInput::finishPart() {
    reply_->deleteLater();
    const auto bytes = reply_->readAll();
    hash_->addData(bytes);
    file_->write(bytes);
    file_->close();
    if (reply_->error() != QNetworkReply::NoError)
        return fail(reply_->errorString());
    const auto part = queue_.first();
    if (hash_->result().toHex() != part.sha256.toLatin1())
        return fail(tr("Le fichier téléchargé ne correspond pas à son empreinte."));
    const auto archive = file_->fileName();
    const auto folder = root_ + '/' + part.folder;
    // Dépliée hors du fil de l'interface : le modèle pèse une soixantaine de mégaoctets.
    QtConcurrent::run([archive, folder, part] {
        QDir(folder).removeRecursively();
        auto error = extractZipFolder(archive, folder, 300LL * 1024 * 1024);
        QFile::remove(archive);
        QFile stamp(folder + "/.sha256");
        if (error.isEmpty() && !(stamp.open(QIODevice::WriteOnly) && stamp.write(part.sha256.toLatin1()) > 0))
            error = stamp.errorString();
        return error;
    }).then(this, [this](const QString &error) {
        if (!error.isEmpty())
            return fail(error);
        queue_.removeFirst();
        next();
    });
}

void VoiceInput::fail(const QString &reason) {
    downloading_ = false;
    queue_.clear();
    if (file_)
        file_->remove();
    emit changed();
    emit failed(reason);
}

bool VoiceInput::loadLibrary() {
    if (library_.isLoaded())
        return true;
    const auto folder = root_ + "/lib/";
#ifdef Q_OS_WIN
    // Les dépendances d'abord : Windows ne les cherche pas à côté d'une DLL chargée par chemin.
    for (const auto *name : {"libwinpthread-1.dll", "libgcc_s_seh-1.dll", "libstdc++-6.dll"}) {
        QLibrary dependency(folder + name);
        dependency.load();
    }
#endif
    library_.setFileName(folder + libraryFile());
    if (!library_.load())
        return false;
    if (auto level = reinterpret_cast<LogLevel>(library_.resolve("vosk_set_log_level")))
        level(-1);
    return true;
}

bool VoiceInput::start(const QString &language, const QString &grammar) {
    stop();
    if (!installed(language) || !loadLibrary()) {
        emit failed(tr("La saisie vocale n’est pas installée."));
        return false;
    }
    const auto modelNew = reinterpret_cast<ModelNew>(library_.resolve("vosk_model_new"));
    const auto modelFree = reinterpret_cast<ModelFree>(library_.resolve("vosk_model_free"));
    const auto recognizerNew = reinterpret_cast<RecognizerNew>(library_.resolve("vosk_recognizer_new_grm"));
    const auto accept = reinterpret_cast<Accept>(library_.resolve("vosk_recognizer_accept_waveform"));
    const auto result = reinterpret_cast<Result>(library_.resolve("vosk_recognizer_result"));
    const auto recognizerFree = reinterpret_cast<RecognizerFree>(library_.resolve("vosk_recognizer_free"));
    if (!modelNew || !modelFree || !recognizerNew || !accept || !result || !recognizerFree) {
        emit failed(tr("La bibliothèque Vosk est incomplète."));
        return false;
    }
    const auto folder = root_ + "/model-" + modelLanguage(language);
    listening_ = true;
    emit changed();
    listener_ = std::thread([=, this] {
        // Le modèle se charge une fois (une seconde environ) et reste prêt pour la suite.
        if (modelFolder_ != folder) {
            if (model_)
                modelFree(model_);
            model_ = modelNew(QFile::encodeName(folder).constData());
            modelFolder_ = model_ ? folder : QString();
        }
        void *recognizer = model_ ? recognizerNew(model_, float(sampleRate), grammar.toUtf8().constData()) : nullptr;
        const bool opened = recognizer && recordAudio(sampleRate, [&](const char *data, int size) {
            if (accept(recognizer, data, size) == 1) {
                const auto text = QJsonDocument::fromJson(result(recognizer)).object()["text"].toString().trimmed();
                if (!text.isEmpty() && text != "[unk]")
                    QMetaObject::invokeMethod(this, [this, text] { emit heard(text); }, Qt::QueuedConnection);
            }
            return listening_.load();
        });
        if (recognizer)
            recognizerFree(recognizer);
        if (!opened)
            QMetaObject::invokeMethod(
                this,
                [this, ready = model_ != nullptr] {
                    stop();
                    emit failed(ready ? tr("Aucun micro n’a pu être ouvert.") : tr("Le modèle vocal est illisible."));
                },
                Qt::QueuedConnection);
    });
    return true;
}

void VoiceInput::stop() {
    const bool was = listening_.exchange(false);
    if (listener_.joinable())
        listener_.join();
    if (was)
        emit changed();
}
} // namespace t64
