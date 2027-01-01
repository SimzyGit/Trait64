// SPDX-License-Identifier: AGPL-3.0-or-later
// Les commentaires que Lichess écrit tout seul dans ses PGN (« Mistake. Nf3 was best. ») : des
// phrases toujours pareilles, relues dans la langue du logiciel. Ce qu'un humain a écrit n'est
// pas touché, et le PGN garde son texte : seul l'affichage change.
#include "controller.h"
#include "move_notation.h"
#include "ui_translator.h"
#include <QRegularExpression>

QString Controller::readableComment(const QString &comment) const {
    if (comment.size() < 8 || translator_->language() == "en")
        return comment;
    auto text = comment;
    static const QRegularExpression verdict("\\b(Inaccuracy|Mistake|Blunder)\\. ([KQRBNa-hO][\\w=+#x-]*) was best\\.");
    for (auto found = verdict.match(text); found.hasMatch(); found = verdict.match(text, found.capturedStart() + 1)) {
        const auto kind = found.captured(1), move = t64::displaySan(found.captured(2).toStdString(), frenchNotation());
        const auto sentence = kind == "Inaccuracy" ? tr("Imprécision. Le meilleur coup était %1.")
                              : kind == "Mistake"  ? tr("Erreur. Le meilleur coup était %1.")
                                                   : tr("Gaffe. Le meilleur coup était %1.");
        text.replace(found.capturedStart(), found.capturedLength(), sentence.arg(move));
    }
    const std::pair<const char *, QString> phrases[]{
        {"Checkmate is now unavoidable.", tr("Le mat est désormais inévitable.")},
        {"Lost forced checkmate sequence.", tr("Un mat forcé a été laissé échapper.")},
        {"Not the best checkmate sequence.", tr("Il y avait un mat plus rapide.")},
        {"White resigns.", tr("Les Blancs abandonnent.")},
        {"Black resigns.", tr("Les Noirs abandonnent.")},
        {"White wins on time.", tr("Les Blancs gagnent au temps.")},
        {"Black wins on time.", tr("Les Noirs gagnent au temps.")},
        {"White wins by checkmate.", tr("Les Blancs gagnent par mat.")},
        {"Black wins by checkmate.", tr("Les Noirs gagnent par mat.")},
        {"White left the game.", tr("Les Blancs ont quitté la partie.")},
        {"Black left the game.", tr("Les Noirs ont quitté la partie.")},
        {"The game is a draw.", tr("La partie est nulle.")},
        {"Draw by stalemate.", tr("Nulle par pat.")}};
    for (const auto &[english, ours] : phrases)
        text.replace(QLatin1String(english), ours);
    return text;
}
