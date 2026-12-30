// SPDX-License-Identifier: AGPL-3.0-or-later
#include "remotefolder.h"
#include <QEventLoop>
#include <QFile>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSslConfiguration>
#include <QSslSocket>
#include <memory>

namespace t64 {
namespace {
constexpr int patience = 30000;
constexpr qint64 largest = 512ll << 20; // un paquet de synchronisation reste bien en dessous

bool nearby(const QString &host) {
    const QHostAddress address(host);
    if (!address.isNull()) {
        if (address.isLoopback() || address.isLinkLocal() || address.isUniqueLocalUnicast())
            return true;
        for (const auto *range : {"10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16"})
            if (address.isInSubnet(QHostAddress::parseSubnet(range)))
                return true;
        return false;
    }
    return host == "localhost" || host.endsWith(".local", Qt::CaseInsensitive) || !host.contains('.');
}

// Le dialogue FTP : une commande, une réponse dont le premier nombre dit le sort.
class FtpSession {
  public:
    FtpSession(const QUrl &url, bool secure) : secure_(secure) {
        control_.connectToHost(url.host(), quint16(url.port(21)));
        if (!control_.waitForConnected(patience))
            throw QString("Serveur FTP injoignable : " + control_.errorString());
        expect(2);
        if (!secure_)
            return;
        ask("AUTH TLS", 2);
        control_.startClientEncryption();
        if (!control_.waitForEncrypted(patience))
            throw QString("Le serveur FTP n’a pas pu chiffrer la liaison : " + control_.errorString());
    }
    int ask(const QByteArray &command, int wanted = 0) {
        if (command.contains('\r') || command.contains('\n'))
            throw QString("Adresse ou identifiant FTP invalide.");
        control_.write(command + "\r\n");
        return expect(wanted);
    }
    const QString &answer() const { return answer_; }
    void login(const QString &user, const QString &password) {
        const int code = ask("USER " + (user.isEmpty() ? QByteArray("anonymous") : user.toUtf8()));
        if (code / 100 == 3 ? ask("PASS " + password.toUtf8()) / 100 != 2 : code / 100 != 2)
            throw QString("Le serveur FTP refuse cet identifiant ou ce mot de passe.");
        if (secure_) {
            ask("PBSZ 0", 2);
            ask("PROT P", 2);
        }
        ask("TYPE I", 2);
    }
    // La seconde liaison, celle du fichier ; le serveur dit sur quel port l'ouvrir.
    std::unique_ptr<QSslSocket> channel() {
        static const QRegularExpression extended("\\(\\|\\|\\|(\\d+)\\|\\)"), classic("(\\d+),(\\d+),(\\d+),(\\d+),(\\d+),(\\d+)");
        int port = 0;
        if (ask("EPSV") / 100 == 2)
            port = extended.match(answer_).captured(1).toInt();
        if (!port && ask("PASV") / 100 == 2) {
            const auto found = classic.match(answer_);
            port = found.captured(5).toInt() * 256 + found.captured(6).toInt();
        }
        if (port <= 0 || port > 65535)
            throw QString("Le serveur FTP n’ouvre pas de canal de données.");
        auto data = std::make_unique<QSslSocket>();
        // Toujours vers le même serveur, quelle que soit l'adresse qu'il annonce.
        data->connectToHost(control_.peerAddress().toString(), quint16(port));
        if (!data->waitForConnected(patience))
            throw QString("Canal de données FTP injoignable : " + data->errorString());
        return data;
    }
    void protect(QSslSocket &data, const QString &host) {
        if (!secure_)
            return;
        // Beaucoup de serveurs veulent la même session TLS sur les deux liaisons.
        auto config = control_.sslConfiguration();
        config.setSslOption(QSsl::SslOptionDisableSessionPersistence, false);
        data.setSslConfiguration(config);
        data.setPeerVerifyName(host);
        data.startClientEncryption();
        if (!data.waitForEncrypted(patience))
            throw QString("Le canal de données FTP n’a pas pu être chiffré : " + data.errorString());
    }
    int expect(int wanted) {
        // Une réponse longue commence par « 230- » et finit par « 230 ».
        QByteArray code;
        for (;;) {
            while (!control_.canReadLine())
                if (!control_.waitForReadyRead(patience))
                    throw QString("Le serveur FTP ne répond plus.");
            const auto line = control_.readLine(4096).trimmed();
            if (code.isEmpty())
                code = line.left(3);
            answer_ = QString::fromUtf8(line);
            if (line.startsWith(code) && line.mid(3, 1) != "-")
                break;
        }
        const int number = code.toInt();
        if (wanted && number / 100 != wanted)
            throw QString("Réponse inattendue du serveur FTP : " + answer_);
        return number;
    }

