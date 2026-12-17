// SPDX-License-Identifier: AGPL-3.0-or-later
// Le format 2CBH de ChessBase 18. La disposition des fichiers, la table des coups et
// celle des pièces viennent de la spécification et du code de cbvault (itshak/cbvault,
// MIT). Le code est écrit pour Trait64.
#include "chessbase_p.h"
#include <QFileInfo>
#include <QIODevice>
#include <array>
#include <optional>
#include <stdexcept>

namespace t64::chessbase::detail {
namespace {
// Une fiche de .2cbh fait 192 octets ; la première décrit le fichier.
constexpr qint64 recordSize = 192;
// Les mots de 16 bits qui ne sont pas des coups.
constexpr unsigned nullMove = 0xfffa, setupMark = 0xfffb, movesMark = 0xfffc, alternative = 0xfffd,
                   endOfLine = 0xffff;
// Après la table des coups ordinaires viennent les quatre roques, puis ceux du Chess960
// (quatre par position de départ), puis les pièces d'une position de départ.
constexpr unsigned firstCastle = 0xb129, firstCastle960 = 0xb12d, firstPiece = 0xc02d, lastPiece = 0xc30c;
// Le contenu d'un enregistrement de .2cbg ou .2cba : une marque, deux tailles, une somme de
// contrôle, une étiquette, le contenu, de la réserve, et la longueur totale pour finir.
constexpr unsigned char frameMagic[8] = {0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11};
constexpr qint64 frameHead = 0x1a, maxPart = 64 << 20;

quint64 le(Bytes at, int bytes) {
    quint64 value = 0;
    for (int i = bytes - 1; i >= 0; --i)
        value = value << 8 | at[i];
    return value;
}
qint64 le64(Bytes at) {
    return qint64(le(at, 8));
}
qint32 le32s(Bytes at) {
    return qint32(quint32(le(at, 4)));
}
qint16 le16s(Bytes at) {
    return qint16(quint16(le(at, 2)));
}

QString stemOf(const QString &path) {
    static const QStringList suffixes{"2cbh", "2cbg", "2cba", "2lid", "2lcd", "2lgd"};
    const QFileInfo file(path);
    return suffixes.contains(file.suffix().toLower()) ? file.absolutePath() + "/" + file.completeBaseName()
                                                      : QString();
}

struct Frame {
    unsigned tag = 0;
    Bytes content = nullptr;
    qint64 length = 0;
};
Frame frameAt(const Mapped &file, qint64 offset) {
    const Bytes head = file.at(offset, frameHead);
    if (!head || !std::equal(frameMagic, frameMagic + 8, head))
        throw std::runtime_error("Enregistrement ChessBase introuvable.");
    const qint64 a = le32s(head + 8), b = le32s(head + 12);
    if (a < 0 || b < 0 || a > maxPart || b > maxPart)
        throw std::runtime_error("Enregistrement ChessBase illisible.");
    const Bytes whole = file.at(offset, frameHead + a + b + 8);
    if (!whole || le64(whole + frameHead + a + b) != a + b + 34)
        throw std::runtime_error("Enregistrement ChessBase tronqué.");
    // La somme de contrôle : chaque octet additionne un huitième du contenu ; un contenu de
    // moins de huit octets se lit lui-même comme le nombre.
    const Bytes content = whole + frameHead;
    quint64 sum = 0;
    if (const qint64 part = a / 8; part == 0) {
        sum = le(content, int(a));
    } else {
        for (int i = 0; i < 8; ++i) {
            unsigned char byte = 0;
            for (qint64 j = i * part; j < (i + 1) * part; ++j)
                byte = static_cast<unsigned char>(byte + content[j]);
            sum |= quint64(byte) << (8 * i);
        }
    }
    quint64 stored = 0;
    for (int i = 0; i < 8; ++i)
        stored = stored << 8 | head[0x10 + i];
    if (stored != sum)
        throw std::runtime_error("Somme de contrôle fausse.");
    return {unsigned(le(head + 0x18, 2)), content, a};
}

// La table des coups ordinaires, telle que ChessBase l'énumère : pour chaque camp, les
// pièces dans l'ordre roi, dame, cavalier, fou, tour, chaque case colonne par colonne,
// chaque direction et chaque distance, puis la prise ; les pions ensuite.
enum Kind : signed char { King, Queen, Knight, Bishop, Rook, Pawn, None = -1 };
struct Word {
    unsigned char from = 0, to = 0;
    signed char kind = None, captured = None, promotion = None; // captured : None ou Pawn + 1 pour en passant
    bool white = true;
};
constexpr signed char enPassant = Pawn + 1;

const std::vector<Word> &table() {
    static const std::vector<Word> words = [] {
        std::vector<Word> t(1);
        t.reserve(firstCastle);
        static constexpr int king[][2] = {{-1, -1}, {-1, 0}, {-1, 1}, {0, -1}, {0, 1}, {1, -1}, {1, 0}, {1, 1}};
        static constexpr int queen[][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, 0}, {0, -1}, {1, 0}, {0, 1}};
        static constexpr int knight[][2] = {{-2, -1}, {-2, 1}, {2, -1}, {2, 1}, {-1, -2}, {-1, 2}, {1, -2}, {1, 2}};
        static constexpr int bishop[][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        static constexpr int rook[][2] = {{-1, 0}, {0, -1}, {1, 0}, {0, 1}};
        struct Piece {
            Kind kind;
            const int (*dirs)[2];
            int count;
            bool slides;
        };
        static constexpr Piece pieces[] = {
            {King, king, 8, false}, {Queen, queen, 8, true}, {Knight, knight, 8, false},
            {Bishop, bishop, 4, true}, {Rook, rook, 4, true}};
        static constexpr signed char captures[] = {None, Queen, Knight, Bishop, Rook, Pawn};
        const auto square = [](int file, int rank) { return static_cast<unsigned char>(rank * 8 + file); };
        for (const bool white : {true, false})
            for (const auto &piece : pieces)
                for (int cb = 0; cb < 64; ++cb)
                    for (int d = 0; d < piece.count; ++d)
                        for (int step = 1;; ++step) {
                            const int file = cb / 8 + piece.dirs[d][0] * step, rank = cb % 8 + piece.dirs[d][1] * step;
                            if (file < 0 || file > 7 || rank < 0 || rank > 7)
                                break;
                            for (const auto captured : captures)
                                t.push_back({square(cb / 8, cb % 8), square(file, rank), piece.kind, captured, None,
                                             white});
                            if (!piece.slides)
                                break;
                        }
        static constexpr signed char promotions[] = {Queen, Knight, Bishop, Rook};
        for (const bool white : {true, false}) {
            const int forward = white ? 1 : -1, start = white ? 2 : 7, last = white ? 7 : 2, ep = white ? 5 : 4;
            for (int file = 0; file < 8; ++file)
                for (int rank = 2; rank <= 7; ++rank) {
                    const auto from = square(file, rank - 1);
                    const auto pawn = [&](int toFile, int toRank, signed char captured, signed char promotion) {
                        t.push_back({from, square(toFile, toRank - 1), Pawn, captured, promotion, white});
                    };
                    if (rank == start)
                        pawn(file, rank + 2 * forward, None, None);
                    if (rank == last)
                        for (const auto p : promotions)
                            pawn(file, rank + forward, None, p);
                    else
                        pawn(file, rank + forward, None, None);
                    for (const int side : {-1, 1}) {
                        const int to = file + side;
                        if (to < 0 || to > 7)
                            continue;
                        if (rank == last) {
                            for (const auto captured : promotions)
                                for (const auto p : promotions)
                                    pawn(to, rank + forward, captured, p);
                            continue;
                        }
                        for (const auto captured : {Queen, Knight, Bishop, Rook, Pawn})
                            pawn(to, rank + forward, captured, None);
                        if (rank == ep)
                            pawn(to, rank + forward, enPassant, None);
                    }
                }
        }
        if (t.size() != firstCastle)
            throw std::logic_error("Table des coups ChessBase incohérente.");
        return t;
    }();
    return words;
}

Kind kindOf(chess::PieceType type) {
    switch (type.internal()) {
    case chess::PieceType::KING:
        return King;
    case chess::PieceType::QUEEN:
        return Queen;
    case chess::PieceType::KNIGHT:
        return Knight;
    case chess::PieceType::BISHOP:
        return Bishop;
    case chess::PieceType::ROOK:
        return Rook;
    case chess::PieceType::PAWN:
        return Pawn;
    default:
        return None;
    }
}

// Un mot de coup, vérifié contre la position : le camp, la pièce au départ et la prise
// doivent être ceux que la table annonce.
chess::Move moveOf(const chess::Board &board, unsigned word) {
    const bool white = board.sideToMove() == chess::Color::WHITE;
    if (word >= firstCastle && word < firstPiece) {
        const unsigned k = word < firstCastle960 ? word - firstCastle : (word - firstCastle960) % 4;
        if ((k < 2) != white)
            throw std::runtime_error("Roque à contretemps.");
        return legal(board, 0, 0, chess::PieceType::NONE, k % 2 ? 1 : -1);
    }
    if (word == 0 || word >= firstCastle)
        throw std::runtime_error("Mot de coup inconnu.");
    const auto &m = table()[word];
    const auto piece = board.at(chess::Square(int(m.from)));
    if (m.white != white || piece == chess::Piece::NONE || piece.color() != board.sideToMove() ||
        kindOf(piece.type()) != m.kind)
        throw std::runtime_error("Coup qui ne correspond pas à la position.");
    const auto target = board.at(chess::Square(int(m.to)));
    if (m.captured != enPassant &&
        (target == chess::Piece::NONE ? m.captured != None : kindOf(target.type()) != m.captured))
        throw std::runtime_error("Prise qui ne correspond pas à la position.");
    static constexpr chess::PieceType::underlying promoted[] = {
        chess::PieceType::KING, chess::PieceType::QUEEN, chess::PieceType::KNIGHT, chess::PieceType::BISHOP,
        chess::PieceType::ROOK};
    return legal(board, m.from, m.to, m.promotion == None ? chess::PieceType::NONE : promoted[m.promotion], 0);
}

// La position de départ écrite après le mot 0xfffb : en Chess960, son numéro seul, ou
// bien le numéro du coup, le trait et les roques, la colonne de prise en passant, puis
// une pièce par mot.
std::string setupFen(const std::vector<unsigned> &words, bool chess960) {
    if (chess960 && words.size() == 1)
        return chess960Fen(int(words[0]));
    size_t at = chess960 && !words.empty() && words[0] == 1000 ? 1 : 0;
    if (words.size() < at + 3)
        throw std::runtime_error("Position de départ tronquée.");
    const unsigned number = words[at], flags = words[at + 1], ep = words[at + 2];
    std::array<char, 64> board{};
    for (at += 3; at < words.size(); ++at) {
        const unsigned w = words[at];
        if (w < firstPiece || w > lastPiece)
            throw std::runtime_error("Pièce inconnue dans la position de départ.");
        const unsigned i = w - firstPiece;
        bool black = false;
        char letter = 'P';
        unsigned cb = 0;
        if (i < 640) {
            black = i >= 320;
            letter = "KQNBR"[i % 320 / 64];
            cb = i % 64;
        } else {
            const unsigned pawn = (i - 640) % 48;
            black = i - 640 >= 48;
            cb = pawn / 6 * 8 + pawn % 6 + 1;
        }
        board[cb % 8 * 8 + cb / 8] = black ? char(letter + 32) : letter;
    }
    std::string fen;
    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            if (const char piece = board[rank * 8 + file]; !piece) {
                ++empty;
            } else {
                if (empty)
                    fen += char('0' + empty), empty = 0;
                fen += piece;
            }
        }
        if (empty)
            fen += char('0' + empty);
        if (rank)
            fen += '/';
    }
    const bool blackToMove = flags & 0xff;
    fen += blackToMove ? " b " : " w ";
    // Les roques : bit 0 grand roque blanc, 1 petit roque blanc, 2 et 3 de même pour les
    // Noirs. En Chess960, la colonne de la tour la plus extérieure, à la Shredder.
    std::string castling;
    const unsigned rights = flags >> 8;
    for (const auto &[bit, black, kingside] :
         {std::tuple{1, false, true}, {0, false, false}, {3, true, true}, {2, true, false}}) {
        if (!(rights >> bit & 1))
            continue;
        if (!chess960) {
            castling += black ? (kingside ? 'k' : 'q') : (kingside ? 'K' : 'Q');
            continue;
        }
        const int row = black ? 56 : 0;
        const char king = black ? 'k' : 'K', rook = black ? 'r' : 'R';
        const auto kingFile = std::find(board.begin() + row, board.begin() + row + 8, king) - board.begin() - row;
        for (int f = kingside ? 7 : 0; kingside ? f > kingFile : f < kingFile; f += kingside ? -1 : 1)
            if (board[row + f] == rook) {
                castling += char((black ? 'a' : 'A') + f);
                break;
            }
    }
    fen += castling.empty() ? "-" : castling;
    fen += ep >= 1 && ep <= 8 ? std::string(" ") + char('a' + ep - 1) + (blackToMove ? '3' : '6') : " -";
    return fen + " 0 " + std::to_string(std::max(1u, number));
}

