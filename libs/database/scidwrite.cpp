// SPDX-License-Identifier: AGPL-3.0-or-later
// L'écriture d'une base SCID 4. La disposition suit celle que SCID 4.7 produit : les
// fichiers de tests/scid, écrits par lui, servent de modèle octet par octet.
#include "basewriter.h"
#include "scid_p.h"
#include <QByteArray>
#include <QFileInfo>
#include <QSaveFile>
#include <algorithm>
#include <array>
#include <bit>
#include <unordered_map>

namespace t64 {
namespace {
using scid::detail::follow;
using scid::detail::Lists;
constexpr qint64 blockSize = 131072; // une partie ne chevauche jamais deux blocs

void put(QByteArray &out, quint64 value, int bytes) {
    for (int shift = 8 * (bytes - 1); shift >= 0; shift -= 8)
        out += char(value >> shift);
}

std::string tag(const Game &game, const char *name) {
    const auto found = game.tags.find(name);
    return found == game.tags.end() ? std::string() : found->second;
}
int number(const std::string &text, int highest) {
    int value = 0;
    for (const char c : text) {
        if (c < '0' || c > '9' || value > highest)
            break;
        value = value * 10 + c - '0';
    }
    return value > highest ? 0 : value;
}
// Un texte ramené à `bytes` octets sans couper un caractère UTF-8 en deux.
std::string fit(std::string text, size_t bytes) {
    std::replace(text.begin(), text.end(), '\0', ' ');
    if (text.size() > bytes) {
        while (bytes && (text[bytes] & 0xC0) == 0x80)
            --bytes;
        text.resize(bytes);
    }
    return text;
}

unsigned packedDate(const std::string &text) {
    if (text.size() < 4)
        return 0;
    const unsigned year = number(text.substr(0, 4), 2047);
    const unsigned month = text.size() >= 7 ? number(text.substr(5, 2), 12) : 0;
    const unsigned day = text.size() >= 10 ? number(text.substr(8, 2), 31) : 0;
    return year << 9 | month << 5 | day;
}
// La date du tournoi tient sur trois bits d'année, comptés autour de celle de la partie.
unsigned dates(const Game &game) {
    const unsigned date = packedDate(tag(game, "Date")), event = packedDate(tag(game, "EventDate"));
    const int gap = int(event >> 9) - int(date >> 9);
    return event && date >> 9 && std::abs(gap) <= 3 ? unsigned(gap + 4) << 29 | (event & 511) << 20 | date : date;
}
// « A00 » vaut 1, et chaque code suivant 131 de plus : SCID range ses sous-codes entre deux.
unsigned ecoCode(const std::string &text) {
    if (text.size() < 3 || text[0] < 'A' || text[0] > 'E' || !isdigit(static_cast<unsigned char>(text[1])) ||
        !isdigit(static_cast<unsigned char>(text[2])))
        return 0;
    return ((text[0] - 'A') * 100 + (text[1] - '0') * 10 + text[2] - '0') * 131 + 1;
}
// Les compteurs de la fiche n'ont que quatre bits : exacts jusqu'à dix, puis par paliers.
unsigned shortCount(int n) {
    return n <= 10 ? n : n <= 12 ? 10 : n <= 17 ? 11 : n <= 24 ? 12 : n <= 34 ? 13 : n <= 44 ? 14 : 15;
}

// Le matériel d'une position, deux bits par sorte de pièce et quatre pour les pions.
unsigned material(const chess::Board &board) {
    unsigned value = 0;
    int shift = 0;
    for (const auto color : {chess::Color::BLACK, chess::Color::WHITE})
        for (const auto type : {chess::PieceType::PAWN, chess::PieceType::KNIGHT, chess::PieceType::BISHOP,
                                chess::PieceType::ROOK, chess::PieceType::QUEEN}) {
            const bool pawn = type == chess::PieceType::PAWN;
            value |= unsigned(std::min(board.pieces(type, color).count(), pawn ? 15 : 3)) << shift;
            shift += pawn ? 4 : 2;
        }
    return value;
}
// Les pions encore sur leur case de départ, de a2 (bit 15) à h7 (bit 0).
unsigned homePawns(const chess::Board &board) {
    unsigned mask = 0;
    const auto white = board.pieces(chess::PieceType::PAWN, chess::Color::WHITE).getBits(),
               black = board.pieces(chess::PieceType::PAWN, chess::Color::BLACK).getBits();
    for (int file = 0; file < 8; ++file) {
        mask |= unsigned(white >> (8 + file) & 1) << (15 - file);
        mask |= unsigned(black >> (48 + file) & 1) << (7 - file);
    }
    return mask;
}

// Une des quatre listes de noms, dans l'ordre où les parties les demandent.
struct Names {
    std::unordered_map<std::string, unsigned> ids;
    std::vector<unsigned> uses;
    unsigned id(const std::string &name, unsigned limit) {
        const auto [found, fresh] = ids.try_emplace(name, unsigned(uses.size()));
        if (fresh) {
            if (uses.size() >= limit)
                throw std::runtime_error("Trop de noms différents pour une base SCID.");
            uses.push_back(0);
        }
        ++uses[found->second];
        return found->second;
    }
};

// L'ordre de SCID : le premier octet sans signe, les suivants avec.
bool before(const std::string &a, const std::string &b) {
    if (a.empty() || b.empty() || a[0] != b[0])
        return static_cast<unsigned char>(a.empty() ? 0 : a[0]) < static_cast<unsigned char>(b.empty() ? 0 : b[0]);
    for (size_t i = 1;; ++i) {
        const int x = i < a.size() ? static_cast<signed char>(a[i]) : 0,
                  y = i < b.size() ? static_cast<signed char>(b[i]) : 0;
        if (x != y || !x)
            return x < y;
    }
}

class ScidWriter : public BaseWriter {
  public:
    explicit ScidWriter(const QString &stem)
        : index_(stem + ".si4"), names_(stem + ".sn4"), games_(stem + ".sg4") {
        for (auto *file : {&index_, &names_, &games_})
            if (!file->open(QIODevice::WriteOnly))
                throw std::runtime_error(file->errorString().toStdString());
        save(index_, header());
    }

