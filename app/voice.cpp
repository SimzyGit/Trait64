// SPDX-License-Identifier: AGPL-3.0-or-later
// La voix : les coups lus à voix haute, et joués à la voix.
#include "controller.h"
#include "voice.h"
#include <QGuiApplication>
#ifdef T64_HAVE_SPEECH
#include <QTextToSpeech>
#endif

void Controller::initVoice() {
    setupReader();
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
    // La voix de l'application sort des haut-parleurs et revient par le micro : ce n'est pas un coup.
    if (QDateTime::currentMSecsSinceEpoch() < deafUntil_)
        return;
    if (!dictated_.isEmpty()) {
        emit spokenAnswer(QString::fromStdString(t64::moveFromSpeech(t64::checkedBoard(dictated_.toStdString()), text.toStdString(),
                                                                     translator_->language().toStdString())),
                          text);
        return;
    }
    const auto uci = t64::moveFromSpeech(game_.boardAt(node_), text.toStdString(),
                                         translator_->language().toStdString(), game_.chess960);
    if (uci.empty()) {
        emit message(tr("Coup non compris : « %1 »").arg(text));
        if (voiceGame_)
            say(tr("Je n’ai pas compris ce coup."));
        return;
    }
    move(QString::fromStdString(uci));
}

void Controller::announceMove(const std::string &san) {
    say(QString::fromStdString(t64::spokenMove(san, translator_->language().toStdString())));
}

void Controller::say(const QString &text) {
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
    speech->say(text);
    deafUntil_ = QDateTime::currentMSecsSinceEpoch() + 700 + 75 * text.size();
#else
    Q_UNUSED(text);
#endif
}

// La position en mots, pour qui ne voit pas l'échiquier : les pièces de chaque camp de la
// plus forte au pion, leurs cases, puis le trait. Lue à voix haute et rendue au lecteur d'écran.
QString Controller::describePosition(bool speak) {
    const auto text = positionInWords(QString::fromStdString(game_.nodes[size_t(node_)].fen));
    if (speak)
        say(text);
    return text;
}
QString Controller::positionInWords(const QString &fen) const {
    const auto rows = fen.section(' ', 0, 0).split('/');
    QMap<QChar, QStringList> squares;
    for (int r = 0; r < rows.size(); ++r) {
        int file = 0;
        for (const QChar c : rows[r]) {
            if (c.isDigit()) {
                file += c.digitValue();
                continue;
            }
            squares[c] << QString(QChar('a' + file)) + QString::number(8 - r);
            ++file;
        }
    }
    const QList<std::pair<QChar, QString>> names{{'k', tr("roi")},     {'q', tr("dame")}, {'r', tr("tour")},
                                                 {'b', tr("fou")},     {'n', tr("cavalier")}, {'p', tr("pion")}};
    QStringList sides;
    for (const bool white : {true, false}) {
        QStringList parts;
        for (const auto &[code, name] : names) {
            auto list = squares.value(white ? code.toUpper() : code);
            std::sort(list.begin(), list.end());
            if (!list.isEmpty())
                parts << name + " " + list.join(", ");
        }
        sides << (white ? tr("Blancs : %1.") : tr("Noirs : %1.")).arg(parts.join(" ; "));
    }
    return sides.join(' ') + ' ' + (fen.section(' ', 1, 1) == "w" ? tr("Trait aux Blancs.") : tr("Trait aux Noirs."));
}
