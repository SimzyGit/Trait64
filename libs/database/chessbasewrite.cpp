// SPDX-License-Identifier: AGPL-3.0-or-later
// L'écriture d'une base ChessBase classique : les sept fichiers obligatoires. La
// disposition suit la description publiée par Morphy (Yarin78/morphy, format/v1), y
// compris l'arbre équilibré qui range les noms, dont ChessBase se sert pour chercher.
#include "basewriter.h"
#include "chessbase_p.h"
#include <QByteArray>
#include <QSaveFile>
#include <algorithm>
#include <climits>
#include <map>

namespace t64 {
namespace {
using chessbase::detail::mode0;
using chessbase::detail::transpose;
using Pieces = chessbase::detail::Lists;

void put(QByteArray &out, quint64 value, int bytes) {
    for (int shift = 8 * (bytes - 1); shift >= 0; shift -= 8)
        out += char(value >> shift);
}
void putLittle(QByteArray &out, qint64 value, int bytes = 4) {
    for (int i = 0; i < bytes; ++i)
        out += char(value >> (8 * i));
}

QString tag(const Game &game, const char *name) {
    const auto found = game.tags.find(name);
    const auto text = found == game.tags.end() ? QString() : QString::fromStdString(found->second).trimmed();
    return text == "?" ? QString() : text;
}

// ChessBase range ses noms en ISO 8859-1 : une lettre qui n'y est pas perd son accent
// (« ń » devient « n ») plutôt que de finir en point d'interrogation.
QByteArray latin(const QString &text) {
    QByteArray out;
    for (const QChar c : text) {
        if (c.unicode() < 256) {
            out += char(c.unicode());
            continue;
        }
        static const std::map<char16_t, char> bare{{0x142, 'l'}, {0x141, 'L'}, {0x111, 'd'}, {0x110, 'D'},
                                                   {0x131, 'i'}, {0x2019, '\''}, {0x2013, '-'}, {0x2014, '-'}};
        const auto plain = c.decompositionTag() == QChar::Canonical ? c.decomposition().left(1) : QString();
        const auto known = bare.find(c.unicode());
        out += known != bare.end() ? known->second
               : !plain.isEmpty() && plain[0].unicode() < 256 ? char(plain[0].unicode()) : '?';
    }
    return out;
}
QByteArray field(const QString &text, int bytes) {
    return latin(text).left(bytes).leftJustified(bytes, '\0');
}

unsigned packedDate(const QString &text) {
    const auto part = [&](int from, int length, int highest) {
        const int value = text.mid(from, length).toInt();
        return unsigned(value > 0 && value <= highest ? value : 0);
    };
    return part(0, 4, 4095) << 9 | part(5, 2, 12) << 5 | part(8, 2, 31);
}

// Un fichier de noms : les fiches dans l'ordre de leur arrivée, reliées entre elles par un
// arbre équilibré qui les tient triées.
struct Entities {
    struct Entity {
        QByteArray data;
        int uses = 0, first = 0;
    };
    std::map<QByteArray, int> ids; // la clé de tri, et le rang de la fiche
    std::vector<Entity> all;
    // `data` : la fiche sans ses deux compteurs, que l'écriture ajoute.
    int id(const QByteArray &key, const QByteArray &data, int game) {
        const auto [found, fresh] = ids.try_emplace(key, int(all.size()));
        if (fresh)
            all.push_back({data, 0, game});
        ++all[size_t(found->second)].uses;
        return found->second;
    }
    QByteArray file(int dataSize) const {
        std::vector<int> sorted, left(all.size(), -1), right(all.size(), -1), balance(all.size(), 0);
        sorted.reserve(ids.size());
        for (const auto &[key, id] : ids)
            sorted.push_back(id);
        // Le milieu pour racine, à chaque étage : les deux côtés ne diffèrent jamais de plus
        // d'un niveau.
        const std::function<std::pair<int, int>(int, int)> build = [&](int from, int to) -> std::pair<int, int> {
            if (from >= to)
                return {-1, 0};
            const int middle = from + (to - from) / 2, id = sorted[size_t(middle)];
            const auto [l, lowHeight] = build(from, middle);
            const auto [r, highHeight] = build(middle + 1, to);
            left[size_t(id)] = l;
            right[size_t(id)] = r;
            balance[size_t(id)] = highHeight - lowHeight;
            return {id, 1 + std::max(lowHeight, highHeight)};
        };
        const int root = build(0, int(sorted.size())).first;
        QByteArray out;
        out.reserve(28 + qsizetype(all.size()) * (9 + dataSize));
        for (const int value : {int(all.size()), root, 1234567890, dataSize, -1, int(all.size()), 0})
            putLittle(out, value);
        for (size_t i = 0; i < all.size(); ++i) {
            putLittle(out, left[i]);
            putLittle(out, right[i]);
            putLittle(out, balance[i], 1);
            out += all[i].data;
            putLittle(out, all[i].uses);
            putLittle(out, all[i].first);
        }
        return out;
    }
};

// La table du mode 0, prise à l'envers.
constexpr auto scramble = [] {
    std::array<unsigned char, 256> inverse{};
    for (int i = 0; i < 256; ++i)
        inverse[mode0[size_t(i)]] = static_cast<unsigned char>(i);
    return inverse;
}();

// Le code d'un coup sur un octet, ou -1 : une promotion, ou une quatrième pièce de la même
// sorte, s'écrit par ses deux cases.
int shortCode(const chess::Board &board, const Pieces &pieces, const chess::Move &move) {
    if (move.typeOf() == chess::Move::CASTLING)
        return move.to() > move.from() ? 9 : 10;
    if (move.typeOf() == chess::Move::PROMOTION)
        return -1;
    const bool white = board.sideToMove() == chess::Color::WHITE;
    const int side = white ? 0 : 1;
    const int from = transpose(move.from().index()), to = transpose(move.to().index());
    const int files = to / 8 - from / 8, ranks = to % 8 - from % 8;
    const auto type = board.at(move.from()).type();
    if (type == chess::PieceType::PAWN) {
        const auto &pawns = pieces.pawns[side];
        const int pawn = int(std::find(pawns.begin(), pawns.end(), from) - pawns.begin());
        const int how = files == 0 ? std::abs(ranks) - 1 : (files > 0) == white ? 2 : 3;
        return 111 + 4 * pawn + how;
    }
    static constexpr int around[8][2] = {{0, 1}, {1, 1}, {1, 0}, {1, -1}, {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}};
    static constexpr int leaps[8][2] = {{2, 1}, {1, 2}, {-1, 2}, {-2, 1}, {-2, -1}, {-1, -2}, {1, -2}, {2, -1}};
    const auto index = [&](const int(&steps)[8][2]) {
        int i = 0;
        while (steps[i][0] != files || steps[i][1] != ranks)
            ++i;
        return i;
    };
    if (type == chess::PieceType::KING)
        return 1 + index(around);
    const int kind = Pieces::kindOf(type);
    const auto &list = pieces.kinds[side][kind];
    const int rank = int(std::find(list.begin(), list.end(), from) - list.begin());
    if (rank > 2)
        return -1;
    static constexpr int bases[4][3] = {{11, 143, 171}, {39, 53, 199}, {67, 81, 213}, {95, 103, 227}};
    const int base = bases[kind][rank];
    if (kind == 3)
        return base + index(leaps);
    // Les lignes sont cycliques : reculer d'une case, c'est avancer de sept.
    if (files == 0)
        return base + (ranks & 7) - 1;
    if (ranks == 0)
        return base + 7 + (files & 7) - 1;
    return base + (kind == 0 ? 14 : 0) + (files == ranks ? 0 : 7) + (files & 7) - 1;
}

unsigned squares(const chess::Move &move) {
    unsigned word = unsigned(transpose(move.from().index())) | unsigned(transpose(move.to().index())) << 6;
    if (move.typeOf() == chess::Move::PROMOTION) {
        const auto piece = move.promotionType();
        word |= (piece == chess::PieceType::QUEEN    ? 0u
                 : piece == chess::PieceType::ROOK   ? 1u
                 : piece == chess::PieceType::BISHOP ? 2u
                                                     : 3u)
                << 12;
    }
    return word;
}

// Une position de départ : quatre octets d'état, puis les 64 cases bit à bit.
QByteArray startPosition(const chess::Board &board) {
    QByteArray out;
    const auto ep = board.enpassantSq();
    out += char(1);
    out += char((board.sideToMove() == chess::Color::BLACK ? 0x10 : 0) |
                (ep != chess::Square::NO_SQ ? int(ep.file()) + 1 : 0));
    const auto rights = board.getCastleString();
    out += char((rights.find('Q') != std::string::npos ? 1 : 0) | (rights.find('K') != std::string::npos ? 2 : 0) |
                (rights.find('q') != std::string::npos ? 4 : 0) | (rights.find('k') != std::string::npos ? 8 : 0));
    out += char(std::min<int>(board.fullMoveNumber(), 255));
    std::array<unsigned char, 24> bits{};
    size_t at = 0;
    const auto push = [&](int value, int count) {
        for (int i = count - 1; i >= 0; --i, ++at) {
            if (at >= 192)
                throw Unwritable("Trop de pièces.");
            bits[at / 8] |= static_cast<unsigned char>((value >> i & 1) << (7 - at % 8));
        }
    };
    for (int cb = 0; cb < 64; ++cb) {
        const auto piece = board.at(chess::Square(transpose(cb)));
        if (piece == chess::Piece::NONE) {
            push(0, 1);
            continue;
        }
        static constexpr int codes[] = {6, 3, 4, 5, 2, 1}; // pion, cavalier, fou, tour, dame, roi
        push(0x10 | (piece.color() == chess::Color::BLACK ? 8 : 0) | codes[int(piece.type())], 5);
    }
    out.append(reinterpret_cast<const char *>(bits.data()), 24);
    return out;
}

// Les annotations d'une partie, et ce que la fiche en retient (sortes et quantités).
struct Annotations {
    QByteArray items;
    int count = 0, symbols = 0, squares = 0, arrows = 0;
    qsizetype text = 0;