    void add(const Game &game) override {
        if (written_ >= 16777214)
            throw std::runtime_error("Une base SCID s’arrête à seize millions de parties.");
        QByteArray record;
        Counts counts;
        try {
            encode(game, record, counts);
        } catch (const Unwritable &) {
            throw;
        } catch (const std::exception &e) {
            throw Unwritable(e.what());
        }
        if (record.size() >= blockSize)
            throw Unwritable("Partie trop longue pour SCID.");
        if (const qint64 left = blockSize - size_ % blockSize; left < record.size()) {
            save(games_, QByteArray(left, '\0'));
            size_ += left;
        }
        if (size_ + record.size() >= 0xFFFFFFFFll)
            throw std::runtime_error("Une base SCID s’arrête à quatre gigaoctets de parties.");
        const auto name = [&](int kind, const char *key, unsigned limit) {
            const auto text = fit(tag(game, key), 255);
            return lists_[kind].id(text.empty() ? "?" : text, limit);
        };
        const unsigned white = name(0, "White", 1048575), black = name(0, "Black", 1048575),
                       event = name(1, "Event", 524287), site = name(2, "Site", 524287),
                       round = name(3, "Round", 262143);
        QByteArray entry;
        entry.reserve(47);
        put(entry, quint64(size_), 4);
        put(entry, record.size() & 0xFFFF, 2);
        put(entry, record.size() >> 9 & 0x80, 1);
        put(entry, (counts.customStart ? 1 : 0) | (counts.promotion ? 2 : 0) | (counts.underPromotion ? 4 : 0), 2);
        put(entry, white >> 16 << 4 | black >> 16, 1);
        put(entry, white, 2);
        put(entry, black, 2);
        put(entry, event >> 16 << 5 | site >> 16 << 2 | round >> 16, 1);
        put(entry, event, 2);
        put(entry, site, 2);
        put(entry, round, 2);
        const auto result = tag(game, "Result");
        const unsigned outcome = result == "1-0" ? 1 : result == "0-1" ? 2 : result == "1/2-1/2" ? 3 : 0;
        put(entry, outcome << 12 | shortCount(counts.nags) << 8 | shortCount(counts.comments) << 4 |
                       shortCount(counts.variations), 2);
        put(entry, ecoCode(tag(game, "ECO")), 2);
        put(entry, dates(game), 4);
        put(entry, number(tag(game, "WhiteElo"), 4000), 2);
        put(entry, number(tag(game, "BlackElo"), 4000), 2);
        put(entry, counts.material, 4); // l'octet de tête, une ligne d'ouverture connue de SCID, reste à zéro
        const int plies = std::min(counts.plies, 1023);
        put(entry, plies & 255, 1);
        put(entry, unsigned(plies >> 8) << 6 | counts.homeMoves, 1);
        entry.append(reinterpret_cast<const char *>(counts.home.data()), 8);
        save(index_, entry);
        save(games_, record);
        size_ += record.size();
        ++written_;
    }

