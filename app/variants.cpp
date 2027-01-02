// SPDX-License-Identifier: AGPL-3.0-or-later
// Les variantes : une partie à part, hors de l'échiquier d'analyse, jouée à deux ou contre
// Fairy-Stockfish. Les règles viennent de variant.h ; le moteur ne fait que proposer son
// coup, vérifié comme celui du joueur avant d'être joué.
#include "controller.h"
#include "bughouse.h"
#include <QCoreApplication>
#include <QDate>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace v = t64::variant;

namespace {
QString qs(const std::string &text) {
    return QString::fromStdString(text);
}
QString title(v::Kind kind) {
    switch (kind) {
    case v::Kind::Crazyhouse:
        return QStringLiteral("Crazyhouse");
    case v::Kind::KingOfTheHill:
        return QStringLiteral("King of the Hill");
    case v::Kind::ThreeCheck:
        return QStringLiteral("Three-check");
    case v::Kind::Atomic:
        return QStringLiteral("Atomic");
    case v::Kind::Antichess:
        return QStringLiteral("Antichess");
    case v::Kind::Horde:
        return QStringLiteral("Horde");
    case v::Kind::RacingKings:
        return QStringLiteral("Racing Kings");
    }
    return {};
}
const char pocketLetters[] = "PNBRQ";
} // namespace

QObject *Controller::bughouse() {
    if (!bughouse_) {
        bughouse_ = new t64::Bughouse(this);
        connect(bughouse_, &t64::Bughouse::failed, this, [this](const QString &reason) { emit message(reason, true); });
    }
    return bughouse_;
}
QString Controller::startBughouse(const QVariantList &people, int level, int minutes) {
    QList<bool> seats;
    for (const auto &each : people)
        seats << each.toBool();
    bughouse();
    return bughouse_->start(seats, level, minutes, fairyPath());
}
QString Controller::fairyPath() const {
    const auto chosen = settings_.value("fairyPath").toString();
    if (!chosen.isEmpty() && QFileInfo(chosen).isExecutable())
        return chosen;
    // Android : livré parmi les bibliothèques natives, comme Stockfish.
    const auto dir = QCoreApplication::applicationDirPath();
    if (const auto bundled = dir + "/libfairystockfish.so"; QFileInfo(bundled).isExecutable())
        return bundled;
    for (const auto *name : {"fairy-stockfish", "fairy-stockfish-largeboard", "fairystockfish"}) {
        const auto found = QStandardPaths::findExecutable(name, {dir, "/usr/games", "/usr/local/games", "/app/bin"});
        if (!found.isEmpty())
            return found;
        if (const auto inPath = QStandardPaths::findExecutable(name); !inPath.isEmpty())
            return inPath;
    }
    return {};
}

QVariantMap Controller::variantGame() const {
    if (!variant_)
        return {{"active", false}, {"enginePath", fairyPath()}};
    const auto &game = *variant_;
    const auto &p = game.positions.back();
    QVariantList cells;
    for (int i = 0; i < 64; ++i) {
        const int sq = (7 - i / 8) * 8 + i % 8; // de a8 à h1, comme la FEN
        const char c = p.board[sq];
        cells << (c ? QString(c >= 'a' ? 'b' : 'w') + QChar(std::toupper(c)) : QString());
    }
    QVariantList white, black;
    for (int i = 0; i < 5; ++i) {
        white << QVariantMap{{"piece", QString("w") + pocketLetters[i]}, {"count", p.pocket[i]}};
        black << QVariantMap{{"piece", QString("b") + pocketLetters[i]}, {"count", p.pocket[5 + i]}};
    }
    int check = -1;
    if (v::inCheck(game.kind, p))
        for (int sq = 0; sq < 64; ++sq)
            if (p.board[sq] == (p.whiteToMove ? 'K' : 'k'))
                check = sq;
    const auto last = game.moves.empty() ? v::Move{} : game.moves.back();
    return {{"active", true},
            {"variant", qs(v::uciName(game.kind))},
            {"title", title(game.kind)},
            {"fen", qs(v::toFen(game.kind, p))},
            {"cells", cells},
            {"whitePocket", white},
            {"blackPocket", black},
            {"checksLeft", QVariantList{p.checksLeft[0], p.checksLeft[1]}},
            {"whiteToMove", p.whiteToMove},
            {"humanWhite", game.humanWhite},
            {"opponent", game.opponent},
            {"level", game.level},
            {"moves", game.sans},
            {"result", game.result},
            {"reason", game.reason},
            {"lastFrom", last.from},
            {"lastTo", last.to},
            {"check", check},
            {"thinking", fairyThinking_},
            {"enginePath", fairyPath()}};
}

