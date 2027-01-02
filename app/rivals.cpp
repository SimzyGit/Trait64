// SPDX-License-Identifier: AGPL-3.0-or-later
// Les adversaires : vingt personnages, l'échelle des moteurs, le rival du mois, un joueur de la
// bibliothèque imité. Puis les parties particulières : en équipe, et entière à la voix.
#include "controller.h"
#include "helpers.h"
#include "move_notation.h"
#include <QDate>
#include <QLocale>
#include <QRandomGenerator>
#include <QTimer>

using t64::require;

namespace {
struct Character {
    const char *name;
    int elo;
    const char *line, *rule, *piece;
    int hue;
    // Ses débuts : les lignes qu'il suit avec les Blancs, puis avec les Noirs.
    QStringList white, black;
};
const std::vector<Character> &characters() {
    static const std::vector<Character> all{
        {"Lina", 600, QT_TRANSLATE_NOOP("Controller", "Elle vient d’apprendre les règles et sort sa dame au troisième coup."), "", "P", 130, {"e2e4 e7e5 d1h5"}, {"e2e4 e7e5", "d2d4 d7d5"}},
        {"Oscar", 750, QT_TRANSLATE_NOOP("Controller", "Il échange tout ce qui s’échange, pour y voir plus clair."), "", "P", 95, {"e2e4 e7e5 g1f3 b8c6 b1c3 g8f6"}, {"e2e4 e7e5 g1f3 b8c6", "d2d4 d7d5 c2c4 d5c4"}},
        {"Marius", 900, QT_TRANSLATE_NOOP("Controller", "Il joue au café et rêve du mat du berger."), "", "N", 30, {"e2e4 e7e5 f1c4 b8c6 d1h5", "e2e4 e7e5 f1c4 b8c6 d1f3"}, {"e2e4 e7e5 g1f3 d7d6"}},
        {"Rosa", 1050, QT_TRANSLATE_NOOP("Controller", "Elle roque vite et attend votre erreur."), "", "R", 340, {"e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 e1g1"}, {"e2e4 e7e5 g1f3 b8c6 f1c4 g8f6", "d2d4 g8f6 c2c4 e7e6"}},
        {"Bastien", 1150, QT_TRANSLATE_NOOP("Controller", "Il pousse ses pions des ailes avant d’avoir sorti ses pièces."), "", "P", 200, {"b2b4 e7e5 c1b2", "g2g4 d7d5"}, {"e2e4 g7g5", "d2d4 b7b5"}},
        {"Aïcha", 1250, QT_TRANSLATE_NOOP("Controller", "Joueuse de club, elle connaît son système de Londres par cœur."), "", "B", 275, {"d2d4 d7d5 c1f4 g8f6 e2e3 c7c5 c2c3", "d2d4 g8f6 c1f4 e7e6 e2e3"}, {"e2e4 c7c6 d2d4 d7d5", "d2d4 d7d5 c2c4 c7c6"}},
        {"Hugo", 1350, QT_TRANSLATE_NOOP("Controller", "Gambit à tous les coups : un pion de moins ne lui fait pas peur."), "", "N", 10, {"e2e4 e7e5 f2f4 e5f4 g1f3", "e2e4 e7e5 d2d4 e5d4 c2c3"}, {"e2e4 e7e5 g1f3 f7f5", "d2d4 e7e5 d4e5 b8c6"}},
        {"Greta", 1450, QT_TRANSLATE_NOOP("Controller", "Patiente et méthodique, elle ferme le jeu puis manœuvre."), "", "R", 215, {"d2d4 d7d5 c2c4 e7e6 b1c3 g8f6 c4d5 e6d5"}, {"e2e4 e7e6 d2d4 d7d5 e4e5 c7c5", "d2d4 d7d5 c2c4 e7e6"}},
        {"Tomas", 1550, QT_TRANSLATE_NOOP("Controller", "Solide en milieu de jeu, il se trouble dès que les dames disparaissent."), "", "Q", 250, {"e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4"}, {"e2e4 e7e5 g1f3 b8c6 f1b5 g8f6", "d2d4 g8f6 c2c4 e7e6 b1c3 f8b4"}},
        {"Nadia", 1650, QT_TRANSLATE_NOOP("Controller", "Elle joue la Sicilienne comme on lance un défi."), "", "N", 355, {"e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4", "e2e4 e7e5 g1f3 b8c6 d2d4 e5d4 f3d4"}, {"e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 g7g6", "d2d4 g8f6 c2c4 g7g6 b1c3 f8g7"}},
        {"Anatole", 1750, QT_TRANSLATE_NOOP("Controller", "Ancien instituteur : ouvertures classiques et finales soignées."), "", "K", 45, {"e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 c2c3 g8f6 d2d3"}, {"e2e4 e7e5 g1f3 b8c6 f1c4 f8c5", "d2d4 d7d5 c2c4 e7e6 b1c3 g8f6"}},
        {"Irène", 1850, QT_TRANSLATE_NOOP("Controller", "Elle prépare ses ouvertures la veille et s’en écarte rarement."), "", "B", 300, {"c2c4 e7e5 b1c3 g8f6 g2g3 d7d5", "c2c4 c7c5 g2g3 g7g6 f1g2 f8g7"}, {"e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5", "d2d4 g8f6 c2c4 e7e6 g1f3 b7b6"}},
        {"Milo", 1950, QT_TRANSLATE_NOOP("Controller", "Rapide et inventif, il préfère une belle attaque à un bon pion."), "", "N", 20, {"e2e4 c7c5 b1c3 b8c6 f2f4", "e2e4 e7e5 b1c3 g8f6 f2f4"}, {"e2e4 g8f6 e4e5 f6d5", "d2d4 f7f5"}},
        {"Solveig", 2050, QT_TRANSLATE_NOOP("Controller", "Elle accepte toutes les finales, et les gagne souvent."), "", "K", 185, {"g1f3 d7d5 g2g3 g8f6 f1g2", "d2d4 d7d5 c2c4 c7c6 c4d5 c6d5"}, {"e2e4 e7e5 g1f3 g8f6 f3e5 d7d6", "d2d4 d7d5 c2c4 c7c6 g1f3 g8f6"}},
        {"Rafael", 2150, QT_TRANSLATE_NOOP("Controller", "Il sacrifie d’abord et calcule ensuite, presque toujours juste."), "", "Q", 0, {"e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6 c1g5"}, {"e2e4 c7c5 g1f3 b8c6 d2d4 c5d4 f3d4 g8f6 b1c3 e7e5", "d2d4 g8f6 c2c4 c7c5 d4d5 b7b5"}},
        {"Ingrid", 2250, QT_TRANSLATE_NOOP("Controller", "Jeu de position : elle améliore chaque pièce avant d’agir."), "", "B", 230, {"d2d4 g8f6 c2c4 e7e6 g2g3 d7d5 f1g2", "d2d4 g8f6 c2c4 g7g6 g2g3"}, {"e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f8e7", "d2d4 g8f6 c2c4 e7e6 b1c3 f8b4"}},
        {"Viktor", 2350, QT_TRANSLATE_NOOP("Controller", "Maître : peu d’erreurs, aucune pitié pour les vôtres."), "", "R", 210, {"e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f8e7 f1e1"}, {"e2e4 e7e6 d2d4 d7d5 b1c3 f8b4", "d2d4 g8f6 c2c4 g7g6 b1c3 d7d5"}},
        {"Yuna", 2450, QT_TRANSLATE_NOOP("Controller", "Elle joue vite, voit loin, et change d’ouverture à chaque partie."), "", "Q", 320, {"g1f3 d7d5 c2c4 e7e6 g2g3", "e2e4 c7c5 g1f3 e7e6 d2d4 c5d4 f3d4", "d2d4 g8f6 c2c4 e7e6 b1c3"}, {"e2e4 c7c5 g1f3 e7e6 d2d4 c5d4 f3d4 a7a6", "e2e4 e7e5 g1f3 b8c6", "d2d4 d7d5 c2c4 c7c6"}},
        {"Lazare", 2530, QT_TRANSLATE_NOOP("Controller", "Il défend des positions que d’autres abandonneraient."), "", "K", 160, {"d2d4 d7d5 c2c4 c7c6 g1f3 g8f6 b1c3 e7e6 e2e3"}, {"e2e4 e7e5 g1f3 b8c6 f1b5 g8f6 e1g1 f6e4", "d2d4 d7d5 c2c4 e7e6 b1c3 f8e7"}},
        {"Sora", 2600, QT_TRANSLATE_NOOP("Controller", "Le plus fort de la galerie : tout le monde finit par perdre contre Sora."), "", "K", 50, {"e2e4 e7e5 g1f3 b8c6 f1b5 g8f6 d2d3", "d2d4 g8f6 c2c4 e7e6 g1f3 d7d5 b1c3"}, {"e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6", "d2d4 g8f6 c2c4 e7e6 b1c3 f8b4"}}};
    return all;
}

// Un rival par mois, toujours le même à la même date : un caractère, des débuts ou un handicap.
struct Theme {
    const char *title, *line, *rule;
    int bonus;
    char missing; // la pièce qu'il rend
    QStringList white, black;
};
const std::array<Theme, 12> &themes() {
    static const std::array<Theme, 12> all{{
        {QT_TRANSLATE_NOOP("Controller", "L’assaillant"), QT_TRANSLATE_NOOP("Controller", "Il vise votre roi dès l’ouverture, quitte à sacrifier."), "attacker", 0, 0, {"e2e4 e7e5 f2f4 e5f4 g1f3"}, {"e2e4 c7c5 g1f3 b8c6"}},
        {QT_TRANSLATE_NOOP("Controller", "Le généreux"), QT_TRANSLATE_NOOP("Controller", "Un cavalier de moins au départ, mais bien plus fort que vous."), "", 450, 'n', {}, {}},
        {QT_TRANSLATE_NOOP("Controller", "Le rempart"), QT_TRANSLATE_NOOP("Controller", "Il défend, échange et attend : à vous de trouver la brèche."), "defender", 0, 0, {"d2d4 d7d5 c1f4"}, {"e2e4 c7c6 d2d4 d7d5", "d2d4 d7d5 c2c4 c7c6"}},
        {QT_TRANSLATE_NOOP("Controller", "Le piégeur"), QT_TRANSLATE_NOOP("Controller", "Chaque coup cache quelque chose. Vérifiez deux fois."), "trapper", 0, 0, {"e2e4 e7e5 g1f3 b8c6 f1c4 g8f6 f3g5"}, {"e2e4 e7e5 g1f3 b8c6 f1c4 c6d4", "d2d4 e7e5 d4e5 b8c6"}},
        {QT_TRANSLATE_NOOP("Controller", "Le sprinteur"), QT_TRANSLATE_NOOP("Controller", "Très fort au début, il se fatigue à chaque coup : tenez bon."), "tiring", 500, 0, {}, {}},
        {QT_TRANSLATE_NOOP("Controller", "Le gambit d’Halloween"), QT_TRANSLATE_NOOP("Controller", "Il donne un cavalier au quatrième coup et attaque aussitôt."), "", 100, 0, {"e2e4 e7e5 g1f3 b8c6 b1c3 g8f6 f3e5"}, {"e2e4 e7e5 g1f3 f7f5"}},
        {QT_TRANSLATE_NOOP("Controller", "Le Sicilien"), QT_TRANSLATE_NOOP("Controller", "Sicilienne ouverte des deux côtés de l’échiquier, rien d’autre."), "", 50, 0, {"e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3"}, {"e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6"}},
        {QT_TRANSLATE_NOOP("Controller", "Le beau joueur"), QT_TRANSLATE_NOOP("Controller", "Vos bons coups l’impressionnent et l’affaiblissent."), "generous", 300, 0, {}, {}},
        {QT_TRANSLATE_NOOP("Controller", "Le classique"), QT_TRANSLATE_NOOP("Controller", "Espagnole et gambit dame, comme il y a cent ans."), "", 50, 0, {"e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1", "d2d4 d7d5 c2c4 e7e6 b1c3 g8f6 c1g5"}, {"e2e4 e7e5 g1f3 b8c6 f1b5 a7a6", "d2d4 d7d5 c2c4 e7e6"}},
        {QT_TRANSLATE_NOOP("Controller", "L’original"), QT_TRANSLATE_NOOP("Controller", "Des premiers coups que personne ne prépare."), "", 100, 0, {"b2b4", "b1c3", "g2g4", "b2b3"}, {"e2e4 b8c6", "d2d4 b8c6", "e2e4 a7a6", "d2d4 b7b5"}},
        {QT_TRANSLATE_NOOP("Controller", "Le géant"), QT_TRANSLATE_NOOP("Controller", "Une tour de moins, et une force de maître pour compenser."), "", 750, 'r', {}, {}},
        {QT_TRANSLATE_NOOP("Controller", "Le gardien des finales"), QT_TRANSLATE_NOOP("Controller", "Il échange les dames dès qu’il le peut et vous attend en finale."), "defender", 100, 0, {"e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5c6"}, {"e2e4 e7e5 g1f3 b8c6 f1b5 g8f6 e1g1 f6e4", "d2d4 g8f6 c2c4 d7d6"}}}};
    return all;
}
constexpr std::array<int, 12> ladder{600, 800, 1000, 1200, 1400, 1600, 1800, 2000, 2200, 2500, 2800, 0};

QString written(const QString &line, bool french) {
    auto board = chess::Board();
    QStringList out;
    for (const auto &uci : line.split(' ', Qt::SkipEmptyParts)) {
        const auto move = chess::uci::uciToMove(board, uci.toStdString());
        if (board.sideToMove() == chess::Color::WHITE)
            out << QString::number(board.fullMoveNumber()) + '.';
        out.append(t64::displaySan(chess::uci::moveToSan(board, move), french));
        board.makeMove(move);
    }
    return out.join(' ').replace(". ", ".");
}
QString monthKey() { return "month-" + QDate::currentDate().toString("yyyy-MM"); }
} // namespace