    void finish() override {
        save(names_, nameFile());
        if (!index_.seek(0))
            throw std::runtime_error(index_.errorString().toStdString());
        save(index_, header());
        // L'index en dernier : sans lui, rien ne se présente comme une base.
        for (auto *file : {&games_, &names_, &index_})
            if (!file->commit())
                throw std::runtime_error(file->errorString().toStdString());
    }

  private:
    struct Counts {
        bool customStart = false, promotion = false, underPromotion = false;
        int nags = 0, comments = 0, variations = 0, plies = 0;
        unsigned material = 0, homeMoves = 0;
        std::array<unsigned char, 8> home{};
    };

    static void save(QSaveFile &file, const QByteArray &bytes) {
        if (file.write(bytes) != bytes.size())
            throw std::runtime_error(file.errorString().toStdString());
    }

    QByteArray header() const {
        QByteArray head("Scid.si\0", 8);
        put(head, 400, 2);
        put(head, 0, 4);        // sorte de base : aucune en particulier
        put(head, written_, 3);
        put(head, 1, 3);        // la partie ouverte d'office
        head.append(108 + 54, '\0'); // description, puis noms des six marques personnelles
        return head;
    }

    QByteArray nameFile() const {
        QByteArray out("Scid.sn\0", 8);
        put(out, 0, 4);
        for (const auto &list : lists_)
            put(out, list.uses.size(), 3);
        for (const auto &list : lists_)
            put(out, list.uses.empty() ? 0 : *std::max_element(list.uses.begin(), list.uses.end()), 3);
        for (const auto &list : lists_) {
            if (list.uses.empty())
                continue;
            const unsigned most = *std::max_element(list.uses.begin(), list.uses.end());
            std::vector<const std::pair<const std::string, unsigned> *> sorted;
            sorted.reserve(list.ids.size());
            for (const auto &entry : list.ids)
                sorted.push_back(&entry);
            std::sort(sorted.begin(), sorted.end(),
                      [](const auto *a, const auto *b) { return before(a->first, b->first); });
            const std::string *previous = nullptr;
            for (const auto *entry : sorted) {
                const auto &[name, id] = *entry;
                put(out, id, list.uses.size() >= 65536 ? 3 : 2);
                put(out, list.uses[id], most >= 65536 ? 3 : most >= 256 ? 2 : 1);
                put(out, name.size(), 1);
                size_t shared = 0;
                if (previous) {
                    while (shared < name.size() && shared < previous->size() && name[shared] == (*previous)[shared])
                        ++shared;
                    put(out, shared, 1);
                }
                out.append(name.data() + shared, qsizetype(name.size() - shared));
                previous = &name;
            }
        }
        return out;
    }