// Les coups : la ligne principale d'abord. Un mot 0xfffd après un coup ouvre ses
// variantes : la ligne en cours continue jusqu'à son 0xffff, puis on revient avant ce
// coup et les coups suivants le remplacent, chaque autre variante s'ouvrant de même.
void readMoves(Game &game, const std::vector<unsigned> &words, size_t from, std::vector<int> &played) {
    std::vector<int> stack;
    int node = 0, before = -1;
    for (size_t i = from; i < words.size(); ++i) {
        const unsigned w = words[i];
        if (w == alternative) {
            if (before < 0 || stack.size() >= 1024)
                throw std::runtime_error("Variantes illisibles.");
            stack.push_back(before);
            before = -1;
        } else if (w == endOfLine) {
            before = -1;
            if (stack.empty())
                return;
            node = stack.back();
            stack.pop_back();
        } else if (w == nullMove) {
            throw std::runtime_error("Coup nul non pris en charge.");
        } else {
            const auto move = moveOf(game.boardOf(node), w);
            before = node;
            node = game.play(node, chess::uci::moveToUci(move, game.chess960));
            played.push_back(node);
        }
    }
}

// Les annotations : des blocs [position, nombre, annotations], la position comptant les
// coups dans l'ordre où ils sont lus (-1 pour la partie entière), et 0x7fffffff à la fin.
// Une annotation commence par son type sur deux octets ; une inconnue arrête la lecture,
// sa longueur n'étant pas écrite.
void readAnnotations(Bytes at, Bytes end, std::vector<Notes> &notes, size_t overflow) {
    const auto need = [&](qint64 bytes) {
        if (bytes < 0 || end - at < bytes)
            throw std::out_of_range("annotation tronquée");
    };
    const auto i32 = [&] {
        need(4);
        const auto value = le32s(at);
        at += 4;
        return value;
    };
    try {
        for (;;) {
            const auto position = i32();
            if (position == 0x7fffffff)
                return;
            const auto count = i32();
            const size_t slot = position < 0                          ? 0
                                : size_t(position) + 1 < notes.size() ? size_t(position) + 1
                                                                      : overflow;
            auto &note = notes[slot];
            for (qint32 n = 0; n < count; ++n) {
                need(2);
                const unsigned type = unsigned(le(at, 2));
                at += 2;
                const auto block = [&](qint64 bytes) {
                    need(bytes);
                    const Bytes data = at;
                    at += bytes;
                    return data;
                };
                switch (type) {
                case 0x02:
                case 0x82: {
                    block(4); // deux octets nuls, la langue
                    const auto length = i32();
                    note.addText(text(block(length), length), type == 0x82);
                    break;
                }
                case 0x03:
                    note.addSymbols(block(3), 3);
                    break;
                case 0x04:
                case 0x05: {
                    const auto length = i32();
                    const auto data = block(length);
                    type == 0x04 ? note.addSquares(data, length) : note.addArrows(data, length);
                    break;
                }
                case 0x07: case 0x08: case 0x16: case 0x17: case 0x22: case 0x23: case 0x25:
                    block(4);
                    break;
                case 0x27:
                    block(2);
                    break;
                case 0x14: case 0x18:
                    block(1);
                    break;
                case 0x21:
                    block(6);
                    break;
                case 0x24:
                    block(38);
                    break;
                case 0x15:
                    block(i32());
                    break;
                case 0x20:
                    block(4);
                    block(i32());
                    break;
                case 0x26:
                    block(1);
                    block(i32());
                    break;
                case 0x1c:
                    block(1);
                    block(i32());
                    block(i32());
                    break;
                default:
                    return;
                }
            }
        }
    } catch (const std::out_of_range &) {
        // Une annotation tronquée : on garde ce qui précède.
    }
}