QVariantMap Controller::rivals() const {
    const auto scores = settings_.value("rivals").toMap();
    const auto score = [&](const QString &key) {
        const auto one = scores.value(key).toMap();
        return QVariantMap{{"key", key}, {"wins", one["wins"].toInt()}, {"draws", one["draws"].toInt()}, {"losses", one["losses"].toInt()}};
    };
    const bool french = frenchNotation();
    const auto openings = [french](const QStringList &lines) {
        QStringList out;
        for (const auto &line : lines)
            out << written(line, french);
        return out;
    };
    QVariantList people, steps;
    for (const auto &who : characters()) {
        auto row = score(QString::fromUtf8(who.name));
        row.insert({{"name", QString::fromUtf8(who.name)}, {"elo", who.elo}, {"line", tr(who.line)}, {"piece", who.piece},
                    {"hue", who.hue}, {"white", openings(who.white)}, {"black", openings(who.black)}});
        people << row;
    }
    bool open = true;
    for (size_t i = 0; i < ladder.size(); ++i) {
        auto row = score(QString("ladder-%1").arg(i));
        row.insert({{"elo", ladder[i]}, {"open", open}});
        open = row["wins"].toInt() > 0;
        steps << row;
    }
    const auto &theme = themes()[size_t(QDate::currentDate().month() - 1)];
    auto month = score(monthKey());
    month.insert({{"name", tr(theme.title)}, {"line", tr(theme.line)}, {"bonus", theme.bonus},
                  {"month", QLocale(translator_->language()).standaloneMonthName(QDate::currentDate().month())}});
    return {{"people", people}, {"ladder", steps}, {"month", month}};
}