void Controller::startVariant(const QString &name, bool humanWhite, int opponent, int level) {
    try {
        v::Kind kind;
        if (!v::fromName(name.toStdString(), kind))
            throw std::runtime_error("Variante inconnue.");
        stopFairy();
        VariantSession game{kind, {v::startPosition(kind)}, {}, {}, humanWhite, opponent ? 1 : 0,
                            std::clamp(level, 1, 8), {}, {}};
        if (game.opponent) {
            const auto path = fairyPath();
            if (path.isEmpty())
                throw std::runtime_error(tr("Fairy-Stockfish est introuvable : installez-le depuis Moteur → Télécharger "
                                            "un moteur, ou choisissez son exécutable.")
                                             .toStdString());
            fairy_ = new QProcess(this);
            fairy_->setProgram(path);
            fairy_->setProcessChannelMode(QProcess::MergedChannels);
            connect(fairy_, &QProcess::readyRead, this, [this, process = fairy_] {
                if (process != fairy_)
                    return;
                fairyBuffer_ += fairy_->readAll();
                for (int end; (end = fairyBuffer_.indexOf('\n')) >= 0;) {
                    const auto line = QString::fromUtf8(fairyBuffer_.left(end)).trimmed();
                    fairyBuffer_.remove(0, end + 1);
                    fairyLine(line);
                }
            });
            connect(fairy_, &QProcess::errorOccurred, this, [this, process = fairy_](QProcess::ProcessError) {
                if (process != fairy_)
                    return;
                fairyThinking_ = false;
                emit message(tr("Fairy-Stockfish ne répond pas : %1").arg(fairy_->errorString()), true);
                emit variantGameChanged();
            });
            fairyBuffer_.clear();
            fairyReady_ = false;
            variant_ = std::move(game);
            fairy_->start();
            fairy_->write("uci\n");
        } else {
            variant_ = std::move(game);
        }
        emit variantGameChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::fairyLine(const QString &line) {
    if (!variant_ || !fairy_)
        return;
    if (line == "uciok") {
        // Le niveau : la force bridée de Fairy-Stockfish et un temps de réflexion croissant.
        const int skill = std::min(20, (variant_->level - 1) * 3);
        fairy_->write(("setoption name UCI_Variant value " + v::uciName(variant_->kind) + "\n").c_str());
        fairy_->write(QString("setoption name Skill Level value %1\nisready\n").arg(skill).toUtf8());
    } else if (line == "readyok") {
        fairyReady_ = true;
        fairyGo();
    } else if (line.startsWith("bestmove ")) {
        const bool current = fairyAsked_ == fairyGeneration_;
        fairyThinking_ = false;
        v::Move move;
        if (current && variant_->result.isEmpty() &&
            v::parseUci(variant_->kind, variant_->positions.back(), line.section(' ', 1, 1).toStdString(), move))
            applyVariantMove(move);
        else
            emit variantGameChanged();
        fairyGo(); // une reprise pendant la réflexion : le moteur rejoue sur la bonne position
    }
}

// Le moteur ne joue que son camp, une fois prêt et sa recherche précédente close.
void Controller::fairyGo() {
    if (!variant_ || !fairy_ || !fairyReady_ || fairyThinking_ || !variant_->result.isEmpty() ||
        !variant_->opponent || variant_->positions.back().whiteToMove == variant_->humanWhite)
        return;
    QString position = "position fen " + qs(v::toFen(variant_->kind, variant_->positions.front()));
    if (!variant_->moves.empty()) {
        position += " moves";
        for (const auto &m : variant_->moves)
            position += " " + qs(m.uci());
    }
    static const int times[] = {100, 150, 250, 400, 700, 1200, 2000, 3000};
    fairyThinking_ = true;
    fairyAsked_ = ++fairyGeneration_;
    fairy_->write((position + "\n").toUtf8());
    fairy_->write(QString("go movetime %1\n").arg(times[variant_->level - 1]).toUtf8());
    emit variantGameChanged();
}

void Controller::stopFairy() {
    ++fairyGeneration_;
    fairyThinking_ = false;
    fairyReady_ = false;
    if (fairy_) {
        auto *process = fairy_;
        fairy_ = nullptr;
        process->write("quit\n");
        process->closeWriteChannel();
        if (!process->waitForFinished(1000))
            process->kill();
        process->deleteLater();
    }
}

void Controller::applyVariantMove(const v::Move &move) {
    auto &game = *variant_;
    const auto &before = game.positions.back();
    game.sans << qs(v::san(game.kind, before, move));
    game.positions.push_back(v::play(game.kind, before, move));
    game.moves.push_back(move);
    const auto &now = game.positions.back();
    auto end = v::outcome(game.kind, now);
    if (!end.over) {
        const auto key = v::repetitionKey(game.kind, now);
        int seen = 0;
        for (const auto &p : game.positions)
            seen += v::repetitionKey(game.kind, p) == key;
        if (seen >= 3)
            end = {true, 0, "répétition"};
    }
    if (end.over) {
        game.result = end.winner > 0 ? "1-0" : end.winner < 0 ? "0-1" : "1/2-1/2";
        static const QMap<QString, const char *> reasons{
            {"mat", QT_TR_NOOP("échec et mat")},        {"pat", QT_TR_NOOP("pat")},
            {"colline", QT_TR_NOOP("roi au centre")},   {"trois échecs", QT_TR_NOOP("trois échecs donnés")},
            {"explosion", QT_TR_NOOP("roi explosé")},    {"plus de pièces", QT_TR_NOOP("plus une pièce")},
            {"horde prise", QT_TR_NOOP("toute la horde est prise")}, {"arrivée", QT_TR_NOOP("roi arrivé")},
            {"50 coups", QT_TR_NOOP("règle des 50 coups")},
            {"répétition", QT_TR_NOOP("triple répétition")}};
        game.reason = tr(reasons.value(qs(end.reason), ""));
        emit message(end.winner == 0 ? tr("Nulle : %1.").arg(game.reason)
                                     : tr("%1 gagnent : %2.")
                                           .arg(end.winner > 0 ? tr("Les Blancs") : tr("Les Noirs"), game.reason));
    }
    emit variantGameChanged();
    fairyGo();
}

bool Controller::variantMove(const QString &uci) {
    if (!variant_ || !variant_->result.isEmpty())
        return false;
    const auto &p = variant_->positions.back();
    if (variant_->opponent && p.whiteToMove != variant_->humanWhite)
        return false;
    v::Move move;
    if (!v::parseUci(variant_->kind, p, uci.toStdString(), move))
        return false;
    applyVariantMove(move);
    return true;
}

QVariantList Controller::variantTargets(int square) const {
    QVariantList out;
    if (!variant_ || !variant_->result.isEmpty())
        return out;
    const char drop = square < 0 && square >= -5 ? pocketLetters[-square - 1] : 0;
    for (const auto &m : v::legalMoves(variant_->kind, variant_->positions.back()))
        if ((drop ? m.from < 0 && m.drop == drop : m.from == square) && !out.contains(m.to))
            out << m.to;
    return out;
}

void Controller::variantTakeBack() {
    if (!variant_ || variant_->moves.empty())
        return;
    // Contre le moteur, on revient au dernier trait du joueur.
    int plies = 1;
    if (variant_->opponent) {
        const bool humanToMove = variant_->positions.back().whiteToMove == variant_->humanWhite;
        plies = humanToMove ? 2 : 1;
    }
    for (int i = 0; i < plies && !variant_->moves.empty(); ++i) {
        variant_->moves.pop_back();
        variant_->positions.pop_back();
        variant_->sans.removeLast();
    }
    variant_->result.clear();
    variant_->reason.clear();
    ++fairyGeneration_; // un coup en préparation ne sera pas joué
    emit variantGameChanged();
    fairyGo();
}

void Controller::stopVariant() {
    stopFairy();
    variant_.reset();
    emit variantGameChanged();
}

QString Controller::variantPgn() const {
    if (!variant_)
        return {};
    const auto &game = *variant_;
    const auto engine = tr("Fairy-Stockfish (niveau %1)").arg(game.level);
    const auto you = tr("Vous");
    const auto white = game.opponent ? (game.humanWhite ? you : engine) : tr("Blancs");
    const auto black = game.opponent ? (game.humanWhite ? engine : you) : tr("Noirs");
    const auto result = game.result.isEmpty() ? QStringLiteral("*") : game.result;
    QString pgn = QString("[Event \"%1\"]\n[Site \"Trait64\"]\n[Date \"%2\"]\n[White \"%3\"]\n[Black \"%4\"]\n"
                          "[Result \"%5\"]\n[Variant \"%6\"]\n\n")
                      .arg(tr("Partie de variante"), QDate::currentDate().toString("yyyy.MM.dd"), white, black,
                           result, title(game.kind));
    QString line;
    for (int i = 0; i < game.sans.size(); ++i) {
        if (i % 2 == 0)
            line += QString::number(i / 2 + 1) + ". ";
        line += game.sans[i] + " ";
    }
    return pgn + line + result + "\n";
}

void Controller::exportVariant(const QString &url) {
    try {
        QFile file(localPath(url));
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            throw std::runtime_error(tr("Impossible d’écrire le fichier.").toStdString());
        file.write(variantPgn().toUtf8());
        emit message(tr("Partie exportée."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
