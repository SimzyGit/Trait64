// SPDX-License-Identifier: AGPL-3.0-or-later
// La prochaine ronde, les lignes des widgets du téléphone, et la saisie d'une partie à une main.
#include "controller.h"
#include "move_notation.h"
#include <QDateTime>
#include <QLocale>

namespace {
// « Demain, 14:00 », vu depuis ce jour-là.
QString roundDay(const QDate &from, const QDateTime &when) {
    const auto left = from.daysTo(when.date());
    const auto day = left <= 0   ? Controller::tr("Aujourd’hui")
                     : left == 1 ? Controller::tr("Demain")
                                 : QLocale().toString(when.date(), "dddd d MMMM");
    return day + ", " + QLocale().toString(when.time(), QLocale::ShortFormat);
}
} // namespace

QDateTime Controller::nextRoundTime() const {
    const auto when = QDateTime::fromString(settings_.value("nextRound").toMap()["when"].toString(), Qt::ISODate);
    // Une ronde dure : elle reste affichée six heures après son début.
    return when.isValid() && when.addSecs(6 * 3600) > QDateTime::currentDateTime() ? when : QDateTime();
}

QStringList Controller::nextRoundText() const {
    const auto when = nextRoundTime();
    if (!when.isValid())
        return {};
    const auto next = settings_.value("nextRound").toMap();
    QStringList detail{tr("Ronde %1").arg(next["round"].toInt())};
    if (const auto opponent = next["opponent"].toString(); !opponent.isEmpty())
        detail << opponent;
    if (const auto colour = next["colour"].toString(); !colour.isEmpty())
        detail << (colour == "white" ? tr("avec les Blancs") : tr("avec les Noirs"));
    if (const auto event = next["event"].toString(); !event.isEmpty())
        detail << event;
    return {roundDay(QDate::currentDate(), when), detail.join(" · ")};
}

// Une ligne par widget et par jour : « genre, jour, grand texte, détail ». Le téléphone n'ouvre
// pas la base, il cherche la ligne du jour ; « - » vaut pour tous.
QString Controller::glanceSnapshot() const {
    QStringList lines;
    const auto today = QDate::currentDate();
    if (const auto when = nextRoundTime(); when.isValid())
        for (auto day = today; day <= when.date() && lines.size() < 60; day = day.addDays(1))
            lines << QStringList{"round", day.toString(Qt::ISODate), roundDay(day, when), nextRoundText()[1]}.join('\t');
    try {
        auto day = today;
        for (const auto &due : db_->dueForecast(30)) {
            lines << QStringList{"cards", day.toString(Qt::ISODate), due.toString(), tr("cartes à réviser")}.join('\t');
            day = day.addDays(1);
        }
    } catch (const std::exception &e) {
        qWarning("glanceSnapshot : %s", e.what()); // base occupée : au prochain passage
    }
    const auto profiles = settings_.value("profiles").toList();
    const auto profile = profiles.isEmpty() ? QVariantMap() : profiles.first().toMap();
    const std::pair<const char *, QString> ratings[]{
        {"fideStandard", tr("FIDE, classique")}, {"fideRapid", tr("FIDE, rapide")}, {"fideBlitz", tr("FIDE, blitz")}};
    QString big, detail;
    for (const auto &[field, name] : ratings)
        if (const int elo = profile.value(field).toInt(); elo > 0) {
            if (big.isEmpty())
                big = QString::number(elo), detail = name;
            else
                detail += " · " + name + " " + QString::number(elo);
        }
    if (big.isEmpty())
        big = QString::number(puzzles()["rating"].toInt()), detail = tr("aux puzzles");
    lines << QStringList{"rating", "-", big, detail}.join('\t');
    return lines.join('\n');
}

QVariantMap Controller::roundSheet() const {
    const auto next = settings_.value("nextRound").toMap();
    const auto opponent = next["opponent"].toString();
    QVariantMap out{{"text", nextRoundText()}, {"opponent", opponent}, {"round", next["round"]}, {"event", next["event"]}, {"colour", next["colour"]}};
    if (opponent.isEmpty())
        return out;
    const auto file = opponentFile(opponent);
    out["notes"] = file["notes"];
    out["plan"] = file["planned"].toMap()["line"];
    try {
        const auto own = ownNames();
        if (!own.isEmpty())
            out["met"] = db_->meetings(own, db_->playerSpellings(opponent), 6);
    } catch (const std::exception &e) {
        qWarning("roundSheet : %s", e.what());
    }
    return out;
}

// La première carte due de chacun des quinze jours à venir : le widget la dessine sans ouvrir la base.
QString Controller::reviewSnapshot() const {
    QStringList lines;
    for (int ahead = 0; ahead < 15; ++ahead) {
        const auto day = QDate::currentDate().addDays(ahead).toString(Qt::ISODate);
        int due = 0;
        QString fen;
        for (const auto &row : cards_)
            if (const auto card = row.toMap(); card["due"].toString() <= day && ++due == 1)
                fen = card["fen"].toString();
        lines << QStringList{day, fen, due ? counted(tr("%1 carte(s) à réviser").arg(due)) : tr("Rien à réviser aujourd’hui")}.join('\t');
    }
    return lines.join('\n');
}

QVariantList Controller::legalMoves() const {
    const auto board = game_.boardAt(node_);
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    QVariantList moves;
    for (const auto &move : legal) {
        const auto type = board.at(move.from()).type();
        const auto uci = QString::fromStdString(chess::uci::moveToUci(move, game_.chess960));
        moves << QVariantMap{{"uci", uci},
                             {"san", t64::displaySan(chess::uci::moveToSan(board, move), frenchNotation())},
                             {"key", type == chess::PieceType::PAWN ? uci.left(1) : QString::fromStdString(std::string(type)).toUpper()}};
    }
    return moves;
}

QString Controller::pieceLetter(const QString &key) const {
    return key == key.toUpper() ? t64::displaySan(key.toStdString() + "a1", frenchNotation()).chopped(2) : key;
}

QString Controller::playedLine(int halfMoves) const {
    QStringList line;
    for (int at = node_; at > 0 && line.size() < halfMoves; at = game_.nodes[size_t(at)].parent) {
        const auto &node = game_.nodes[size_t(at)];
        const auto turn = t64::fenTurn(game_.nodes[size_t(node.parent)].fen);
        const auto san = t64::displaySan(node.san, frenchNotation());
        line.prepend(turn.white ? QString("%1. %2").arg(turn.number).arg(san) : san);
    }
    return line.join(' ');
}

// Un coup mal recopié disparaît ; reculer seulement laisserait une variante derrière soi.
void Controller::dropLast() {
    if (node_ <= 0 || trainingActive())
        return;
    remember();
    clearReview();
    const int parent = game_.nodes[size_t(node_)].parent;
    game_.removeVariation(node_);
    node_ = parent;
    refresh(true);
}
