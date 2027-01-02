// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QDate>
#include <QElapsedTimer>
#include <QFile>
#include <QFutureWatcher>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QTemporaryDir>
#include <QTimer>
#include <QVariantList>
#include <atomic>
#include <memory>

namespace t64 {
class Content : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList catalog READ catalog NOTIFY catalogChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QVariantMap active READ active NOTIFY changed)
    Q_PROPERTY(qint64 received READ received NOTIFY changed)
    Q_PROPERTY(qint64 total READ total NOTIFY changed)
  public:
    explicit Content(const QString &root, QObject *parent = nullptr);
    ~Content() override;
    // Les essais y branchent un serveur local.
    void setNetwork(std::unique_ptr<QNetworkAccessManager> network) { network_ = std::move(network); retryPause_ = 20; }
    QVariantList catalog() const;
    bool busy() const { return busy_; }
    QString status() const { return status_; }
    QVariantMap active() const { return active_; }
    qint64 received() const { return received_; }
    qint64 total() const { return total_; }
    // `onlyMissing` : ne reprend que les fichiers parus depuis le dernier import de cette base.
    Q_INVOKABLE void install(const QString &id, bool onlyMissing = false);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void useInstalled(const QString &id);
    Q_INVOKABLE void remove(const QString &id);
    static bool allowedUrl(const QUrl &url, bool engine);
    static bool compatible(const QVariantMap &entry);
    // Une base qui paraît par morceaux (un fichier par mois ou par semaine) se décrit par sa
    // « série » : les adresses, le titre et la version se déduisent de la date du jour, et
    // une entrée « par année » en donne une par année parue.
    static QVariantList expand(const QVariantList &entries, const QDate &today);
    // L'import d'une base est allé au bout : sa version servira à n'en reprendre que la suite.
    void markImported(const QString &id, const QString &version);
    void reportImport(const QString &text) {
        status_ = text;
        emit changed();
    }
    // Also used by offline package-validation tests. Never runs downloaded code.
    static QVariantMap installPackage(const QVariantMap &entry, const QString &file, const QString &root,
                                      const std::shared_ptr<std::atomic_bool> &cancel);
  signals:
    void changed();
    void catalogChanged();
    void ready(const QString &path, const QVariantMap &entry);
    void aboutToRemove(const QString &path);


  private:
    QString root_, status_;
    QVariantList entries_;
    mutable QVariantList catalog_; // vidée dès qu'un contenu arrive ou s'en va
    QVariantMap active_;
    bool busy_ = false;
    qint64 received_ = 0, total_ = 0;
    int redirects_ = 0;
    QStringList pending_; // adresses restantes d'un contenu en plusieurs parties
    QElapsedTimer progressTimer_;
    std::unique_ptr<QNetworkAccessManager> network_ = std::make_unique<QNetworkAccessManager>();
    // Une coupure ne perd rien : on reprend où l'on en était.
    QTimer retry_;
    QByteArray validator_;    // ETag ou date du fichier : on ne recolle pas deux versions
    qint64 partStart_ = 0;    // où commence la partie en cours dans son fichier
    qint64 lastReceived_ = 0; // le compteur au dernier essai, pour voir s'il avance
    int tries_ = 0;
    int retryPause_ = 2000;
    QUrl origin_; // l'adresse du catalogue, avant redirection
    QPointer<QNetworkReply> reply_;
    std::unique_ptr<QTemporaryDir> temporary_;
    std::unique_ptr<QFile> file_;
    std::shared_ptr<std::atomic_bool> canceled_;
    QFutureWatcher<QVariantMap> worker_;
    QVariantMap entry(const QString &id) const;
    QVariantMap receipt(const QString &id) const;
    QString receiptPath(const QString &id) const;
    QString importedVersion(const QString &id) const;
    void request(const QUrl &url);
    bool retryLater(const QUrl &url);
    void fail(const QString &reason);
};
} // namespace t64