    void add(int position, int type, const QByteArray &data) {
        // La taille d'une annotation tient sur seize bits : un très long texte se coupe.
        for (qsizetype from = 0; from == 0 || from < data.size();) {
            const bool written = type == 2;
            const qsizetype limit = 65000;
            QByteArray part = data.mid(from, limit);
            if (written) {
                qsizetype cut = part.size();
                if (from + cut < data.size())
                    while (cut > 1 && (data[from + cut] & 0xC0) == 0x80)
                        --cut;
                part.truncate(cut);
            }
            from += std::max<qsizetype>(part.size(), 1);
            if (written)
                part.prepend("\0\0", 2); // octet inutilisé, puis la langue : aucune en particulier
            put(items, quint64(position), 3);
            put(items, quint64(type), 1);
            put(items, quint64(part.size() + 6), 2);
            items += part;
            ++count;
        }
    }

    void node(const Node &node, int position) {
        static const QString colours = QStringLiteral("GYRBCO");
        static constexpr char codes[] = {2, 3, 4, 7, 8, 9};
        const auto square = [](QChar file, QChar rank) {
            return file >= 'a' && file <= 'h' && rank >= '1' && rank <= '8'
                       ? (file.unicode() - 'a') * 8 + rank.unicode() - '1' + 1
                       : 0;
        };
        // Cases et flèches sortent du texte pour redevenir des annotations à part.
        QString words = QString::fromStdString(node.comment);
        for (const auto &[mark, length, type] : {std::tuple{QStringLiteral("[%csl "), 3, 4}, {QStringLiteral("[%cal "), 5, 5}}) {
            QByteArray data;
            for (qsizetype at; (at = words.indexOf(mark)) >= 0;) {
                const auto end = words.indexOf(']', at);
                if (end < 0)
                    break;
                for (const auto &item : words.mid(at + mark.size(), end - at - mark.size()).split(',')) {
                    const auto name = item.trimmed();
                    const auto colour = name.size() == length ? colours.indexOf(name[0]) : -1;
                    if (colour < 0 || !square(name[1], name[2]) || (length == 5 && !square(name[3], name[4])))
                        continue;
                    data += codes[colour];
                    data += char(square(name[1], name[2]));
                    if (length == 5)
                        data += char(square(name[3], name[4]));
                }
                words.remove(at, end + 1 - at);
            }
            if (!data.isEmpty()) {
                add(position, type, data);
                ++(type == 4 ? squares : arrows);
            }
        }
        words = words.trimmed();
        if (!words.isEmpty()) {
            const bool narrow = std::all_of(words.begin(), words.end(), [](QChar c) { return c.unicode() < 256; });
            const auto bytes = narrow ? words.toLatin1() : words.toUtf8();
            add(position, 2, bytes);
            text += bytes.size();
        }
        // Trois places : le signe du coup, celui de la position, celui qui les précède.
        QByteArray places(3, '\0');
        const auto flush = [&] {
            while (places.endsWith('\0'))
                places.chop(1);
            if (!places.isEmpty()) {
                add(position, 3, places);
                ++symbols;
            }
            places = QByteArray(3, '\0');
        };
        for (const int nag : node.nags) {
            if (nag <= 0 || nag > 255)
                continue;
            const int place = nag < 10 ? 0 : nag >= 140 && nag <= 145 ? 2 : 1;
            if (places[place])
                flush();
            places[place] = char(nag);
        }
        flush();
    }
};

class ChessBaseWriter : public BaseWriter {
  public:
    explicit ChessBaseWriter(const QString &stem) {
        for (const auto *suffix : {"cbg", "cba", "cbp", "cbt", "cbc", "cbs", "cbh"}) {
            files_.push_back(std::make_unique<QSaveFile>(stem + "." + suffix));
            if (!files_.back()->open(QIODevice::WriteOnly))
                throw std::runtime_error(files_.back()->errorString().toStdString());
        }
        save(Moves, dataHeader(26));
        save(Notes, dataHeader(26));
        save(Index, indexHeader());
    }

