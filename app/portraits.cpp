// SPDX-License-Identifier: AGPL-3.0-or-later
// Les visages à côté de l'échiquier. L'image choisie pour un joueur passe avant tout, puis celle
// du profil auquel ce nom appartient, puis une photo libre de Wikimedia Commons. La recherche se
// fait dans l'index livré : seule l'image retenue est demandée au réseau, une fois, avec l'accord
// de l'utilisateur (réglage « portraitsOnline », ou le bouton de la fiche du joueur).
#include "controller.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>

namespace {
QString keyOf(const QString &name) { return name.simplified().toCaseFolded(); }
QString digest(const QString &file) {
    return QString::fromLatin1(QCryptographicHash::hash(file.toUtf8(), QCryptographicHash::Sha1).toHex().left(20));
}
} // namespace

const t64::PortraitIndex &Controller::portraitIndex() const {
    if (!portraitIndex_) {
        QFile table(":/assets/names/portraits.tsv");
        portraitIndex_ = std::make_unique<t64::PortraitIndex>(table.open(QIODevice::ReadOnly) ? table.readAll() : QByteArray());
    }
    return *portraitIndex_;
}

QString Controller::webPortrait(const QString &file) const { return dataPath_ + "/avatars/web-" + digest(file) + ".png"; }

QVariantMap Controller::portrait(const QString &name, int elo, const QString &fideId, int year) const {
    const auto key = keyOf(name);
    if (key.isEmpty())
        return {};
    QVariantMap out{{"name", name}};
    // On garde le nom du fichier et non son chemin : le dossier de données peut déménager.
    if (const auto own = settings_.value("playerPhotos").toMap()[key].toString(); !own.isEmpty())
        if (const auto path = dataPath_ + "/avatars/" + own; QFileInfo::exists(path)) {
            out["photo"] = path;
            out["own"] = true;
            return out;
        }
    const auto known = profiles();
    for (int i = 0; i < known.size(); ++i)
        if (const auto photo = known[i].toMap()["photo"].toString();
            !photo.isEmpty() && profileNames(i).contains(name.simplified(), Qt::CaseInsensitive)) {
            out["photo"] = photo;
            return out;
        }
    const auto file = portraitIndex().find({name, fideId, elo, year});
    if (file.isEmpty())
        return out;
    if (const auto path = webPortrait(file); QFileInfo::exists(path)) {
        out["photo"] = path;
        out["credit"] = settings_.value("portraitCredits").toMap()[digest(file)].toString();
        out["page"] = t64::PortraitLoader::pageUrl(file).toString(QUrl::FullyEncoded);
    } else {
        out["findable"] = true;
        out["searching"] = portraitsAsked_.value(file);
    }
    return out;
}

void Controller::portraitsMoved() {
    portraitsKey_.clear();
    refreshPortraits();
}

// Appelée à chaque coup : tant que les joueurs sont les mêmes, elle ne fait rien.
void Controller::refreshPortraits() {
    const auto tag = [this](const char *key) {
        const auto found = game_.tags.find(key);
        return found == game_.tags.end() ? QString() : QString::fromStdString(found->second);
    };
    const QStringList about{tag("White"), tag("Black"),       tag("WhiteElo"),    tag("BlackElo"),
                            tag("Date"),  tag("WhiteFideId"), tag("BlackFideId"), settings_.value("portraitsOnline").toString()};
    const auto key = about.join('\n');
    if (key == portraitsKey_)
        return;
    portraitsKey_ = key;
    const int year = about[4].left(4).toInt();
    QVariantMap both;
    for (const int side : {0, 1}) {
        const auto &name = about[side];
        if (name.isEmpty() || name == "?" || name == "Blancs" || name == "Noirs")
            continue;
        const int elo = about[2 + side].toInt();
        const auto &fide = about[5 + side];
        if (settings_.value("portraitsOnline", false).toBool() && settings_.value("boardPortraits", true).toBool())
            if (portrait(name, elo, fide, year)["findable"].toBool())
                loadPortrait(portraitIndex().find({name, fide, elo, year}));
        both[side ? "black" : "white"] = portrait(name, elo, fide, year);
    }
    if (both != portraits_)
        portraits_ = both;
    emit portraitsChanged();
}

void Controller::fetchPortrait(const QString &name, int elo, const QString &fideId, int year) {
    const auto file = portraitIndex().find({name, fideId, elo, year});
    if (file.isEmpty())
        return;
    portraitsAsked_.remove(file); // un clic relance une demande qui a échoué
    loadPortrait(file);
    emit portraitsChanged();
}

void Controller::loadPortrait(const QString &file) {
    if (portraitsAsked_.contains(file))
        return;
    portraitsAsked_[file] = true;
    if (!portraitLoader_) {
        portraitLoader_ = new t64::PortraitLoader(this);
        connect(portraitLoader_, &t64::PortraitLoader::image, this, [this](const QString &found, const QByteArray &bytes) {
            portraitsAsked_[found] = false;
            const auto picture = QImage::fromData(bytes);
            QDir().mkpath(dataPath_ + "/avatars");
            if (!picture.isNull() && picture.scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(webPortrait(found), "PNG"))
                portraitsMoved();
            else
                emit portraitsChanged();
        });
        connect(portraitLoader_, &t64::PortraitLoader::credit, this, [this](const QString &found, const QString &text) {
            auto credits = settings_.value("portraitCredits").toMap();
            credits[digest(found)] = text;
            settings_.setValue("portraitCredits", credits);
            portraitsMoved();
        });
        // Sans réseau, les initiales restent : inutile d'interrompre qui que ce soit.
        connect(portraitLoader_, &t64::PortraitLoader::failed, this, [this](const QString &lost) {
            portraitsAsked_[lost] = false;
            emit portraitsChanged();
        });
    }
    portraitLoader_->fetch(file);
}

void Controller::setPlayerPhoto(const QString &name, const QString &url) {
    try {
        const auto key = keyOf(name);
        if (key.isEmpty())
            return;
        auto photos = settings_.value("playerPhotos").toMap();
        const auto previous = photos.take(key).toString();
        if (!url.trimmed().isEmpty())
            photos[key] = QFileInfo(keepPortrait(localPath(url))).fileName();
        if (!previous.isEmpty())
            QFile::remove(dataPath_ + "/avatars/" + previous);
        settings_.setValue("playerPhotos", photos);
        portraitsMoved();
        emit message(url.trimmed().isEmpty() ? tr("Portrait retiré.") : tr("Portrait enregistré."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