    // L'octet (deux pour une dame en diagonale) d'un coup, d'après le rang de sa pièce.
    static void encodeMove(QByteArray &out, const Lists &lists, const chess::Board &board, const chess::Move &move) {
        const int from = move.from().index(), to = move.to().index(), step = to - from;
        const int rank = lists.rank[from];
        const auto type = board.at(move.from()).type();
        const auto find = [](std::initializer_list<int> steps, int wanted) {
            return int(std::find(steps.begin(), steps.end(), wanted) - steps.begin());
        };
        int code = 0, second = -1;
        const bool sameRank = from / 8 == to / 8, sameFile = from % 8 == to % 8;
        if (move.typeOf() == chess::Move::CASTLING)
            code = to > from ? 10 : 9;
        else if (type == chess::PieceType::KING)
            code = 1 + find({-9, -8, -7, -1, 1, 7, 8, 9}, step);
        else if (type == chess::PieceType::KNIGHT)
            code = 1 + find({-17, -15, -10, -6, 6, 10, 15, 17}, step);
        else if (type == chess::PieceType::BISHOP)
            code = to % 8 + ((to % 8 > from % 8) == (to > from) ? 0 : 8);
        else if (type == chess::PieceType::PAWN) {
            code = std::abs(step) == 16 ? 15 : std::abs(step) - 7;
            if (move.typeOf() == chess::Move::PROMOTION)
                code += 3 * (1 + (move.promotionType() == chess::PieceType::QUEEN    ? 0
                                  : move.promotionType() == chess::PieceType::ROOK   ? 1
                                  : move.promotionType() == chess::PieceType::BISHOP ? 2
                                                                                     : 3));
        } else if (sameRank)
            code = to % 8;
        else if (sameFile)
            code = 8 + to / 8;
        else { // dame en diagonale : sa propre colonne, puis la case d'arrivée
            code = from % 8;
            second = to + 64;
        }
        out += char(rank << 4 | code);
        if (second >= 0)
            out += char(second);
    }