// Le départ commun : l'adversaire attend dans nextRival_, que le lancement de la partie prend.
void Controller::launchRival(RivalGame rival, const QString &name, const QString &event, bool humanWhite, int minutes,
                             int increment, const std::string &fen) {
    t64::Game game(fen.empty() ? std::string(chess::constants::STARTPOS) : fen);
    const int elo = rival.elo;
    game.tags["Event"] = event.toStdString();
    game.tags[humanWhite ? "White" : "Black"] = tr("Vous").toStdString();
    game.tags[humanWhite ? "Black" : "White"] = name.toStdString();
    if (elo > 0)
        game.tags[humanWhite ? "BlackElo" : "WhiteElo"] = std::to_string(elo);
    game.tags["Date"] = QDate::currentDate().toString("yyyy.MM.dd").toStdString();
    replaceGame(std::move(game));
    rival.active = true;
    nextRival_ = std::move(rival);
    if (minutes > 0)
        startTimedGame(minutes, increment, 1, humanWhite, "fischer", 0, 0);
    else
        playComputer(humanWhite);
    nextRival_ = {};
    emit showAnalysis();
}

void Controller::playRival(const QString &key, bool humanWhite, int minutes, int increment) {
    try {
        require(!trainingActive() && !playing_ && !localGame_, "Terminez d’abord la partie en cours.");
        RivalGame rival;
        rival.key = key;
        if (key.startsWith("ladder-")) {
            const int step = key.mid(7).toInt();
            require(step >= 0 && step < int(ladder.size()) && rivals()["ladder"].toList()[step].toMap()["open"].toBool(),
                    "Battez d’abord l’échelon précédent.");
            rival.elo = ladder[size_t(step)];
            rival.style = rival.elo && rival.elo < 1400 ? "human" : "engine";
            launchRival(rival, tr("Échelon %1").arg(step + 1), tr("Échelle des moteurs"), humanWhite, minutes, increment);
        } else if (key == monthKey()) {
            const auto &theme = themes()[size_t(QDate::currentDate().month() - 1)];
            rival.elo = std::clamp(humanLevel() + theme.bonus, t64::Maia::lowest, t64::Maia::highest);
            rival.rule = theme.rule;
            rival.lines = humanWhite ? theme.black : theme.white;
            std::string fen;
            if (theme.missing) {
                // Du côté dame : on enlève la pièce, et le roque avec la tour.
                fen = chess::constants::STARTPOS;
                const auto row = humanWhite ? 0 : fen.find(" w ") - 8;
                const auto at = row + (theme.missing == 'n' ? 1 : 0);
                fen[at] = '1';
                if (theme.missing == 'r')
                    fen.erase(fen.find(humanWhite ? 'q' : 'Q', fen.find(" w ")), 1);
            }
            launchRival(rival, tr(theme.title), tr("Le rival du mois"), humanWhite, minutes, increment, fen);
        } else {
            const auto found = std::ranges::find_if(characters(), [&](const auto &who) { return key == QString::fromUtf8(who.name); });
            require(found != characters().end(), "Adversaire inconnu.");
            rival.elo = found->elo;
            rival.lines = humanWhite ? found->black : found->white;
            launchRival(rival, key, tr("Galerie d’adversaires"), humanWhite, minutes, increment);
        }
    } catch (const std::exception &e) {
        fail(e);
    }
}

