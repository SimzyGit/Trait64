// SPDX-License-Identifier: AGPL-3.0-or-later
#include "voice_call.h"
#include "sounds.h"
#include "voice_link.h"

namespace t64 {
namespace {
constexpr int voiceRate = 16000;
constexpr qsizetype tenth = voiceRate / 10 * 2, longest = 6 * tenth; // au-delà, le retard s'entendrait
} // namespace

VoiceCall::VoiceCall(QObject *parent) : QObject(parent), link_(new VoiceLink(this)) {
    connect(link_, &VoiceLink::addressesReady, this, [this] { emit announce(link_->addresses()); });
    connect(link_, &VoiceLink::connected, this, [this] {
        stage_ = "talking";
        openSound();
        emit changed();
    });
    connect(link_, &VoiceLink::heard, this, [this](const QByteArray &pcm) {
        const QMutexLocker lock(&mutex_);
        heard_ += pcm;
        if (heard_.size() > longest)
            heard_.remove(0, heard_.size() - 2 * tenth);
    });
    connect(link_, &VoiceLink::lost, this, [this] { end(tr("La conversation est terminée.")); });
    connect(link_, &VoiceLink::failed, this, [this] {
        end(tr("Aucun chemin direct entre vos deux réseaux : la voix ne passe pas. L’analyse partagée continue."));
    });
}

VoiceCall::~VoiceCall() {
    link_->disconnect(this);
    link_->stop();
    closeSound();
}

QVariantMap VoiceCall::state() const {
    return {{"stage", stage_}, {"muted", muted_.load()}, {"error", error_}, {"who", who_}};
}

void VoiceCall::call(const QString &invitation) {
    if (stage_ == "calling" || stage_ == "talking")
        return;
    error_.clear();
    if (!link_->start(invitation))
        return end(tr("Impossible d’ouvrir une connexion pour la voix."));
    stage_ = "calling";
    link_->meet(offered_); // l'autre appelait déjà
    emit changed();
}

void VoiceCall::signal(const QString &who, const QStringList &addresses) {
    if (addresses.isEmpty()) { // l'autre a raccroché avant la rencontre
        if (stage_ == "ringing")
            end({});
        return;
    }
    if (stage_ == "talking")
        return;
    who_ = who;
    offered_ = addresses;
    if (stage_ == "calling")
        link_->meet(addresses);
    else
        stage_ = "ringing";
    emit changed();
}

void VoiceCall::hangUp() {
    if (stage_ == "calling")
        emit announce({});
    end({});
}

void VoiceCall::mute(bool on) {
    muted_ = on;
    emit changed();
}

void VoiceCall::end(const QString &error) {
    link_->stop();
    closeSound();
    stage_.clear();
    offered_.clear();
    error_ = error;
    emit changed();
}

void VoiceCall::openSound() {
    closeSound();
    sounding_ = true;
    muted_ = false;
    microphone_ = std::thread([this] {
        const bool opened = recordAudio(voiceRate, [this](const char *data, int size) {
            if (!muted_)
                QMetaObject::invokeMethod(this, [this, pcm = QByteArray(data, size)] { link_->speak(pcm); }, Qt::QueuedConnection);
            return sounding_.load();
        });
        if (!opened)
            QMetaObject::invokeMethod(this, [this] {
                if (stage_ != "talking")
                    return;
                error_ = tr("Aucun micro n’a pu être ouvert : vous entendez l’autre, sans pouvoir lui parler.");
                emit changed();
            }, Qt::QueuedConnection);
    });
    speaker_ = std::thread([this] {
        bool flowing = false; // deux blocs d'avance avant de commencer, contre les hoquets du réseau
        playAudio(voiceRate, [this, &flowing](char *data, int size) {
            const QMutexLocker lock(&mutex_);
            flowing = heard_.size() >= (flowing ? 1 : 2 * tenth);
            const auto ready = flowing ? std::min<qsizetype>(size, heard_.size()) : 0;
            std::copy_n(heard_.constData(), ready, data);
            std::fill_n(data + ready, size - ready, 0);
            heard_.remove(0, ready);
            return sounding_.load();
        });
    });
}

void VoiceCall::closeSound() {
    sounding_ = false;
    for (auto *thread : {&microphone_, &speaker_})
        if (thread->joinable())
            thread->join();
    const QMutexLocker lock(&mutex_);
    heard_.clear();
}
} // namespace t64