  private:
    QSslSocket control_;
    bool secure_;
    QString answer_;
};
} // namespace

RemoteFolder::RemoteFolder(const QUrl &url, const QString &user, const QString &password)
    : url_(url), user_(user), password_(password) {}

bool RemoteFolder::isRemote(const QString &text) {
    static const QRegularExpression scheme("^(https?|ftps?)://", QRegularExpression::CaseInsensitiveOption);
    return scheme.match(text.trimmed()).hasMatch();
}

QUrl RemoteFolder::checked(const QString &text, QString *error) {
    QUrl url(text.trimmed(), QUrl::StrictMode);
    if (!isRemote(text) || !url.isValid() || url.host().isEmpty()) {
        *error = "Adresse de serveur invalide : elle commence par https://, ftps:// ou ftp://.";
        return {};
    }
    if (url.scheme() == "http" && !nearby(url.host())) {
        *error = "Utilisez https:// : en http, votre mot de passe voyagerait en clair sur Internet.";
        return {};
    }
    url.setUserInfo({}); // les identifiants se tapent à part et ne traînent pas dans l'adresse
    url.setQuery(QString());
    url.setFragment({});
    if (!url.path().endsWith('/'))
        url.setPath(url.path() + "/");
    return url;
}

QString RemoteFolder::download(const QString &name, const QString &path, bool *found) {
    *found = false;
    if (url_.scheme().startsWith("ftp"))
        return ftp(name, path, false, found);
    QNetworkAccessManager network;
    QNetworkRequest request(url_.resolved(QUrl(name)));
    request.setTransferTimeout(patience);
    request.setRawHeader("User-Agent", "Trait64-sync/1.0");
    request.setRawHeader("Authorization", "Basic " + (user_ + ":" + password_).toUtf8().toBase64());
    // Une redirection emporterait le mot de passe ailleurs : seulement vers la même origine.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    std::unique_ptr<QNetworkReply> reply(network.get(request));
    QObject::connect(reply.get(), &QNetworkReply::downloadProgress, reply.get(), [&](qint64 received, qint64) {
        if (received > largest)
            reply->abort();
    });
    QEventLoop wait;
    QObject::connect(reply.get(), &QNetworkReply::finished, &wait, &QEventLoop::quit);
    wait.exec();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    known_ = true;
    existed_ = false;
    if (status == 404)
        return {};
    if (status == 401 || status == 403)
        return "Le serveur refuse cet identifiant ou ce mot de passe.";
    if (reply->error() != QNetworkReply::NoError || status != 200)
        return "Serveur injoignable : " + reply->errorString();
    version_ = reply->rawHeader("ETag");
    existed_ = *found = true;
    QSaveFile file(path);
    const auto bytes = reply->readAll();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return file.errorString();
    return {};
}

QString RemoteFolder::upload(const QString &path, const QString &name) {
    if (url_.scheme().startsWith("ftp"))
        return ftp(name, path, true, nullptr);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return file.errorString();
    QNetworkAccessManager network;
    QEventLoop wait;
    // Le dossier peut ne pas exister encore ; s'il existe, le serveur répond 405 et l'on continue.
    for (const bool folder : {true, false}) {
        if (folder && existed_)
            continue;
        QNetworkRequest request(folder ? url_ : url_.resolved(QUrl(name)));
        request.setTransferTimeout(patience);
        request.setRawHeader("User-Agent", "Trait64-sync/1.0");
        request.setRawHeader("Authorization", "Basic " + (user_ + ":" + password_).toUtf8().toBase64());
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
        if (!folder) {
            request.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
            if (existed_ && !version_.isEmpty() && !version_.startsWith("W/"))
                request.setRawHeader("If-Match", version_);
            else if (known_ && !existed_)
                request.setRawHeader("If-None-Match", "*");
        }
        std::unique_ptr<QNetworkReply> reply(folder ? network.sendCustomRequest(request, "MKCOL") : network.put(request, &file));
        QObject::connect(reply.get(), &QNetworkReply::finished, &wait, &QEventLoop::quit);
        wait.exec();
        if (folder)
            continue;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 412)
            return "Un autre appareil vient de déposer son paquet : relancez la synchronisation.";
        if (status == 401 || status == 403)
            return "Le serveur refuse d’écrire dans ce dossier.";
        if (reply->error() != QNetworkReply::NoError || status < 200 || status > 299)
            return "Envoi impossible : " + reply->errorString();
    }
    return {};
}