// Un début favori, tant que la partie le suit.
QString Controller::rivalLine() const {
    QStringList path;
    for (int n = node_; n > 0; n = game_.nodes[size_t(n)].parent)
        path.prepend(QString::fromStdString(game_.nodes[size_t(n)].uci));
    QStringList next;
    for (const auto &line : rival_.lines) {
        const auto moves = line.split(' ');
        if (moves.size() > path.size() && moves.mid(0, path.size()) == path)
            next << moves[path.size()];
    }
    return next.isEmpty() ? QString() : next[QRandomGenerator::global()->bounded(int(next.size()))];
}

void Controller::rivalGameEnded(const QString &result) {
    const auto key = rival_.key;
    if (key.isEmpty() || result == "*" || std::exchange(rival_.counted, true))
        return;
    auto scores = settings_.value("rivals").toMap();
    auto one = scores.value(key).toMap();
    const auto what = result == "1/2-1/2" ? "draws" : (result == "1-0") == humanWhite_ ? "wins" : "losses";
    const int count = one.value(what).toInt() + 1;
    one[what] = count;
    scores[key] = one;
    settings_.setValue("rivals", scores);
    emit rivalsChanged();
    if (key.startsWith("ladder-") && what == QByteArray("wins") && count == 1)
        emit message(key.mid(7).toInt() + 1 < int(ladder.size()) ? tr("Échelon gagné : le suivant est ouvert.")
                                                                 : tr("Vous avez gravi toute l’échelle !"));
}