    void add(const Game &game) override {
        if (written_ >= 0xFFFFFE)
            throw std::runtime_error("Une base ChessBase s’arrête à seize millions de parties.");
        const int number = written_ + 1;
        QByteArray moves;
        Annotations notes;
        int variationPlies = 0;
        try {
            encode(game, moves, notes, variationPlies);
        } catch (const Unwritable &) {
            throw;
        } catch (const std::exception &e) {
            throw Unwritable(e.what());
        }
        if (moves.size() > 0xFFFFFF)
            throw Unwritable("Partie trop longue pour ChessBase.");
        const auto movesAt = moves_, notesAt = notes_;
        moves_ += moves.size();
        QByteArray annotations;
        if (notes.count) {
            put(annotations, quint64(number), 3);
            annotations.append("\x01\x00\x0e\x0e", 4);
            put(annotations, quint64(notes.count + 1), 3);
            put(annotations, quint64(notes.items.size() + 14), 4);
            annotations += notes.items;
            notes_ += annotations.size();
        }
        if (moves_ > 0xFFFFFFFFll || notes_ > 0xFFFFFFFFll)
            throw std::runtime_error("Une base ChessBase classique s’arrête à quatre gigaoctets de parties.");

        const auto date = packedDate(tag(game, "Date"));
        QByteArray record;
        record.reserve(46);
        put(record, 1, 1);
        put(record, quint64(movesAt), 4);
        put(record, notes.count ? quint64(notesAt) : 0, 4);
        put(record, quint64(player(tag(game, "White"), number)), 3);
        put(record, quint64(player(tag(game, "Black"), number)), 3);
        put(record, quint64(tournament(game, date, number)), 3);
        const auto annotator = field(tag(game, "Annotator"), 45), source = field(tag(game, "Source"), 25);
        put(record, quint64(annotators_.id(signedKey(annotator), annotator, number)), 3);
        put(record, quint64(sources_.id(signedKey(source), source + QByteArray(26, '\0'), number)), 3);
        put(record, date, 3);
        const auto result = tag(game, "Result");
        put(record, result == "0-1" ? 0 : result == "1/2-1/2" ? 1 : result == "1-0" ? 2 : 3, 1);
        put(record, 0, 1);
        const auto round = tag(game, "Round").split('.');
        const auto part = [&](qsizetype i) {
            const int value = round.value(i).toInt();
            return quint64(value > 0 && value < 256 ? value : 0);
        };
        put(record, part(0), 1);
        put(record, part(1), 1);
        const auto elo = [&](const char *name) {
            const int value = tag(game, name).toInt();
            return quint64(value > 0 && value < 4000 ? value : 0);
        };
        put(record, elo("WhiteElo"), 2);
        put(record, elo("BlackElo"), 2);
        const auto eco = tag(game, "ECO");
        const bool known = eco.size() >= 3 && eco[0] >= 'A' && eco[0] <= 'E' && eco[1].isDigit() && eco[2].isDigit();
        put(record, known ? quint64((eco[0].unicode() - 'A') * 100 + QStringView(eco).mid(1, 2).toInt() + 1) * 128 : 0, 2);
        put(record, 0, 2); // médailles
        put(record, (moves[0] & 0x40 ? 1 : 0) | (variationPlies ? 2 : 0) | (notes.text ? 4 : 0) |
                        (notes.symbols ? 8 : 0) | (notes.squares ? 0x10 : 0) | (notes.arrows ? 0x20 : 0), 4);
        const int size = variationPlies > 1000 ? 3 : variationPlies > 300 ? 2 : variationPlies > 50 ? 1 : 0;
        put(record, unsigned(size) | (notes.text > 200 ? 4 : 0) | (notes.symbols >= 10 ? 8 : 0) |
                        (notes.squares >= 10 ? 0x10 : 0) | (notes.arrows >= 6 ? 0x20 : 0), 2);
        const int plies = int(game.mainline().size()) - 1;
        const bool blackFirst = game.boardOf(0).sideToMove() == chess::Color::BLACK;
        put(record, quint64(std::min(255, plies ? (plies + (blackFirst ? 2 : 1)) / 2 : 0)), 1);
        save(Moves, moves);
        save(Notes, annotations);
        save(Index, record);
        ++written_;
    }