QString RemoteFolder::ftp(const QString &name, const QString &path, bool sending, bool *found) {
    try {
        FtpSession session(url_, url_.scheme() == "ftps");
        session.login(user_, password_);
        // Le chemin de l'adresse part du dossier d'accueil, comme dans un navigateur.
        for (const auto &part : url_.path().split('/', Qt::SkipEmptyParts))
            if (session.ask("CWD " + part.toUtf8()) / 100 != 2) {
                if (!sending)
                    return {}; // dossier absent : rien à reprendre encore
                session.ask("MKD " + part.toUtf8(), 2);
                session.ask("CWD " + part.toUtf8(), 2);
            }
        const auto file = name.toUtf8(), draft = file + ".tmp";
        auto data = session.channel();
        const int code = session.ask(sending ? "STOR " + draft : "RETR " + file);
        if (code / 100 != 1) {
            if (!sending && code == 550)
                return {};
            return "Transfert FTP refusé : " + session.answer();
        }
        session.protect(*data, url_.host());
        if (sending) {
            QFile local(path);
            if (!local.open(QIODevice::ReadOnly))
                return local.errorString();
            while (!local.atEnd()) {
                data->write(local.read(1 << 16));
                while (data->bytesToWrite())
                    if (!data->waitForBytesWritten(patience))
                        return "Envoi FTP interrompu : " + data->errorString();
            }
            data->disconnectFromHost();
            if (data->state() != QAbstractSocket::UnconnectedState)
                data->waitForDisconnected(patience);
            session.expect(2);
            // Renommé une fois complet : l'autre appareil ne lit jamais un demi-paquet.
            // Certains serveurs refusent d'écraser : on n'efface l'ancien que dans ce cas.
            session.ask("RNFR " + draft, 3);
            if (session.ask("RNTO " + file) / 100 != 2) {
                session.ask("DELE " + file);
                session.ask("RNFR " + draft, 3);
                session.ask("RNTO " + file, 2);
            }
        } else {
            QByteArray bytes;
            for (;;) {
                bytes += data->readAll();
                if (bytes.size() > largest)
                    return "Paquet de synchronisation démesuré.";
                if (data->state() == QAbstractSocket::UnconnectedState && !data->bytesAvailable())
                    break;
                if (!data->waitForReadyRead(patience) && data->state() == QAbstractSocket::ConnectedState)
                    return "Réception FTP interrompue.";
            }
            session.expect(2); // 226 : le serveur confirme que tout est parti
            QSaveFile local(path);
            if (!local.open(QIODevice::WriteOnly) || local.write(bytes) != bytes.size() || !local.commit())
                return local.errorString();
            *found = true;
        }
        session.ask("QUIT");
        return {};
    } catch (const QString &error) {
        return error;
    }
}
} // namespace t64