// ---- Imiter un joueur, reprendre une vraie partie ----

// Ses propres coups tant qu'on reste dans ses parties, puis Maia à son niveau.
void Controller::spar(const QStringList &names, const QString &name, int elo, bool humanWhite, int minutes, int increment,
                      const QStringList &path) {
    stopPlaying();
    newGame();
    for (const auto &uci : path)
        move(uci);
    sparNames_ = names;
    // Son niveau inconnu : un adversaire de club plutôt qu'un moteur à pleine force.
    sparElo_ = elo > 0 ? elo : 1500;
    game_.tags[humanWhite ? "Black" : "White"] = name.toStdString();
    game_.tags["Event"] = tr("Entraînement contre %1").arg(name).toStdString();
    if (minutes > 0)
        startLocalGame(minutes, increment, 1, humanWhite, true);
    else
        playComputer(humanWhite, true);
    emit showAnalysis();
    emit message(sparElo_ > t64::Maia::highest ? tr("%1 joue ses ouvertures, puis le moteur prend le relais à %2 Elo.").arg(name).arg(sparElo_)
                                               : tr("%1 joue ses ouvertures, puis %2 prend le relais.").arg(name, "Maia-3"));
}

void Controller::imitatePlayer(const QString &name, bool humanWhite, int minutes, int increment) {
    try {
        require(!trainingActive() && !playing_ && !localGame_, "Terminez d’abord la partie en cours.");
        const auto wanted = name.simplified();
        require(!wanted.isEmpty(), "Choisissez un joueur de la bibliothèque.");
        const auto names = db_->playerSpellings(wanted);
        require(!names.isEmpty() && !db_->opponentTree(names, !humanWhite, {})["moves"].toList().isEmpty(),
                "Aucune partie de ce joueur avec cette couleur dans la bibliothèque.");
        spar(names, wanted, db_->recentRating(names), humanWhite, minutes, increment, {});
    } catch (const std::exception &e) {
        fail(e);
    }
}