    void finish() override {
        save(Players, players_.file(58));
        save(Tournaments, tournaments_.file(90));
        save(Annotators, annotators_.file(53));
        save(Sources, sources_.file(59));
        rewrite(Moves, dataHeader(moves_));
        rewrite(Notes, dataHeader(notes_));
        rewrite(Index, indexHeader());
        for (const auto &file : files_) // l'index vient en dernier
            if (!file->commit())
                throw std::runtime_error(file->errorString().toStdString());
    }

  private:
    enum File { Moves, Notes, Players, Tournaments, Annotators, Sources, Index };

    void save(File file, const QByteArray &bytes) {
        if (files_[file]->write(bytes) != bytes.size())
            throw std::runtime_error(files_[file]->errorString().toStdString());
    }
    void rewrite(File file, const QByteArray &header) {
        if (!files_[file]->seek(0))
            throw std::runtime_error(files_[file]->errorString().toStdString());
        save(file, header);
    }
    static QByteArray dataHeader(qint64 size) {
        QByteArray head;
        put(head, 26, 2);
        put(head, quint64(size), 4);
        put(head, 0, 4); // aucun trou entre les parties
        put(head, quint64(size), 8);
        put(head, 0, 8);
        return head;
    }
    QByteArray indexHeader() const {
        QByteArray head;
        put(head, 0, 1);
        put(head, 44, 2);
        put(head, 46, 2);
        put(head, 1, 1);
        put(head, quint64(written_ + 1), 4);
        put(head, 0, 2);
        for (int i = 0; i < 3; ++i) // prochains son, image et vidéo
            put(head, 1, 4);
        head.append(16, '\0');
        put(head, quint64(written_ + 1), 4);
        put(head, 0, 2);
        return head;
    }

