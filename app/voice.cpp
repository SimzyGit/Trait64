// SPDX-License-Identifier: AGPL-3.0-or-later
// La voix : les coups lus à voix haute, et joués à la voix.
#include "controller.h"
#include "voice.h"
#include <QGuiApplication>
#ifdef T64_HAVE_SPEECH
#include <QTextToSpeech>
#endif

void Controller::initVoice() {
    voice_ = std::make_unique<t64::VoiceInput>(dataPath_ + "/voice");
    connect(voice_.get(), &t64::VoiceInput::heard, this, &Controller::playSpoken);
    connect(voice_.get(), &t64::VoiceInput::failed, this, [this](const QString &reason) { emit message(reason, true); });
    // Le téléchargement fini, on se met à écouter : c'est ce qu'on avait demandé.
    connect(voice_.get(), &t64::VoiceInput::changed, this, [this] {
        if (voice_->state() == "ready" && pendingVoice_ && voice_->installed(translator_->language())) {
            pendingVoice_ = false;
            emit message(tr("Saisie vocale prête : dites par exemple « cavalier f3 »."));
            toggleVoiceInput();
        }
    });
}

void Controller::toggleVoiceInput() {
    const auto language = translator_->language();
    if (voice_->state() == "listening") {
        voice_->stop();
        emit message(tr("Saisie vocale coupée."));
    } else if (voice_->state() == "unsupported") {
        emit message(tr("La saisie vocale n’existe pas pour ce système."), true);
    } else if (!voice_->installed(language)) {
        emit voiceDownloadNeeded();
    } else if (voice_->start(language, QString::fromStdString(t64::speechGrammar(language.toStdString())))) {
        emit message(tr("À l’écoute : annoncez votre coup."));
    }
}

void Controller::installVoice() {
    pendingVoice_ = true;
    emit message(tr("Téléchargement de la saisie vocale…"));
    voice_->install(translator_->language());
}

void Controller::playSpoken(const QString &text) {
    const auto uci = t64::moveFromSpeech(game_.boardAt(node_), text.toStdString(),
                                         translator_->language().toStdString(), game_.chess960);
    if (uci.empty()) {
        emit message(tr("Coup non compris : « %1 »").arg(text));
        return;
    }
    move(QString::fromStdString(uci));
}

void Controller::announceMove(const std::string &san) {
#ifdef T64_HAVE_SPEECH
    if (QGuiApplication::platformName() == "offscreen")
        return;
    if (!speech_)
        speech_ = std::make_unique<QTextToSpeech>();
    auto *speech = static_cast<QTextToSpeech *>(speech_.get());
    const auto language = translator_->language();
    if (speech->locale().name().left(2) != language)
        speech->setLocale(QLocale(language));
    // Un coup en chasse un autre : on ne laisse pas une file d'annonces en retard.
    speech->stop();
    speech->say(QString::fromStdString(t64::spokenMove(san, language.toStdString())));
#else
    Q_UNUSED(san);
#endif
}