// La position affichée d'une vraie partie, contre Maia à la force de celui qu'on y affrontait.
void Controller::resumeAgainstRival() {
    try {
        require(!trainingActive() && !playing_ && !localGame_, "Terminez d’abord la partie en cours.");
        const auto own = ownNames();
        const auto tag = [this](const char *name) { return QString::fromStdString(game_.tags[name]); };
        const bool mineWhite = own.contains(tag("White"), Qt::CaseInsensitive), mineBlack = own.contains(tag("Black"), Qt::CaseInsensitive);
        const bool white = mineWhite != mineBlack ? mineWhite : game_.boardAt(node_).sideToMove() == chess::Color::WHITE;
        const int known = tag(white ? "BlackElo" : "WhiteElo").toInt();
        const auto name = tag(white ? "Black" : "White");
        RivalGame rival;
        rival.active = true;
        rival.elo = known > 0 ? std::max(known, t64::Maia::lowest) : humanLevel();
        rival.style = rival.elo > t64::Maia::highest || game_.chess960 ? "human" : "maia";
        const auto label = QString("%1 (%2)").arg(rival.style == "maia" ? "Maia-3" : tr("Moteur")).arg(rival.elo);
        nextRival_ = std::move(rival);
        playFromHere(white);
        nextRival_ = {};
        if (!playing_)
            return;
        game_.tags[white ? "Black" : "White"] = label.toStdString();
        refresh(true);
        emit showAnalysis();
        emit message(known > 0 ? tr("À vous de jouer, contre la force de %1 : %2 Elo.").arg(name).arg(rival_.elo)
                               : tr("Son classement n’est pas connu : Maia joue à votre niveau, %1 Elo.").arg(rival_.elo));
    } catch (const std::exception &e) {
        nextRival_ = {};
        fail(e);
    }
}