    // Tournois, commentateurs et sources se trient en octets signés.
    static QByteArray signedKey(QByteArray text) {
        for (char &c : text)
            c = char(c ^ 0x80);
        return text;
    }
    int player(const QString &name, int game) {
        const auto comma = name.indexOf(',');
        const auto data = field(comma < 0 ? name : name.left(comma).trimmed(), 30) +
                          field(comma < 0 ? QString() : name.mid(comma + 1).trimmed(), 20);
        return players_.id(data, data, game);
    }
    int tournament(const Game &game, unsigned played, int number) {
        const auto title = field(tag(game, "Event"), 40), place = field(tag(game, "Site"), 30);
        // Sans date de tournoi, l'année de la partie : deux éditions restent deux tournois.
        auto date = packedDate(tag(game, "EventDate"));
        if (!date)
            date = played >> 9 << 9;
        QByteArray data = title + place, key;
        putLittle(data, date);
        data.append(8, '\0');
        put(key, 4095 - (date >> 9), 2);
        key += signedKey(title + place);
        put(key, 511 - (date & 511), 2);
        return tournaments_.id(key, data, number);
    }

    static void encode(const Game &game, QByteArray &out, Annotations &notes, int &variationPlies) {
        if (game.chess960)
            throw Unwritable("Le Chess960 ne s’écrit pas encore au format ChessBase.");
        const auto &start = game.boardOf(0);
        const bool custom = start.getFen() != chess::constants::STARTPOS;
        out.append(4, '\0');
        if (custom)
            out += startPosition(start);
        notes.node(game.nodes[0], -1);
        // La ligne principale d'abord à chaque position : 254 avant tout coup qui en laisse
        // d'autres derrière lui, 255 en bout de ligne.
        struct Pending {
            int parent;
            size_t child;
            Pieces pieces;
        };
        std::vector<Pending> stack;
        Pieces pieces(start);
        int parent = 0, count = 0;
        size_t next = 0;
        const auto byte = [&](int code) {
            out += char(scramble[size_t(code)] + static_cast<unsigned char>(count));
        };
        bool inVariation = false;
        for (;;) {
            const auto &children = game.nodes[parent].children;
            if (children.empty()) {
                byte(255);
                if (stack.empty())
                    break;
                parent = stack.back().parent;
                next = stack.back().child;
                pieces = std::move(stack.back().pieces);
                stack.pop_back();
                inVariation = true;
            }
            const auto &here = game.nodes[parent].children;
            if (next + 1 < here.size()) {
                byte(254);
                stack.push_back({parent, next + 1, pieces});
            }
            const int child = here[next];
            const auto &board = game.boardOf(parent);
            const auto move = chess::uci::uciToMove(board, game.nodes[child].uci);
            if (const int code = shortCode(board, pieces, move); code >= 0) {
                byte(code);
            } else {
                const unsigned word = squares(move);
                byte(235);
                byte(int(word >> 8));
                byte(int(word & 255));
            }
            pieces.follow(board, move);
            notes.node(game.nodes[child], count);
            ++count;
            variationPlies += inVariation;
            parent = child;
            next = 0;
        }
        const auto size = out.size();
        out[0] = char(custom ? 0x40 : 0);
        out[1] = char(size >> 16);
        out[2] = char(size >> 8);
        out[3] = char(size);
    }

    std::vector<std::unique_ptr<QSaveFile>> files_;
    Entities players_, tournaments_, annotators_, sources_;
    qint64 moves_ = 26, notes_ = 26;
};
} // namespace

std::unique_ptr<BaseWriter> chessBaseWriter(const QString &stem) {
    return std::make_unique<ChessBaseWriter>(stem);
}
} // namespace t64
