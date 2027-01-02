// SPDX-License-Identifier: AGPL-3.0-or-later
// Le moteur sur la position affichée, et la partie contre lui.
#include "controller.h"
#include "helpers.h"
#include "accuracy.h"
#include "bookfile.h"
#include "discovery.h"
#include "hardware.h"
#include "scheduling.h"
#include "styles.h"
#include <QDir>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QDate>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <thread>
using t64::require;

QStringList Controller::detectEngines(bool everywhere) const {
#ifdef Q_OS_ANDROID
    // Android n'exécute que les fichiers du dossier des bibliothèques de l'APK : Stockfish
    // y est livré sous le nom libstockfish.so, et ce dossier change à chaque mise à jour.
    if (const auto bundled = QCoreApplication::applicationDirPath() + "/libstockfish.so"; QFileInfo(bundled).isExecutable())
        return {bundled};
#endif
    // Les moteurs installés depuis le catalogue vivent dans le dossier des données.
    return t64::findEngines(
        t64::engineSearchFolders(QDir::homePath(), qEnvironmentVariable("PATH"), {dataPath_ + "/content"}, everywhere));
}
QString Controller::useDetectedEngine() {
    const auto found = detectEngines();
    foundEngines_ = found;
    if (found.isEmpty()) {
        emit message(tr("Aucun moteur trouvé sur cette machine. Installez Stockfish, ou indiquez son "
                        "emplacement avec « Parcourir »."),
                     true);
        return {};
    }
    setPreference("enginePath", found.first());
    emit message(tr("Moteur trouvé : ") + found.first());
    return found.first();
}
void Controller::startEngine() {
    if (maiaStyle()) {
        // Maia joue sans moteur : celui de l'analyse n'a plus rien à chercher.
        engine_.stop();
        requestEngine();
        return;
    }
    // Les tables répondent seules : le moteur ne se lance que le jour où l'une d'elles manque.
    if (tablesPlay() && !tablePlay_.contains("missing")) {
        engine_.shutdown();
        requestEngine();
        return;
    }
    // L'adversaire peut être un autre moteur que celui de l'analyse.
    const auto setup = engineSetup(playing_ && endgame_.isEmpty() ? settings_.value("playEngine").toString() : QString());
    auto options = setup["uciOptions"].toMap();
    // Une finale se joue contre un moteur sans retenue, un mini-jeu à la force choisie.
    const bool exercise = playing_ && !endgame_.isEmpty();
    const int exerciseElo = endgame_.value("elo").toInt();
    const bool human = humanStyle();
    if (!playing_ || human || exercise)
        options["UCI_LimitStrength"] = false;
    // Les probabilités gain / nulle / perte, quand le moteur sait les donner (Stockfish,
    // Lc0) : elles s'affichent à côté de l'évaluation. Un moteur qui ne connaît pas
    // l'option ne la reçoit pas.
    if (!options.contains("UCI_ShowWDL"))
        options["UCI_ShowWDL"] = true;
    lineCache_.clear();
    lineCacheOrder_.clear();
    // L'adversaire « humain » joue à pleine force sur quatre suites, puis choisit lui-même.
    engine_.setLimitElo(exercise ? exerciseElo : playing_ && !human ? playElo() : 0);
    engine_.start(setup["enginePath"].toString(), setup["threads"].toInt(), setup["hash"].toInt(),
                  human ? (QStringList{"attacker", "trapper", "defender"}.contains(playRule()) ? 8 : 4) : settings_.value("multiPV", 3).toInt(),
                  playing_ && !human && !exercise && !rival_.active ? settings_.value("skill", 12).toInt() : 20,
                  setup["syzygyPath"].toString(), options);
    if (analysis_ || playing_)
        requestEngine();
}
void Controller::setEngineLines(int count) {
    const int lines = std::clamp(count, 1, t64::Uci::maxLines);
    if (settings_.value("multiPV", 3).toInt() == lines)
        return;
    setPreference("multiPV", lines);
    if (analysis_ && !playing_)
        linesRestart_.start();
}
int Controller::engineThreads() const {
    // Plus de fils que de cœurs ralentit le moteur : on borne à ce que la machine a.
    const int cores = std::max(1, int(std::thread::hardware_concurrency()));
    return std::clamp(settings_.value("threads", t64::recommendedThreads()).toInt(), 1, cores);
}
int Controller::engineHashMb() const {
    // Une table plus grande que la mémoire fait échanger la machine. Mémoire inconnue
    // (0) : on fait confiance au réglage.
    const auto memory = t64::installedMemoryMb();
    const int wanted = settings_.value("hash", t64::recommendedHashMb()).toInt();
    return memory > 0 ? int(std::min<long long>(wanted, memory * 3 / 4)) : wanted;
}
QString Controller::positionCommand() const {
    QStringList moves;
    for (int n = node_; n > 0; n = game_.nodes[n].parent)
        moves.prepend(qs(game_.nodes[n].uci));
    return "position fen " + qs(game_.nodes[0].fen) +
           (moves.empty() ? QString() : " moves " + moves.join(' '));
}
void Controller::forgetEngineLines() {
    engineLines_.clear();
    heldEval_.clear();
}
void Controller::askEngineReply() {
    if (tablesPlay() && !engine_.running()) {
        startEngine(); // une table manque : le moteur n'avait pas encore servi
        return;
    }
    // L'adversaire « humain » calcule moins loin à bas niveau : il voit les menaces
    // immédiates, pas les combinaisons profondes.
    const int elo = playElo();
    const int depth = humanStyle() && elo > 0 && elo < 2600 ? std::clamp(elo / 150, 4, 17) : settings_.value("analysisDepth", 0).toInt();
    engine_.analyse(qs(game_.nodes[node_].fen), positionCommand(), true, playMoveTime(), depth, game_.chess960);
}
void Controller::requestEngine() {
    askWitness();
    if (trainingActive() || playingOnline() || (away_ && !playing_))
        return;
    engine_.setSearchMoves(playing_ || threatActive() ? QStringList() : searchMoves());
    if (playing_) {
        if (askTables())
            return;
        auto b = game_.boardAt(node_);
        maiaTurn();
        if ((b.sideToMove() == chess::Color::WHITE) != humanWhite_ && (!maiaGame_.kind.isEmpty() || !playPersonaMove())) {
            if (maiaStyle()) {
                playMaiaMove();
                return;
            }
            askEngineReply();
        }
    } else if (analysis_) {
        // La menace : la même position, le trait rendu à l'adversaire. Ce que le moteur
        // y trouve est ce qui arriverait si l'on passait son tour.
        auto fen = qs(game_.nodes[node_].fen);
        auto command = positionCommand();
        if (threatActive()) {
            auto fields = fen.split(' ');
            fields[1] = fields[1] == "w" ? "b" : "w";
            fields[3] = "-";
            fen = fields.join(' ');
            command = "position fen " + fen;
        }
        engineFen_ = fen;
        if (const auto cached = lineCache_.value(fen); !cached.isEmpty() && searchMoves().isEmpty())
            engineLines_ = cached;
        requestCloud(fen);
        emit engineChanged();
        engine_.analyse(fen, command, false, 800, settings_.value("analysisDepth", 0).toInt(),
                        game_.chess960);
    }
}
// À force limitée, le moteur joue à un rythme humain : de la moitié à une fois et demie
// le temps réglé, au lieu d'un coup toutes les secondes pile.
int Controller::playMoveTime() const {
    const int base = settings_.value("moveTime", 1000).toInt();
    if (playElo() <= 0)
        return base;
    return std::max(100, int(base * (0.5 + QRandomGenerator::global()->generateDouble())));
}
void Controller::playEngineMove(const QString &move, const QString &fen) {
    if (!playing_ || fen != qs(game_.nodes[node_].fen))
        return;
    // Jamais à la place du joueur : un résultat d'analyse arrivé en retard peut porter
    // sur la même position que la partie, mais au trait du joueur.
    if ((game_.boardAt(node_).sideToMove() == chess::Color::WHITE) == humanWhite_)
        return;
    try {
        if (clockRunning_) {
            tickClock();
            if (!clockRunning_)
                return;
        }
        const bool white = game_.boardAt(node_).sideToMove() == chess::Color::WHITE;
        auto candidate = game_;
        const int target = candidate.play(node_, move.toStdString());
        remember();
        game_ = std::move(candidate);
        node_ = target;
        clearReview();
        afterClockMove(white);
        refresh(true);
        playPremove();
    } catch (const std::exception &e) {
        stopPlaying();
        fail(e);
        refresh();
    }
}
QString Controller::playerLabel(const std::string &name, bool white) const {
    if (name.empty() || name == "?" || name == "Blancs" || name == "Noirs")
        return white ? tr("Blancs") : tr("Noirs");
    return qs(name);
}
bool Controller::humanStyle() const {
    if (sparring_)
        return playing_ && !maiaStyle();
    if (rival_.active)
        return playing_ && (rival_.style == "human" || !rival_.rule.isEmpty());
    return playing_ && endgame_.isEmpty() &&
           (leagueGame_.elo || !playRule().isEmpty() || settings_.value("playStyle", "engine").toString() == "human");
}
int Controller::playElo() const {
    if (sparring_)
        return sparElo_;
    if (leagueGame_.elo)
        return leagueGame_.elo;
    if (rival_.active)
        return rival_.rule.isEmpty() ? rival_.elo : ruleElo(rival_.elo);
    const int elo = settings_.value("playElo", 0).toInt();
    return playRule().isEmpty() ? elo : ruleElo(elo);
}
// La règle de l'adversaire : « tiring » se fatigue, « generous » se laisse impressionner ;
// « attacker », « trapper » et « defender » ont un style (styles.h).
QString Controller::playRule() const {
    if (rival_.active)
        return playing_ ? rival_.rule : QString();
    return playing_ && !sparring_ && !leagueGame_.elo && endgame_.isEmpty() ? settings_.value("playRule").toString() : QString();
}
int Controller::ruleElo(int base) const {
    base = base > 0 ? base : 2800;
    int lost = 70 * rulePraise_;
    if (playRule() == "tiring") {
        int plies = 0;
        for (int n = node_; n > 0; n = game_.nodes[n].parent)
            ++plies;
        lost = 50 * (plies / 2);
    }
    return std::max(400, base - lost);
}
// Le coup du moteur « humain » : une des suites trouvées, tirée selon les chances qu'elle
// perd face à la meilleure et le niveau réglé. Un débutant laisse passer bien plus.
void Controller::chooseHumanMove(const QString &fen, const QVariantList &lines) {
    if (!playing_ || fen != qs(game_.nodes[node_].fen) || lines.isEmpty())
        return;
    const bool white = game_.boardAt(node_).sideToMove() == chess::Color::WHITE;
    auto win = [white](const QVariantMap &line) {
        const double forWhite = line["scoreType"] == "mate" ? (line["winner"].toInt() > 0 ? 100 : 0)
                                                            : t64::winPercent(line["cp"].toDouble());
        return white ? forWhite : 100 - forWhite;
    };
    std::vector<double> losses;
    QStringList moves;
    const double best = win(lines.first().toMap());
    for (const auto &value : lines) {
        const auto line = value.toMap();
        const auto first = line["uci"].toString().section(' ', 0, 0);
        if (first.isEmpty())
            continue;
        moves << first;
        losses.push_back(best - win(line));
    }
    if (moves.isEmpty())
        return;
    const auto style = playRule() == "attacker"   ? t64::PlayStyle::Attacker
                       : playRule() == "trapper"  ? t64::PlayStyle::Trapper
                       : playRule() == "defender" ? t64::PlayStyle::Defender
                                                  : t64::PlayStyle::None;
    if (playRule() == "generous" && ruleHeld_ >= 0) {
        // Ce que le dernier coup du joueur a laissé filer. Une bévue rend confiance au moteur.
        const double gift = best - ruleHeld_;
        rulePraise_ = gift <= 2 ? rulePraise_ + 1 : gift > 10 ? std::max(0, rulePraise_ - 2) : rulePraise_;
    }
    int elo = playElo();
    elo = elo > 0 ? elo : 2900;
    // Pendule presque vide : on se trompe plus, comme tout le monde.
    const auto left = white ? whiteMs_ : blackMs_;
    if (clockRunning_ && left < 15000)
        elo -= 300;
    // Le caractère départage les coups proches : ce qui perd vraiment reste écarté.
    if (style != t64::PlayStyle::None) {
        const auto board = game_.boardAt(node_);
        for (size_t i = 0; i < losses.size(); ++i)
            if (losses[i] < 15)
                losses[i] -= t64::styleBonus(board, chess::uci::uciToMove(board, moves[qsizetype(i)].toStdString()), style);
        const double least = *std::ranges::min_element(losses);
        for (auto &loss : losses)
            loss -= least;
    }
    const int chosen = t64::humanChoice(losses, elo, QRandomGenerator::global()->generateDouble());
    ruleHeld_ = best - losses[size_t(chosen)];
    playEngineMove(moves[chosen], fen);
}
// Tant que la partie suit les siennes, le joueur imité joue ses propres coups, tirés selon
// leur fréquence dans ses parties de la bibliothèque.
void Controller::playBookReply(const QString &uci) {
    const auto fen = qs(game_.nodes[node_].fen);
    // Le temps que ce coup « réfléchisse », le moteur pourrait finir une recherche sur la
    // même position et jouer le sien à la place : la position lui est réservée.
    personaFen_ = fen;
    QTimer::singleShot(std::min(playMoveTime(), 1500), this, [this, uci, fen] {
        if (personaFen_ == fen)
            personaFen_.clear();
        playEngineMove(uci, fen);
    });
}
bool Controller::playPersonaMove() {
    if (leagueGame_.elo)
        return false; // un rival de ligue joue ses propres ouvertures
    if (rival_.active) {
        const auto uci = rivalLine();
        if (!uci.isEmpty())
            playBookReply(uci);
        return !uci.isEmpty();
    }
    if (const auto uci = repertoireReply(); !uci.isEmpty()) {
        playBookReply(uci);
        return true;
    }
    const auto persona = sparring_ ? QString() : settings_.value("playPersona").toString().trimmed();
    if ((persona.isEmpty() && !sparring_) || game_.nodes[0].fen != chess::constants::STARTPOS)
        return false;
    if (sparring_) {
        personaNames_ = sparNames_;
        personaFor_.clear();
    } else if (persona != personaFor_) {
        personaFor_ = persona;
        personaNames_.clear();
    }
    QStringList path;
    for (int n = node_; n > 0; n = game_.nodes[n].parent)
        path.prepend(qs(game_.nodes[n].uci));
    QVariantList moves;
    try {
        if (personaNames_.isEmpty())
            personaNames_ = db_->playerSpellings(persona);
        moves = db_->opponentTree(personaNames_, !humanWhite_, path)["moves"].toList();
    } catch (const std::exception &e) {
        qWarning("playPersonaMove : %s", e.what());
        return false;
    }
    if (moves.isEmpty())
        return false;
    std::vector<double> weights;
    const auto today = QDate::currentDate();
    for (const auto &m : moves) {
        // Un coup abandonné depuis des années ne revient que rarement.
        const auto last = QDate::fromString(m.toMap()["last"].toString(), "yyyy.MM.dd");
        const double years = last.isValid() ? std::clamp(double(last.daysTo(today)) / 365, 0., 6.) : 1;
        weights.push_back(m.toMap()["games"].toDouble() * std::pow(.5, years));
    }
    playBookReply(moves[t64::weightedChoice(weights, QRandomGenerator::global()->generateDouble())]
                      .toMap()["uci"].toString());
    return true;
}
void Controller::requestCloud(const QString &fen) {
    cloudTimer_.stop();
    if (!settings_.value("cloudEval", false).toBool() || threatActive() || game_.chess960)
        return;
    if (cloudCache_.contains(fen)) {
        cloudEval_ = cloudCache_.value(fen);
        return;
    }
    if (!cloud_) {
        cloud_ = new t64::OpeningExplorer(this);
        cloudTimer_.setSingleShot(true);
        cloudTimer_.setInterval(400);
        connect(&cloudTimer_, &QTimer::timeout, this, [this] { cloud_->query("cloud", cloudFen_); });
        connect(cloud_, &t64::OpeningExplorer::ready, this, [this](const QVariantMap &report) {
            QVariantMap found{{"fen", cloudFen_}};
            const auto moves = report["moves"].toList();
            if (!moves.isEmpty()) {
                const auto best = moves.front().toMap();
                found.insert({{"depth", report["depth"]}, {"eval", best["eval"]}, {"line", best["line"]},
                              {"uci", best["uci"]}});
            }
            if (cloudCache_.size() >= 500)
                cloudCache_.clear();
            cloudCache_.insert(cloudFen_, found);
            cloudEval_ = found;
            emit engineChanged();
        });
        // Hors ligne ou limité : rien à montrer, et l'on ne redemande pas cette position.
        connect(cloud_, &t64::OpeningExplorer::failed, this,
                [this](const QString &) { cloudCache_.insert(cloudFen_, {{"fen", cloudFen_}}); });
    }
    cloud_->cancel();
    cloudFen_ = fen;
    cloudTimer_.start();
}
void Controller::toggleThreat() {
    if (trainingActive() || playing_ || localGame_)
        return;
    if (threatActive())
        threatNode_ = -1;
    else {
        if (game_.boardAt(node_).inCheck()) {
            emit message(tr("Le camp au trait est en échec : il n’y a pas de menace à montrer."));
            return;
        }
        if (!analysis_)
            toggleAnalysis();
        if (!analysis_)
            return;
        threatNode_ = node_;
    }
    forgetEngineLines();
    requestEngine();
    refresh();
}
void Controller::toggleAnalysis() {
    if (trainingActive() || playingOnline())
        return;
    comparison_.stop();
    cancelReview();
    clockRunning_ = false;
    localGame_ = false;
    clock_.stop();
    playing_ = false;
    analysis_ = !analysis_;
    if (analysis_) {
        // Restart to restore full strength after a reduced-skill playing session.
        startEngine();
        requestEngine();
    } else {
        engine_.stop();
        forgetEngineLines();
    }
    refresh();
}
void Controller::addEngineLine(int index) {
    try {
        require(index >= 0 && index < engineLines_.size(), "Ligne indisponible.");
        require(!threatActive(), "Une menace n’est pas une suite jouable : c’est à vous de jouer.");
        auto line = engineLines_[index].toMap();
        require(line["fen"].toString() == qs(game_.nodes[node_].fen),
                "Cette analyse correspond à une autre position.");
        require(!trainingActive(), "Terminez l’entraînement.");
        remember();
        int n = node_;
        for (const auto &m : line["uci"].toString().split(' ', Qt::SkipEmptyParts))
            n = game_.play(n, m.toStdString());
        refresh(true);
    } catch (const std::exception &e) {
        fail(e);
    }
}
// Ce que chaque partie remet à zéro, avec ou sans pendule.
void Controller::beginPlay() {
    leagueGame_ = std::exchange(nextLeague_, {});
    rival_ = std::exchange(nextRival_, {});
    rulePraise_ = 0;
    ruleHeld_ = -1;
    takenBack_.clear();
    savedMoves_.clear();
    ++takeBackRun_;
    coachBefore_.clear();
    coachAfter_.clear();
    coachNode_ = 0;
}
void Controller::playComputer(bool humanWhite, bool spar) {
    if (trainingActive())
        return;
    sparring_ = spar;
    beginPlay();
    maiaGame_ = std::exchange(nextMaia_, {});
    maiaGame_.start = node_;
    duoFen_.clear();
    duoPiece_.clear();
    comparison_.stop();
    cancelReview();
    clockRunning_ = false;
    localGame_ = false;
    clock_.stop();
    humanWhite_ = humanWhite;
    playing_ = true;
    analysis_ = false;
    flipped_ = !humanWhite;
    lastClock_ = {};
    premoveFrom_ = premoveTo_ = -1;
    drawOfferedAt_ = -100;
    nearbyPlaying_ = false;
    startEngine();
    refresh();
}
void Controller::stopPlaying() {
    premoveFrom_ = premoveTo_ = -1;
    drawOfferedAt_ = -100;
    comparison_.stop();
    clockRunning_ = false;
    localGame_ = false;
    clock_.stop();
    playing_ = false;
    sparring_ = false;
    team_ = {};
    endVoiceGame();
    endgame_.clear();
    maiaGame_ = {};
    personaFen_.clear();
    analysis_ = false;
    analysisTimer_.stop();
    engine_.stop();
    forgetEngineLines();
    refresh();
}
// Reprendre : contre le moteur, on revient au dernier trait du joueur (son coup et la réponse
// du moteur) ; à deux, d'un seul coup. La suite reprise est effacée, Ctrl+Z la rend.
void Controller::takeBack() {
    if (!(playing_ || localGame_) || node_ <= 0)
        return;
    int target = game_.nodes[node_].parent;
    if (playing_)
        while (target > 0 && (game_.boardAt(target).sideToMove() == chess::Color::WHITE) != humanWhite_)
            target = game_.nodes[target].parent;
    if (playing_ && (game_.boardAt(target).sideToMove() == chess::Color::WHITE) != humanWhite_)
        return;
    if (!takeBacksLeft()) {
        emit message(tr("Plus de reprise : ce coup est joué."));
        return;
    }
    if (clockRunning_) {
        tickClock();
        if (!clockRunning_)
            return;
    }
    engine_.stop();
    premoveFrom_ = premoveTo_ = -1;
    remember();
    int first = node_;
    while (game_.nodes[first].parent != target)
        first = game_.nodes[first].parent;
    takenBack_.push_back({qs(game_.nodes[target].fen), qs(game_.nodes[first].uci)});
    game_.removeVariation(first);
    node_ = target;
    game_.tags["Result"] = "*";
    clearReview();
    refresh(true);
}