// ---- Deux contre deux ----

// Les sièges : Blancs 1, Noirs 1, Blancs 2, Noirs 2, un coup chacun. Un nom vide : Maia s'y assoit.
void Controller::startTeamGame(const QStringList &names, int elo, int minutes, int increment) {
    try {
        require(!trainingActive() && !playing_ && !localGame_, "Terminez d’abord la partie en cours.");
        TeamGame team;
        int people = 0;
        for (int i = 0; i < 4; ++i) {
            team.names[size_t(i)] = names.value(i).simplified().left(40);
            people += !team.names[size_t(i)].isEmpty();
        }
        require(people > 0, "Il faut au moins un joueur : écrivez un nom.");
        team.active = true;
        team.elo = std::clamp(elo, t64::Maia::lowest, t64::Maia::highest);
        const auto label = [&](size_t a, size_t b) {
            const auto one = [&](size_t i) { return team.names[i].isEmpty() ? QStringLiteral("Maia") : team.names[i]; };
            return (one(a) + " & " + one(b)).toStdString();
        };
        t64::Game game;
        game.tags["Event"] = tr("Partie d’équipe").toStdString();
        game.tags["White"] = label(0, 2);
        game.tags["Black"] = label(1, 3);
        game.tags["Date"] = QDate::currentDate().toString("yyyy.MM.dd").toStdString();
        replaceGame(std::move(game));
        startLocalGame(minutes, increment, 0, true);
        team_ = team;
        refresh();
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}
int Controller::teamSeat() const {
    int plies = 0;
    for (int n = node_; n > 0; n = game_.nodes[size_t(n)].parent)
        ++plies;
    return plies % 4;
}
QString Controller::teamName() const {
    if (!team_.active || !localGame_)
        return {};
    const auto &name = team_.names[size_t(teamSeat())];
    return name.isEmpty() ? QStringLiteral("Maia") : name;
}
void Controller::teamTurn() {
    if (!team_.active || !localGame_ || !team_.names[size_t(teamSeat())].isEmpty())
        return;
    const auto fen = QString::fromStdString(game_.nodes[size_t(node_)].fen);
    if (std::exchange(team_.asked, fen) == fen)
        return;
    const auto here = [this, fen] { return team_.active && localGame_ && fen == QString::fromStdString(game_.nodes[size_t(node_)].fen); };
    askMaia(fen, [this, here](const t64::Maia::View &view) {
        const auto uci = view.pick(QRandomGenerator::global()->generateDouble());
        QTimer::singleShot(600, this, [this, here, uci] {
            if (!here() || uci.isEmpty())
                return;
            team_.moving = true;
            move(uci);
            team_.moving = false;
        });
    });
}

// ---- Une partie entière à l'aveugle et à la voix ----

void Controller::startVoiceGame(int elo, bool humanWhite, int minutes, int increment) {
    try {
        require(!trainingActive() && !playing_ && !localGame_, "Terminez d’abord la partie en cours.");
        RivalGame rival;
        rival.elo = std::clamp(elo, t64::Maia::lowest, t64::Maia::highest);
        launchRival(rival, "Maia-3", tr("Partie à la voix"), humanWhite, minutes, increment);
        if (!playing_)
            return;
        // Ce qui était réglé revient à la fin, même si l'application se ferme entre-temps.
        settings_.setValue("voiceGameBefore", QVariantMap{{"blindfold", settings_.value("blindfold", false)},
                                                          {"announceMoves", settings_.value("announceMoves", false)}});
        voiceGame_ = true;
        setPreference("blindfold", true);
        setPreference("announceMoves", true);
        if (voice_->state() != "listening")
            toggleVoiceInput();
        say(humanWhite ? tr("Vous avez les Blancs. Annoncez votre premier coup.") : tr("Vous avez les Noirs."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::endVoiceGame() {
    const auto before = settings_.value("voiceGameBefore").toMap();
    if (before.isEmpty())
        return;
    settings_.remove("voiceGameBefore");
    if (std::exchange(voiceGame_, false)) {
        voice_->stop();
        if (!clockResult_.isEmpty())
            say(clockResult_);
    }
    for (auto it = before.cbegin(); it != before.cend(); ++it)
        setPreference(it.key(), it.value());
}

// ---- Ce que les reprises ont évité ----

int Controller::takeBacksLeft() const {
    const int most = settings_.value("playTakeBacks", -1).toInt();
    return most < 0 ? -1 : std::max(0, most - int(takenBack_.size()));
}

// Une reprise après l'autre, sur le moteur des exercices : le coup joué, et ce qu'il coûtait.
void Controller::weighTakeBacks() {
    savedMoves_.clear();
    emit savedMovesChanged();
    if (!takenBack_.empty())
        weighTakeBack(0);
}
void Controller::weighTakeBack(size_t index) {
    if (index >= takenBack_.size() || playing_ || localGame_ || trainingActive())
        return;
    const auto [fen, uci] = takenBack_[index];
    try {
        auto board = t64::checkedBoard(fen.toStdString());
        const bool white = board.sideToMove() == chess::Color::WHITE;
        const auto played = chess::uci::uciToMove(board, uci.toStdString());
        const auto san = t64::displaySan(chess::uci::moveToSan(board, played), frenchNotation());
        board.makeMove(played);
        const auto after = QString::fromStdString(board.getFen());
        ask(fen, [this, index, fen, san, white, after, run = takeBackRun_](const QVariantList &planned) {
            const double before = planned.value(0).toMap()["score"].toDouble();
            QTimer::singleShot(0, this, [this, index, san, white, after, before, run, known = !planned.isEmpty()] {
                if (run != takeBackRun_ || playing_)
                    return;
                try {
                    ask(after, [this, index, san, white, before, run, known](const QVariantList &lines) {
                        if (run != takeBackRun_)
                            return;
                        if (known && !lines.isEmpty()) {
                            const double loss = (white ? 1 : -1) * (before - lines[0].toMap()["score"].toDouble());
                            savedMoves_ << QVariantMap{{"move", san}, {"loss", std::clamp(loss, 0., 99.)}};
                            emit savedMovesChanged();
                        }
                        QTimer::singleShot(0, this, [this, index, run] { if (run == takeBackRun_) weighTakeBack(index + 1); });
                    });
                } catch (const std::exception &) {
                }
            });
        });
    } catch (const std::exception &) {
        // Sans moteur, pas de mesure : la partie se termine comme d'habitude.
    }
}