// Les noms (.2lid) : un en-tête, puis par type de nom (joueurs, tournois, sources…) un
// conteneur de taille fixe dans chaque bloc ; le nom n°id est dans le bloc n°id.
struct Entities {
    std::optional<Mapped> file;
    qint64 header = 0, block = 0;
    std::array<qint64, 6> offset{}, size{};
    void open(const QString &path) {
        if (path.isEmpty())
            return;
        file.emplace(path);
        const Bytes head = file->at(0, 8);
        if (!head)
            return;
        // L'en-tête est écrit dans l'un ou l'autre boutisme : celui qui donne une taille
        // plausible est le bon.
        const bool big = le32s(head) < 64 || le32s(head) > 65536;
        const auto i32 = [&](Bytes at) {
            return big ? qint32(quint32(at[0]) << 24 | quint32(at[1]) << 16 | quint32(at[2]) << 8 | at[3])
                       : le32s(at);
        };
        header = i32(head);
        const int types = i32(head + 4);
        if (header < 64 || header > 65536 || types < 1 || types > 64 || !file->at(0, 8 + 20 * types))
            return file.reset();
        for (int i = 0; i < types; ++i) {
            const qint64 container = i32(file->data + 8 + 20 * i);
            if (container < 0 || container > (1 << 20))
                return file.reset();
            if (i < 6)
                offset[i] = block, size[i] = container;
            block += container;
        }
    }
    // Les `count` premières chaînes du nom `id` de type `type`.
    std::vector<std::string> strings(int type, qint64 id, int count) const {
        std::vector<std::string> out;
        if (!file || id < 0 || size[type] < 4 || block <= 0 || id > file->size / block)
            return out;
        const Bytes at = file->at(header + id * block + offset[type], size[type]);
        if (!at)
            return out;
        const qint64 payload = le32s(at);
        if (payload < 0 || payload > size[type] - 4)
            return out;
        Bytes p = at + 4;
        const Bytes end = p + payload;
        while (int(out.size()) < count && end - p >= 4) {
            const qint64 length = le32s(p);
            p += 4;
            if (length < 0 || length > end - p)
                break;
            out.push_back(text(p, length).trimmed().toStdString());
            p += length;
        }
        return out;
    }
};