    static void encode(const Game &game, QByteArray &out, Counts &counts) {
        const auto &start = game.boardOf(0);
        if (game.chess960)
            throw Unwritable("SCID 4 ne connaît pas le Chess960.");
        // Les étiquettes en plus de celles de la fiche ; les plus courantes sur un octet.
        static constexpr const char *common[] = {"WhiteCountry", "BlackCountry", "Annotator", "PlyCount",
                                                 "EventDate",    "Opening",      "Variation", "Setup",
                                                 "Source",       "SetUp"};
        for (const auto &[name, value] : game.tags) {
            static constexpr const char *kept[] = {"Event", "Site", "Date", "Round", "White", "Black", "Result",
                                                   "WhiteElo", "BlackElo", "ECO", "EventDate", "FEN", "SetUp",
                                                   "Setup", "PlyCount", "Variant"};
            if (value.empty() || name.empty() || name.size() > 240 ||
                std::find_if(std::begin(kept), std::end(kept), [&](const char *k) { return name == k; }) !=
                    std::end(kept))
                continue;
            const auto *known = std::find_if(std::begin(common), std::end(common),
                                             [&](const char *k) { return name == k; });
            if (known != std::end(common)) {
                out += char(241 + (known - std::begin(common)));
            } else {
                out += char(name.size());
                out.append(name.data(), qsizetype(name.size()));
            }
            const auto text = fit(value, 255);
            out += char(text.size());
            out.append(text.data(), qsizetype(text.size()));
        }
        counts.customStart = start.getFen() != chess::constants::STARTPOS;
        if (counts.customStart)
            out.append("\xFA\x01" "1", 3); // SetUp, comme SCID l'écrit
        out += '\0';
        const auto flagsAt = out.size();
        out += '\0';
        if (counts.customStart) {
            const auto fen = start.getFen();
            out.append(fen.data(), qsizetype(fen.size()));
            out += '\0';
        }

        std::vector<const std::string *> comments;
        const auto annotate = [&](const Node &node) {
            for (const int nag : node.nags)
                if (nag > 0 && nag < 256) {
                    out += char(11);
                    out += char(nag);
                    ++counts.nags;
                }
            if (!node.comment.empty()) {
                out += char(12);
                comments.push_back(&node.comment);
            }
        };
        annotate(game.nodes[0]);

        // Le coup principal d'abord, puis chacune de ses variantes, puis la suite. Une pile
        // plutôt que la récursivité : une partie peut dépasser le millier de demi-coups.
        struct Line {
            int node;
            Lists lists;
            std::vector<int> waiting; // variantes au coup qui vient d'être écrit
            Lists beforeMove;
        };
        const auto write = [&](Line &line, int child) {
            const auto &board = game.boardOf(line.node);
            const auto move = chess::uci::uciToMove(board, game.nodes[child].uci);
            encodeMove(out, line.lists, board, move);
            follow(line.lists, board, move);
            annotate(game.nodes[child]);
            line.node = child;
        };
        std::vector<Line> stack;
        const Lists first(start);
        stack.push_back({0, first, {}, first});
        while (!stack.empty()) {
            auto &line = stack.back();
            if (!line.waiting.empty()) {
                const int child = line.waiting.back();
                line.waiting.pop_back();
                out += char(13);
                ++counts.variations;
                Line next{game.nodes[child].parent, line.beforeMove, {}, line.beforeMove};
                write(next, child);
                stack.push_back(std::move(next));
                continue;
            }
            const auto &children = game.nodes[line.node].children;
            if (children.empty()) {
                out += char(stack.size() == 1 ? 15 : 14);
                stack.pop_back();
                continue;
            }
            if (children.size() > 1) {
                line.beforeMove = line.lists;
                line.waiting.assign(children.rbegin(), children.rend() - 1);
            }
            write(line, children[0]);
        }
        counts.comments = int(comments.size());
        for (const auto *comment : comments) {
            const auto text = fit(*comment, comment->size());
            out.append(text.data(), qsizetype(text.size()));
            out += '\0';
        }

        // Ce que SCID garde dans la fiche pour ses recherches rapides : l'ordre dans lequel
        // les pions quittent leur case, et le matériel de la position finale.
        unsigned pawns = 0xFFFF;
        for (const int node : game.mainline()) {
            if (!node)
                continue;
            ++counts.plies;
            const auto &uci = game.nodes[node].uci;
            if (uci.size() == 5) {
                counts.promotion = true;
                counts.underPromotion |= uci[4] != 'q';
            }
            if (counts.customStart)
                continue;
            const unsigned now = homePawns(game.boardOf(node));
            if (const unsigned moved = pawns & ~now; moved && counts.homeMoves < 16) {
                const unsigned bit = 31 - unsigned(std::countl_zero(moved));
                counts.home[counts.homeMoves / 2] |= static_cast<unsigned char>(counts.homeMoves % 2 ? bit : bit << 4);
                ++counts.homeMoves;
            }
            pawns = now;
        }
        counts.material = material(game.boardOf(game.mainline().back()));
        out[flagsAt] = char((counts.customStart ? 1 : 0) | (counts.promotion ? 2 : 0) | (counts.underPromotion ? 4 : 0));
    }

    QSaveFile index_, names_, games_;
    std::array<Names, 4> lists_;
    qint64 size_ = 0;
};
} // namespace

std::unique_ptr<BaseWriter> scidWriter(const QString &stem) {
    return std::make_unique<ScidWriter>(stem);
}

std::unique_ptr<BaseWriter> BaseWriter::create(const QString &path) {
    const QFileInfo file(path);
    const auto suffix = file.suffix().toLower();
    if (suffix != "si4" && suffix != "cbh")
        return {};
    const auto stem = file.absolutePath() + "/" + file.completeBaseName();
    static const QStringList scid{"si4", "sn4", "sg4"},
        chessBase{"cbh", "cbg", "cba", "cbp", "cbt", "cbc", "cbs", "cbj", "cbe", "cbl", "cbtt",
                  "cbm", "cbb", "cbgi", "cit", "cib", "cit2", "cib2", "flags"};
    for (const auto &extension : suffix == "si4" ? scid : chessBase)
        if (QFileInfo::exists(stem + "." + extension))
            throw std::runtime_error("Une base porte déjà ce nom ici : choisissez-en un autre.");
    return suffix == "si4" ? scidWriter(stem) : chessBaseWriter(stem);
}
} // namespace t64
