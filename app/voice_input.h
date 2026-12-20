// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QCryptographicHash>
#include <QLibrary>
#include <atomic>
#include <memory>
#include <thread>

namespace t64 {
// Saisie vocale hors ligne avec Vosk. Rien n'est livré avec Trait64 : la bibliothèque
// (7 à 15 Mo) et un petit modèle de langue (40 Mo, français ou anglais) se téléchargent
// au premier usage, vérifiés par leur empreinte SHA-256. Le son ne quitte jamais la
// machine : la reconnaissance se fait sur place, limitée au vocabulaire des échecs.
class VoiceInput : public QObject {
    Q_OBJECT
    // "unsupported", "missing", "downloading", "ready", "listening"
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(int progress READ progress NOTIFY changed)
  public:
    explicit VoiceInput(const QString &root, QObject *parent = nullptr);
    ~VoiceInput() override;
    QString state() const;
    int progress() const { return progress_; }
    // Le modèle utilisé : le français pour le français, l'anglais pour toute autre langue.
    static QString modelLanguage(const QString &language);
    bool installed(const QString &language) const;
    void install(const QString &language);
    bool start(const QString &language, const QString &grammar);
    void stop();

  signals:
    void changed();
    void heard(const QString &text);
    void failed(const QString &reason);

  private:
    struct Part {
        QString url, sha256, folder;
    };
    QList<Part> parts(const QString &language) const;
    bool done(const Part &part) const;
    void next();
    void finishPart();
    bool loadLibrary();
    void fail(const QString &reason);

    QString root_;
    QList<Part> queue_;
    QNetworkAccessManager network_;
    QPointer<QNetworkReply> reply_;
    std::unique_ptr<QFile> file_;
    std::unique_ptr<QCryptographicHash> hash_;
    bool downloading_ = false;
    int progress_ = 0;
    QLibrary library_;
    std::thread listener_;
    std::atomic_bool listening_{false};
    void *model_ = nullptr;
    QString modelFolder_;
};
} // namespace t64