struct Base {
    Mapped index, moves;
    std::optional<Mapped> notes;
    Entities names;
    explicit Base(const QString &stem) : index(sibling(stem, "2cbh")), moves(sibling(stem, "2cbg")) {
        if (const auto cba = sibling(stem, "2cba"); !cba.isEmpty())
            notes.emplace(cba);
        names.open(sibling(stem, "2lid"));
    }
};

std::string pgnOf(const Base &db, qint64 number) {
    const Bytes record = db.index.at(number * recordSize, recordSize);
    // Une partie active ; ni texte, ni analyse, ni fiche effacée.
    if (!record || record[2] != 1 || record[0] & 0x82)
        return {};
    const auto frame = frameAt(db.moves, le64(record + 0x08));
    if (frame.length % 2)
        throw std::runtime_error("Coups tronqués.");
    std::vector<unsigned> words(size_t(frame.length / 2));
    for (size_t i = 0; i < words.size(); ++i)
        words[i] = unsigned(le(frame.content + 2 * i, 2));
    const bool chess960 = (frame.tag & 0xff) == 2;
    size_t at = 0;
    std::string fen(chess::constants::STARTPOS);
    if (!words.empty() && words[0] == setupMark) {
        while (++at < words.size() && words[at] != movesMark) {
        }
        fen = setupFen({words.begin() + 1, words.begin() + qsizetype(at)}, chess960);
    } else if (chess960) {
        fen = chess960Fen(518);
    }
    if (at >= words.size() || words[at] != movesMark)
        throw std::runtime_error("Coups introuvables.");
    Game game(fen, chess960);
    std::vector<int> played;
    readMoves(game, words, at + 1, played);

    std::vector<Notes> notes(played.size() + 1);
    if (const qint64 offset = le64(record + 0x10); db.notes && offset >= 12) {
        try {
            const auto cba = frameAt(*db.notes, offset);
            readAnnotations(cba.content, cba.content + cba.length, notes, game.mainline().size() - 1);
        } catch (const std::runtime_error &) {
            // Les coups sans leurs annotations valent mieux qu'une partie perdue.
        }
    }
    applyNotes(game, played, notes);

    const auto orUnknown = [](const std::string &value) { return value.empty() ? std::string("?") : value; };
    const auto player = [&](qint64 id) {
        const auto name = db.names.strings(0, id, 2);
        if (name.empty())
            return std::string("?");
        return orUnknown(name.size() < 2 || name[1].empty() ? name[0] : name[0] + ", " + name[1]);
    };
    const auto tournament = db.names.strings(1, le64(record + 0x28), 2);
    game.tags["Event"] = orUnknown(tournament.size() > 1 ? tournament[1] : "");
    game.tags["Site"] = orUnknown(tournament.empty() ? "" : tournament[0]);
    game.tags["Date"] = dateText(unsigned(le32s(record + 0xbc)) & 0x1fffff);
    const int round = le16s(record + 0x5a), subround = le16s(record + 0x5c);
    game.tags["Round"] =
        round > 0 ? std::to_string(round) + (subround > 0 ? "." + std::to_string(subround) : "") : "?";
    game.tags["White"] = player(le64(record + 0x18));
    game.tags["Black"] = player(le64(record + 0x20));
    game.tags["Result"] = resultText(record[0x58]);
    if (const int elo = le16s(record + 0x60); elo > 0)
        game.tags["WhiteElo"] = std::to_string(elo);
    if (const int elo = le16s(record + 0x70); elo > 0)
        game.tags["BlackElo"] = std::to_string(elo);
    if (const unsigned eco = unsigned(le(record + 0x80, 2)); eco >= 128 && eco < 64128) {
        const unsigned code = eco / 128 - 1;
        game.tags["ECO"] =
            std::string(1, char('A' + code / 100)) + char('0' + code % 100 / 10) + char('0' + code % 10);
    }
    if (const auto annotator = player(le64(record + 0x30)); annotator != "?")
        game.tags["Annotator"] = annotator;
    return game.pgn();
}
} // namespace

