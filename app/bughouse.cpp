// SPDX-License-Identifier: AGPL-3.0-or-later
#include "bughouse.h"
#include <algorithm>

namespace t64 {
namespace v = variant;
namespace {
constexpr auto rules = v::Kind::Crazyhouse;
constexpr char pocketLetters[] = "PNBRQ";
QString text(const v::Position &p) { return QString::fromStdString(v::toFen(rules, p)); }

// Mat pour de bon : même une pièce de chaque sorte, reçue du partenaire, n'y changerait rien.
bool mated(v::Position p) {
    if (!v::inCheck(rules, p))
        return false;
    for (int i = 0; i < 5; ++i)
        p.pocket[size_t((p.whiteToMove ? 0 : 5) + i)] = 1;
    return v::legalMoves(rules, p).empty();
}
} // namespace

Bughouse::Bughouse(QObject *parent) : QObject(parent) {
    clock_.setInterval(200);
    connect(&clock_, &QTimer::timeout, this, &Bughouse::tick);
}
Bughouse::~Bughouse() { dropEngine(); }

QString Bughouse::start(const QList<bool> &people, int level, int minutes, const QString &engine) {
    stop();
    for (size_t i = 0; i < people_.size(); ++i)
        people_[i] = people.value(qsizetype(i), true);
    const bool bots = std::ranges::any_of(people_, [](bool human) { return !human; });
    if (bots && engine.isEmpty())
        return tr("Fairy-Stockfish est introuvable : installez-le, ou mettez une personne à chaque siège.");
    level_ = std::clamp(level, 1, 8);
    tables_ = {};
    for (auto &table : tables_)
        table.position = v::startPosition(rules);
    left_.fill(std::clamp(minutes, 1, 60) * 60000LL);
    winner_ = 0;
    reason_.clear();
    active_ = true;
    if (bots) {
        engine_ = new QProcess(this);
        connect(engine_, &QProcess::readyReadStandardOutput, this, [this] {
            buffer_ += engine_->readAllStandardOutput();
            for (qsizetype cut; engine_ && (cut = buffer_.indexOf('\n')) >= 0;) {
                const auto line = QString::fromUtf8(buffer_.left(cut)).trimmed();
                buffer_.remove(0, cut + 1);
                hear(line);
            }
        });
        connect(engine_, &QProcess::errorOccurred, this, [this] {
            const auto why = engine_ ? engine_->errorString() : QString();
            stop();
            emit failed(tr("Fairy-Stockfish ne répond pas : %1").arg(why));
        });
        engine_->start(engine, {});
        if (!engine_)
            return {}; // refusé sur-le-champ : l'échec est déjà annoncé
        engine_->write("uci\n");
    }
    since_.start();
    clock_.start();
    emit changed();
    emit ticked();
    return {};
}

void Bughouse::stop() {
    clock_.stop();
    dropEngine();
    active_ = false;
    winner_ = 0;
    emit changed();
}

void Bughouse::dropEngine() {
    ready_ = false;
    thinking_ = -1;
    buffer_.clear();
    auto *engine = std::exchange(engine_, nullptr);
    if (!engine)
        return;
    engine->disconnect(this);
    engine->write("quit\n");
    engine->closeWriteChannel();
    connect(engine, &QProcess::finished, engine, &QObject::deleteLater);
    QTimer::singleShot(800, engine, &QProcess::kill); // s'il n'a pas obéi
}

void Bughouse::hear(const QString &line) {
    if (line == "uciok") {
        engine_->write(QString("setoption name UCI_Variant value crazyhouse\nsetoption name Skill Level value %1\nisready\n").arg((level_ - 1) * 3 - 1).toUtf8());
    } else if (line == "readyok") {
        ready_ = true;
        think();
    } else if (line.startsWith("bestmove ")) {
        const int table = std::exchange(thinking_, -1);
        v::Move move;
        // La réserve a pu se remplir pendant qu'il cherchait : son coup reste jouable.
        if (active_ && table >= 0 && !people_[size_t(seat(table))] &&
            v::parseUci(rules, tables_[size_t(table)].position, line.section(' ', 1, 1).toStdString(), move)) {
            asked_.clear();
            play(table, move);
        } else {
            asked_ = table >= 0 ? text(tables_[size_t(table)].position) : QString();
            think();
        }
    }
}

// Le moteur sert les deux tables à tour de rôle. Une position où il n'a rien trouvé à jouer
// n'est redemandée que lorsqu'elle change.
void Bughouse::think() {
    if (!active_ || !ready_ || thinking_ >= 0)
        return;
    int best = -1;
    for (int table = 0; table < 2; ++table) {
        const int who = seat(table);
        if (people_[size_t(who)] || text(tables_[size_t(table)].position) == asked_)
            continue;
        if (best < 0 || left_[size_t(who)] < left_[size_t(seat(best))]) // le plus pressé d'abord
            best = table;
    }
    if (best < 0)
        return;
    thinking_ = best;
    const auto time = std::min<qint64>(200 + 120 * level_, left_[size_t(seat(best))] / 40 + 20);
    engine_->write(QString("position fen %1\ngo movetime %2\n").arg(text(tables_[size_t(best)].position)).arg(time).toUtf8());
}

bool Bughouse::move(int table, const QString &uci) {
    v::Move move;
    if (!active_ || table < 0 || table > 1 || !people_[size_t(seat(table))] ||
        !v::parseUci(rules, tables_[size_t(table)].position, uci.toStdString(), move))
        return false;
    play(table, move);
    return true;
}

void Bughouse::play(int table, const v::Move &move) {
    tick();
    if (!active_)
        return;
    auto &here = tables_[size_t(table)], &there = tables_[size_t(1 - table)];
    const auto before = here.position;
    here.moves << QString::fromStdString(v::san(rules, before, move));
    here.last = move;
    here.position = v::play(rules, before, move);
    // La prise change de table : elle garde sa couleur, qui est celle du partenaire.
    const size_t mine = before.whiteToMove ? 0 : 5;
    for (size_t i = 0; i < 5; ++i)
        if (here.position.pocket[mine + i] > before.pocket[mine + i]) {
            --here.position.pocket[mine + i];
            ++there.position.pocket[5 - mine + i];
        }
    if (mated(here.position)) {
        const bool whiteWon = before.whiteToMove;
        end((table == 0) == whiteWon ? 1 : 2, tr("échec et mat"));
        return;
    }
    emit changed();
    think();
}

void Bughouse::tick() {
    if (!active_)
        return;
    const auto spent = since_.restart();
    for (int table = 0; table < 2; ++table) {
        const int who = seat(table);
        left_[size_t(who)] = std::max<qint64>(0, left_[size_t(who)] - spent);
        if (!left_[size_t(who)]) {
            // Les Blancs de la première table jouent avec les Noirs de la seconde.
            const bool first = who == 0 || who == 3;
            end(first ? 2 : 1, tr("temps écoulé"));
            return;
        }
    }
    emit ticked();
}

void Bughouse::end(int winner, const QString &reason) {
    active_ = false;
    clock_.stop();
    dropEngine();
    winner_ = winner;
    reason_ = reason;
    emit changed();
    emit ticked();
}

QVariantList Bughouse::targets(int table, int square) const {
    QVariantList out;
    if (!active_ || table < 0 || table > 1 || !people_[size_t(seat(table))])
        return out;
    const char drop = square < 0 && square >= -5 ? pocketLetters[-square - 1] : 0;
    for (const auto &m : v::legalMoves(rules, tables_[size_t(table)].position))
        if ((drop ? m.from < 0 && m.drop == drop : m.from == square) && !out.contains(m.to))
            out << m.to;
    return out;
}

QVariantMap Bughouse::state() const {
    QVariantList tables;
    for (const auto &table : tables_) {
        const auto &p = table.position;
        QVariantList cells, pockets;
        for (int i = 0; i < 64; ++i) {
            const char c = p.board[size_t((7 - i / 8) * 8 + i % 8)];
            cells << (c ? QString(c >= 'a' ? 'b' : 'w') + QChar(std::toupper(c)) : QString());
        }
        for (const int count : p.pocket)
            pockets << count;
        tables << QVariantMap{{"cells", cells}, {"pockets", pockets}, {"whiteToMove", p.whiteToMove},
                              {"from", table.last.from}, {"to", table.last.to}, {"last", table.moves.value(table.moves.size() - 1)}};
    }
    QVariantList people;
    for (const bool human : people_)
        people << human;
    return {{"active", active_}, {"started", active_ || winner_ != 0}, {"tables", tables}, {"people", people}, {"winner", winner_}, {"reason", reason_}};
}
QVariantList Bughouse::clocks() const {
    QVariantList out;
    for (const auto ms : left_)
        out << int((ms + 999) / 1000);
    return out;
}
} // namespace t64