QString modernIndex(const QString &path) {
    const auto stem = stemOf(path);
    if (stem.isEmpty())
        return {};
    const auto found = sibling(stem, "2cbh");
    return found.isEmpty() ? stem + ".2cbh" : found;
}

bool isModern(const QString &path) {
    const auto stem = stemOf(path);
    if (stem.isEmpty() || sibling(stem, "2cbg").isEmpty())
        return false;
    QFile index(sibling(stem, "2cbh"));
    if (!index.open(QIODevice::ReadOnly))
        return false;
    const auto head = index.read(recordSize);
    return head.size() == recordSize && le(reinterpret_cast<Bytes>(head.constData()) + 0x0a, 2) == recordSize;
}

int modernRecords(const QString &path) {
    if (!isModern(path))
        return 0;
    return int(std::min<qint64>(QFileInfo(modernIndex(path)).size() / recordSize - 1, 1 << 30));
}

Outcome exportModern(const QString &path, QIODevice &out, const std::function<void(int, int)> &progress,
                     const std::shared_ptr<std::atomic_bool> &canceled) {
    const Base db(stemOf(path));
    const int total = modernRecords(path);
    Outcome outcome;
    for (int i = 1; i <= total; ++i) {
        if (canceled && canceled->load())
            break;
        try {
            const auto pgn = pgnOf(db, i);
            if (!pgn.empty()) {
                const auto text = pgn + "\n\n";
                if (out.write(text.data(), qint64(text.size())) != qint64(text.size()))
                    throw std::runtime_error("Écriture impossible.");
                ++outcome.written;
            }
        } catch (const std::runtime_error &) {
            ++outcome.skipped;
        }
        if (progress && (i % 256 == 0 || i == total))
            progress(outcome.written, total);
    }
    return outcome;
}
} // namespace t64::chessbase::detail
