// SPDX-License-Identifier: AGPL-3.0-or-later
#include "game.h"
#include "require.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <functional>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace t64 {
namespace {
// La vue évite de bâtir une std::string à chaque appel : le lecteur en fait un par
// balise et par coup, et le message ne sert que dans le cas qui échoue.
bool result(const std::string &s) {
    return s == "1-0" || s == "0-1" || s == "1/2-1/2" || s == "*";
}
std::string quote(const std::string &s) {
    std::string out;
    for (char c : s) {
        if (c == '\\' || c == '"')
            out += '\\';
        out += (c == '\n' || c == '\r') ? ' ' : c;
    }
    return out;
}
std::string annotation(std::string s) {
    std::replace(s.begin(), s.end(), '}', ']');
    std::replace(s.begin(), s.end(), '{', '[');
    return s;
}
std::string stripCheck(std::string s) {
    while (!s.empty() && (s.back() == '+' || s.back() == '#'))
        s.pop_back();
    return s;
}
} // namespace

void checkBoardCounters(const chess::Board &board) {
    require(board.halfMoveClock() <= 255 && board.fullMoveNumber() <= 32000,
            "Limite des compteurs FEN atteinte (255 demi-coups sans prise/pion, coup 32000).");
}

std::pair<chess::GameResultReason, chess::GameResult> gameResult(const chess::Board &board) {
    using Reason = chess::GameResultReason;
    using Result = chess::GameResult;
    if (!chess::movegen::anylegalmoves(board))
        return board.inCheck() ? std::pair{Reason::CHECKMATE, Result::LOSE}
                               : std::pair{Reason::STALEMATE, Result::DRAW};
    if (board.isInsufficientMaterial())
        return {Reason::INSUFFICIENT_MATERIAL, Result::DRAW};
    if (board.isHalfMoveDraw())
        return {Reason::FIFTY_MOVE_RULE, Result::DRAW};
    if (board.isRepetition())
        return {Reason::THREEFOLD_REPETITION, Result::DRAW};
    return {Reason::NONE, Result::NONE};
}

chess::Board checkedBoard(const std::string &fen, bool variant960) {
    require(fen.size() < 256, "FEN trop longue.");
    std::istringstream input(fen);
    std::array<std::string, 6> f;
    for (auto &x : f)
        require(bool(input >> x), "Une FEN doit contenir six champs.");
    std::string extra;
    require(!(input >> extra), "Champs FEN supplémentaires.");
    require(f[1] == "w" || f[1] == "b", "Trait invalide dans la FEN.");
    std::array<char, 64> squares{};
    int whitePieces = 0, blackPieces = 0, whitePawns = 0, blackPawns = 0;
    int rank = 7, file = 0, whiteKing = 0, blackKing = 0;
    for (char c : f[0]) {
        if (c == '/') {
            require(file == 8 && rank > 0, "Rangée FEN invalide.");
            --rank;
            file = 0;
        } else if (c >= '1' && c <= '8') {
            file += c - '0';
            require(file <= 8, "Rangée FEN trop longue.");
        } else {
            require(std::string("prnbqkPRNBQK").find(c) != std::string::npos && file < 8,
                    "Pièce FEN invalide.");
            require((c != 'p' && c != 'P') || (rank != 0 && rank != 7), "Pion sur une rangée de promotion.");
            squares[rank * 8 + file++] = c;
            whiteKing += c == 'K';
            blackKing += c == 'k';
            if (std::isupper(static_cast<unsigned char>(c)))
                ++whitePieces;
            else
                ++blackPieces;
            whitePawns += c == 'P';
            blackPawns += c == 'p';
        }
    }
    require(rank == 0 && file == 8 && whiteKing == 1 && blackKing == 1,
            "La position doit comporter huit rangées et un roi par couleur.");
    require(whitePieces <= 16 && blackPieces <= 16 && whitePawns <= 8 && blackPawns <= 8,
            "Trop de pièces ou de pions dans la position.");
    // std::regex bâtit son automate à la construction : la refaire à chaque position
    // validée revient à la rebâtir des millions de fois au cours d'un import. Statiques,
    // elles sont construites une fois ; regex_match ne les modifie pas, donc les fils
    // de lecture peuvent les partager.
    static const std::regex classicCastling("K?Q?k?q?"), chess960Castling("[A-HKQa-hkq]{1,4}");
    require(f[2] == "-" || std::regex_match(f[2], variant960 ? chess960Castling : classicCastling),
            "Droits de roque invalides.");
    if (variant960 && f[2] != "-") {
        std::string seen;
        int wings = 0;
        for (char c : f[2]) {
            const bool white = std::isupper(static_cast<unsigned char>(c));
            const int offset = white ? 0 : 56;
            const char king = white ? 'K' : 'k', rook = white ? 'R' : 'r';
            auto first = squares.begin() + offset;
            auto k = std::find(first, first + 8, king);
            require(k != first + 8, "Roi hors de sa rangée de roque.");
            int rookFile = std::toupper(static_cast<unsigned char>(c)) - 'A';
            if (c == 'K' || c == 'k') {
                rookFile = 7;
                while (rookFile > k - first && squares[offset + rookFile] != rook)
                    --rookFile;
                require(rookFile > k - first, "Tour de petit roque absente.");
            } else if (c == 'Q' || c == 'q') {
                rookFile = 0;
                while (rookFile < k - first && squares[offset + rookFile] != rook)
                    ++rookFile;
                require(rookFile < k - first, "Tour de grand roque absente.");
            }
            require(rookFile >= 0 && rookFile < 8 && squares[offset + rookFile] == rook,
                    "Tour de roque incohérente.");
            const int wing = (white ? 0 : 2) + (rookFile > k - first ? 1 : 0);
            require(!(wings & (1 << wing)), "Deux droits de roque du même côté du roi.");
            wings |= 1 << wing;
            char key = char(offset + rookFile);
            require(seen.find(key) == std::string::npos, "Droit de roque dupliqué.");
            seen += key;
        }
    }
    for (char c : variant960 ? std::string() : f[2]) {
        if (c == 'K')
            require(squares[4] == 'K' && squares[7] == 'R', "Roque blanc incohérent.");
        if (c == 'Q')
            require(squares[4] == 'K' && squares[0] == 'R', "Grand roque blanc incohérent.");
        if (c == 'k')
            require(squares[60] == 'k' && squares[63] == 'r', "Roque noir incohérent.");
        if (c == 'q')
            require(squares[60] == 'k' && squares[56] == 'r', "Grand roque noir incohérent.");
    }
    if (f[3] != "-") {
        require(f[3].size() == 2 && f[3][0] >= 'a' && f[3][0] <= 'h' && f[3][1] == (f[1] == "w" ? '6' : '3'),
                "Case en passant invalide.");
        const int ep = (f[3][1] - '1') * 8 + f[3][0] - 'a';
        require(!squares[ep] && squares[ep + (f[1] == "w" ? -8 : 8)] == (f[1] == "w" ? 'p' : 'P'),
                "Prise en passant incohérente.");
    }
    for (int i : {4, 5}) {
        require(!f[i].empty() && f[i].size() < 6 &&
                    std::all_of(f[i].begin(), f[i].end(), [](unsigned char c) { return std::isdigit(c); }),
                "Compteurs FEN invalides.");
        const auto value = std::stoi(f[i]);
        require(i == 4 ? value <= 255 : (value >= 1 && value <= 32000), "Compteur FEN hors limites.");
    }
    chess::Board board(chess::constants::STARTPOS, variant960);
    // Les champs relus, et non le texte reçu : la bibliothèque ne coupe qu'aux espaces, et
    // prendrait un retour à la ligne ou une tabulation pour un droit de roque.
    require(board.setFen(f[0] + ' ' + f[1] + ' ' + f[2] + ' ' + f[3] + ' ' + f[4] + ' ' + f[5]), "FEN invalide.");
    require(!board.isAttacked(board.kingSq(~board.sideToMove()), board.sideToMove()),
            "Le roi du camp qui vient de jouer est en échec.");
    require(chess::attacks::attackers(board, ~board.sideToMove(), board.kingSq(board.sideToMove())).count() <= 2,
            "Trois pièces donnent échec à la fois : aucune partie n’y mène.");
    return board;
}

Game::Game(const std::string &fen, bool variant960) : chess960(variant960) {
    const auto b = checkedBoard(fen, chess960);
    // « ? » pour les joueurs, comme le veut le PGN : un nom en français partait tel quel
    // dans les exports et la liste des parties ; l'interface l'affiche dans sa langue.
    tags = {{"Event", "Étude Trait64"}, {"Site", "?"},      {"Date", "????.??.??"}, {"Round", "?"},
            {"White", "?"},             {"Black", "?"},     {"Result", "*"}};
    if (chess960)
        tags["Variant"] = "Chess960";
    Node root;
    root.fen = b.getFen();
    root.hash = b.hash();
    nodes.push_back(root);
    if (chess960 || root.fen != chess::constants::STARTPOS) {
        tags["SetUp"] = "1";
        tags["FEN"] = root.fen;
    }
}

chess::Board Game::boardAt(int node) const {
    require(node >= 0 && node < int(nodes.size()), "Position introuvable.");
    std::vector<int> path;
    for (int n = node; n > 0; n = nodes[n].parent)
        path.push_back(n);
    auto board = checkedBoard(nodes[0].fen, chess960);
    for (auto it = path.rbegin(); it != path.rend(); ++it)
        board.makeMove(chess::uci::uciToMove(board, nodes[*it].uci));
    return board;
}

const chess::Board &Game::boardOf(int node) const {
    require(node >= 0 && node < int(nodes.size()), "Position introuvable.");
    // La FEN fait foi : un nœud supprimé ou réécrit entre-temps ne ressert pas l'ancien.
    if (cachedNode_ != node || !cachedBoard_ || cachedFen_ != nodes[node].fen) {
        cachedBoard_ = checkedBoard(nodes[node].fen, chess960);
        cachedFen_ = nodes[node].fen;
        cachedNode_ = node;
    }
    return *cachedBoard_;
}

int Game::add(int parent, chess::Move move, std::string san, bool withoutCheck) {
    const auto uci = chess::uci::moveToUci(move, chess960);
    for (int c : nodes[parent].children)
        if (nodes[c].uci == uci)
            return c;
    require(nodes.size() < 100000, "Limite de 100 000 positions par étude atteinte.");
    Node n;
    n.parent = parent;
    n.uci = uci;
    n.san = san.empty() ? chess::uci::moveToSan(boardOf(parent), move) : std::move(san);
    // L'échiquier gardé passe d'une position à l'autre sans copie ; si la suite échoue, il
    // n'est plus celui de personne et sera relu.
    boardOf(parent);
    cachedNode_ = -1;
    auto &board = *cachedBoard_;
    board.makeMove(move);
    checkBoardCounters(board);
    if (withoutCheck && board.inCheck()) {
        chess::Movelist replies;
        chess::movegen::legalmoves(replies, board);
        n.san += replies.empty() ? '#' : '+';
    }
    n.fen = board.getFen();
    n.hash = board.hash();
    const int id = int(nodes.size());
    nodes[parent].children.push_back(id);
    nodes.push_back(std::move(n));
    // Le coup suivant part presque toujours d'ici : l'échiquier qui vient d'écrire cette
    // FEN la représente exactement, inutile de la relire.
    cachedFen_ = nodes.back().fen;
    cachedNode_ = id;
    return id;
}

int Game::play(int parent, const std::string &uci) {
    require(parent >= 0 && parent < int(nodes.size()), "Position parente introuvable.");
    for (int c : nodes[parent].children)
        if (nodes[c].uci == uci)
            return c;
    const auto &board = boardOf(parent);
    chess::Movelist moves;
    chess::movegen::legalmoves(moves, board);
    for (auto m : moves)
        if (chess::uci::moveToUci(m, chess960) == uci)
            return add(parent, m);
    throw std::runtime_error("Coup illégal : " + uci);
}

int Game::playSan(int parent, const std::string &san) {
    const auto &board = boardOf(parent);
    chess::Movelist moves;
    chess::movegen::legalmoves(moves, board);
    auto target = san;
    std::replace(target.begin(), target.end(), '0', 'O');
    target = stripCheck(target);
    // Écrire la notation de chaque coup légal pour la comparer en demandait une
    // trentaine par coup lu. Seuls ceux qui arrivent sur la case nommée — ou les roques,
    // pour un roque — peuvent correspondre : la comparaison exacte ne porte que sur eux.
    const bool castle = target.starts_with('O');
    const auto body = target.substr(0, target.find('='));
    const bool named = body.size() >= 2;
    const int square = named ? (body[body.size() - 1] - '1') * 8 + body[body.size() - 2] - 'a' : -1;
    // Une seule pièce de ce type peut y aller : la notation s'écrit sans rien départager, donc
    // sans recopier l'échiquier ni recalculer les coups légaux.
    if (!castle && named && body.size() == target.size()) {
        const auto kind = std::string_view("NBRQK").find(target.front());
        const bool pawn = kind == std::string_view::npos;
        const auto type = pawn ? chess::PieceType(chess::PieceType::PAWN)
                               : chess::PieceType(chess::PieceType::underlying(int(chess::PieceType::KNIGHT) + int(kind)));
        std::optional<chess::Move> only;
        int able = 0;
        for (const auto m : moves) {
            if (m.to().index() != square || m.typeOf() == chess::Move::CASTLING || m.typeOf() == chess::Move::PROMOTION ||
                board.at(m.from()).type() != type)
                continue;
            // Un pion qui prend nomme toujours sa colonne.
            if (pawn && board.isCapture(m) && target.front() != char('a' + m.from().index() % 8))
                continue;
            only = m;
            ++able;
        }
        if (able == 1) {
            std::string written;
            if (!pawn)
                written = target.front();
            if (board.isCapture(*only)) {
                if (pawn)
                    written = char('a' + only->from().index() % 8);
                written += 'x';
            }
            written.append(body, body.size() - 2, 2);
            if (written == target)
                return add(parent, *only, std::move(written), true);
        }
    }
    for (auto m : moves) {
        const bool castling = m.typeOf() == chess::Move::CASTLING;
        if (castling != castle || (!castle && named && m.to().index() != square))
            continue;
        if (auto written = chess::uci::moveToSan(board, m); stripCheck(written) == target)
            return add(parent, m, std::move(written));
    }
    // Historical PGN exports sometimes include an unnecessary origin, e.g. Rd1d2.
    // Accept it only when it identifies exactly one legal move, with the correct
    // capture marker. Pawns, promotions and castling keep their canonical syntax.
    std::string candidate;
    if (!target.empty() && std::string("KQRBN").find(target.front()) != std::string::npos) {
        for (auto m : moves) {
            const auto canonical = stripCheck(chess::uci::moveToSan(board, m));
            if (canonical.front() != target.front() || m.typeOf() == chess::Move::CASTLING)
                continue;
            const auto origin = std::string(m.from());
            const auto suffix = (board.isCapture(m) ? "x" : "") + std::string(m.to());
            const auto piece = target.substr(0, 1);
            if (target != piece + origin + suffix && target != piece + origin.substr(0, 1) + suffix &&
                target != piece + origin.substr(1, 1) + suffix)
                continue;
            require(candidate.empty(), "Coup PGN ambigu : " + san);
            candidate = chess::uci::moveToUci(m, chess960);
        }
    }
    if (!candidate.empty())
        return play(parent, candidate);
    throw std::runtime_error("Coup PGN invalide : " + san + " (position " + std::to_string(parent) + ")");
}

std::vector<int> Game::mainline() const {
    std::vector<int> out{0};
    while (!nodes[out.back()].children.empty())
        out.push_back(nodes[out.back()].children[0]);
    return out;
}

void Game::promote(int node) {
    require(node > 0 && node < int(nodes.size()), "Sélectionnez un coup.");
    auto &children = nodes[nodes[node].parent].children;
    const auto it = std::find(children.begin(), children.end(), node);
    require(it != children.end(), "Variante supprimée.");
    std::rotate(children.begin(), it, it + 1);
}
void Game::removeVariation(int node) {
    require(node > 0 && node < int(nodes.size()), "La position initiale ne peut pas être supprimée.");
    auto &children = nodes[nodes[node].parent].children;
    children.erase(std::remove(children.begin(), children.end(), node), children.end());
}

std::string Game::pgn() const {
    std::ostringstream out;
    const std::vector<std::string> roster{"Event", "Site", "Date", "Round", "White", "Black", "Result"};
    for (const auto &key : roster)
        out << '[' << key << " \"" << quote(tags.contains(key) ? tags.at(key) : "?") << "\"]\n";
    for (const auto &[key, value] : tags)
        if (std::find(roster.begin(), roster.end(), key) == roster.end())
            out << '[' << key << " \"" << quote(value) << "\"]\n";
    out << '\n';
    if (!nodes[0].comment.empty())
        out << '{' << annotation(nodes[0].comment) << "} ";
    std::function<void(int, int)> line = [&](int node, int depth) {
        require(depth <= 128, "Trop de niveaux de variantes.");
        while (node > 0) {
            const auto &n = nodes[node];
            // Le numéro du coup et le trait se lisent dans la FEN du parent, déjà validée
            // à sa création : reconstruire un échiquier pour deux champs était inutile.
            const auto &fen = nodes[n.parent].fen;
            const auto turn = fen.find(' ');
            out << fen.substr(fen.rfind(' ') + 1) << (fen[turn + 1] == 'w' ? ". " : "... ") << n.san << ' ';
            for (int nag : n.nags)
                out << '$' << nag << ' ';
            if (!n.comment.empty())
                out << '{' << annotation(n.comment) << "} ";
            const auto &siblings = nodes[n.parent].children;
            if (!siblings.empty() && siblings[0] == node)
                for (size_t i = 1; i < siblings.size(); ++i) {
                    out << "( ";
                    line(siblings[i], depth + 1);
                    out << ") ";
                }
            node = n.children.empty() ? -1 : n.children[0];
        }
    };
    if (!nodes[0].children.empty())
        line(nodes[0].children[0], 0);
    out << (tags.contains("Result") && result(tags.at("Result")) ? tags.at("Result") : "*") << "\n\n";
    return out.str();
}

std::vector<Game> parsePgn(const std::string &text, size_t maxGames,
                           const std::function<void()> &checkpoint) {
    if (checkpoint)
        checkpoint();
    require(text.size() <= 64 * 1024 * 1024, "PGN limité à 64 Mio par import.");
    std::vector<Game> games;
    Game game;
    std::map<std::string, std::string> headers;
    bool started = false, touched = false;
    int node = 0;
    std::vector<int> stack;
    // La partie finie, les joueurs posent les rois au centre d'un échiquier électronique pour
    // en donner le résultat ; la retransmission y voit un coup de roi, illégal. Il ne compte
    // que s'il est suivi d'autre chose : on garde son erreur en attendant de le savoir.
    std::string kingsPlaced;
    auto start = [&] {
        if (started)
            return;
        // Les organisateurs écrivent « fischerandom », « Chess960 », « Fischer Random »… : seules
        // les lettres et les chiffres comptent, sans casse.
        const auto declared = headers.find("Variant");
        const auto named = declared == headers.end() ? std::string() : declared->second;
        std::string variant;
        for (const unsigned char c : named)
            if (std::isalnum(c))
                variant += char(std::tolower(c));
        const bool frc = variant == "chess960" || variant == "fischerandom" || variant == "fischerrandom" ||
                         variant == "freestyle";
        require(frc || variant.empty() || variant == "standard" || variant == "fromposition" ||
                    variant == "chess" || variant == "normal",
                "Variante non prise en charge : " + named);
        require(!frc || headers.contains("FEN"), "Une partie Chess960 doit préciser sa FEN initiale.");
        const auto fen =
            headers.contains("FEN") ? headers["FEN"] : std::string(chess::constants::STARTPOS);
        try {
            game = Game(fen, frc);
        } catch (const std::exception &) {
            // Des tournois de Chess960 paraissent comme de simples positions de départ : leurs
            // droits de roque n'ont de sens que dans cette variante.
            if (variant != "fromposition")
                throw;
            game = Game(fen, true);
        }
        for (const auto &[k, v] : headers)
            game.tags[k] = v;
        game.nodes.reserve(128); // une partie ordinaire, d'un coup : chaque agrandissement déplaçait tout
        started = true;
    };
    auto finish = [&] {
        require(stack.empty(), "Variante PGN non fermée.");
        if (!touched)
            return;
        start();
        require(games.size() < maxGames, "Trop de parties dans cet import.");
        // Un fichier de problèmes compte des centaines de milliers de parties de trois coups.
        if (game.nodes.capacity() > 2 * game.nodes.size())
            game.nodes.shrink_to_fit();
        games.push_back(std::move(game));
        game = Game();
        headers.clear();
        started = touched = false;
        kingsPlaced.clear();
        node = 0;
    };
    size_t i = text.starts_with("\xEF\xBB\xBF") ? 3 : 0;
    while (i < text.size()) {
        if (checkpoint)
            checkpoint();
        char c = text[i];
        if (std::isspace(static_cast<unsigned char>(c))) {
            ++i;
            continue;
        }
        if (c == '%' && (i == 0 || text[i - 1] == '\n')) {
            while (i < text.size() && text[i] != '\n')
                ++i;
            continue;
        }
        if (c == '[') {
            if (started)
                finish();
            ++i;
            while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i])))
                ++i;
            std::string key, value;
            while (i < text.size() && (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '_'))
                key += text[i++];
            require(!key.empty(), "Nom de balise PGN absent.");
            while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i])))
                ++i;
            require(i < text.size() && text[i++] == '"', "Valeur PGN sans guillemet.");
            bool closed = false;
            while (i < text.size()) {
                char v = text[i++];
                if (v == '"') {
                    closed = true;
                    break;
                }
                if (v == '\\' && i < text.size())
                    v = text[i++];
                value += v;
            }
            require(closed, "Balise PGN non fermée.");
            while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i])))
                ++i;
            require(i < text.size() && text[i++] == ']', "Balise PGN sans crochet fermant.");
            headers[key] = value;
            touched = true;
            continue;
        }
        touched = true;
        start();
        if (c == '{' || c == ';') {
            ++i;
            std::string comment;
            while (i < text.size() && text[i] != (c == '{' ? '}' : '\n'))
                comment += text[i++];
            if (c == '{')
                require(i < text.size(), "Commentaire PGN non fermé.");
            if (i < text.size())
                ++i;
            if (!kingsPlaced.empty())
                continue; // la pendule du faux coup
            if (!game.nodes[node].comment.empty())
                game.nodes[node].comment += '\n';
            game.nodes[node].comment += comment;
            continue;
        }
        if (c == '(') {
            require(node != 0 && stack.size() < 128, "Variante PGN mal placée ou trop profonde.");
            stack.push_back(node);
            node = game.nodes[node].parent;
            ++i;
            continue;
        }
        if (c == ')') {
            require(!stack.empty(), "Parenthèse PGN inattendue.");
            node = stack.back();
            stack.pop_back();
            ++i;
            continue;
        }
        require(c != '}' && c != ']', "Délimiteur PGN inattendu.");
        std::string token;
        while (i < text.size() && !std::isspace(static_cast<unsigned char>(text[i])) &&
               std::string_view("{}();[]").find(text[i]) == std::string_view::npos)
            token += text[i++];
        require(!token.empty(), "Texte PGN inattendu.");
        if (result(token)) {
            if (stack.empty()) {
                game.tags["Result"] = token;
                finish();
            }
            continue;
        }
        if (token[0] == '$') {
            static const std::regex nagPattern("\\$[0-9]{1,3}");
            require(std::regex_match(token, nagPattern), "NAG invalide.");
            int nag = std::stoi(token.substr(1));
            require(nag <= 255, "NAG hors limites.");
            game.nodes[node].nags.push_back(nag);
            continue;
        }
        size_t j = 0;
        while (j < token.size() && std::isdigit(static_cast<unsigned char>(token[j])))
            ++j;
        if (j < token.size() && token[j] == '.') {
            while (j < token.size() && token[j] == '.')
                ++j;
            token.erase(0, j);
        }
        if (token.empty() || token == "..." || token == "e.p.")
            continue;
        std::string suffix;
        while (!token.empty() && (token.back() == '!' || token.back() == '?')) {
            suffix = token.back() + suffix;
            token.pop_back();
        }
        static const std::map<std::string, int> nags{{"!", 1},  {"?", 2},  {"!!", 3},
                                                     {"??", 4}, {"!?", 5}, {"?!", 6}};
        if (!kingsPlaced.empty()) {
            // Une vraie suite reprend : l'erreur était bien dans la partie.
            require(token.starts_with('K'), kingsPlaced);
            continue;
        }
        if (!token.empty()) {
            try {
                node = game.playSan(node, token);
            } catch (const std::exception &e) {
                if (!stack.empty() || !token.starts_with('K'))
                    throw;
                kingsPlaced = e.what();
                continue;
            }
        }
        if (nags.contains(suffix))
            game.nodes[node].nags.push_back(nags.at(suffix));
    }
    finish();
    return games;
}

std::string positionKey(const std::string &fen) {
    std::istringstream in(fen);
    std::string out, field;
    for (int i = 0; i < 4 && in >> field; ++i) {
        if (i)
            out += ' ';
        out += field;
    }
    return out;
}
std::uint64_t positionHash(const std::string &fen) {
    std::istringstream in(fen);
    std::array<std::string, 6> field{"", "w", "-", "-", "0", "1"};
    for (auto &value : field)
        if (!(in >> value))
            break;
    const bool variant960 = field[2].find_first_not_of("KQkq-") != std::string::npos;
    const chess::Board board(field[0] + ' ' + field[1] + ' ' + field[2] + ' ' + field[3] + ' ' + field[4] +
                                 ' ' + field[5],
                             variant960);
    return board.hash();
}
std::uint64_t pawnKey(const std::string &fen) {
    // FNV-1a over the squares of white and black pawns, read straight from the FEN placement.
    std::uint64_t key = 1469598103934665603ULL;
    int square = 56; // a8, the first square of a FEN
    for (const char c : fen) {
        if (c == ' ')
            break;
        if (c == '/')
            square -= 16;
        else if (c >= '1' && c <= '8')
            square += c - '0';
        else {
            if (c == 'P' || c == 'p') {
                key ^= std::uint64_t(square << 1 | (c == 'p'));
                key *= 1099511628211ULL;
            }
            ++square;
        }
    }
    return key;
}
int extendMainline(Game &game, const Game &fresh, bool &added) {
    added = false;
    int mine = 0, theirs = 0;
    while (!fresh.nodes[theirs].children.empty() && !game.nodes[mine].children.empty()) {
        const int next = fresh.nodes[theirs].children[0], ours = game.nodes[mine].children[0];
        if (game.nodes[ours].uci != fresh.nodes[next].uci)
            return -1;
        mine = ours;
        theirs = next;
    }
    while (!fresh.nodes[theirs].children.empty()) {
        theirs = fresh.nodes[theirs].children[0];
        mine = game.play(mine, fresh.nodes[theirs].uci);
        game.nodes[mine].comment = fresh.nodes[theirs].comment;
        added = true;
    }
    // Ce que l'on suit va jusqu'au bout de sa propre ligne principale.
    while (!game.nodes[mine].children.empty())
        mine = game.nodes[mine].children[0];
    return mine;
}
uint64_t perft(chess::Board &board, int depth) {
    if (depth <= 0)
        return 1;
    chess::Movelist moves;
    chess::movegen::legalmoves(moves, board);
    if (depth == 1)
        return moves.size();
    uint64_t n = 0;
    for (const auto m : moves) {
        board.makeMove(m);
        n += perft(board, depth - 1);
        board.unmakeMove(m);
    }
    return n;
}
Game mergeGames(const std::vector<Game> &games, int *skipped) {
    require(!games.empty(), "Aucune partie à fusionner.");
    Game merged = games.front();
    merged.tags.erase("Result");
    int left = 0;
    const auto tag = [](const Game &game, const char *name) {
        const auto it = game.tags.find(name);
        return it == game.tags.end() || it->second.empty() || it->second == "?" ? std::string("?")
                                                                                : it->second;
    };
    for (size_t i = 1; i < games.size(); ++i) {
        const auto &game = games[i];
        if (game.nodes[0].fen != merged.nodes[0].fen || game.chess960 != merged.chess960) {
            ++left;
            continue;
        }
        int at = 0;
        bool marked = false;
        for (int node : game.mainline()) {
            if (node == 0)
                continue;
            const auto before = merged.nodes[at].children.size();
            at = merged.play(at, game.nodes[node].uci);
            // Le premier coup nouveau dit d'où vient la variante.
            if (!marked && merged.nodes[at].children.empty() &&
                merged.nodes[merged.nodes[at].parent].children.size() > before &&
                merged.nodes[at].comment.empty()) {
                // L'année, si elle est connue : « ????.??.?? » est la date inconnue du PGN.
                const auto year = tag(game, "Date").substr(0, 4);
                merged.nodes[at].comment = tag(game, "White") + " – " + tag(game, "Black") +
                                           (year.find('?') == std::string::npos ? ", " + year : "") + " (" +
                                           tag(game, "Result") + ")";
                marked = true;
            }
        }
    }
    // Le titre d'un onglet vient des noms des joueurs : « Fusion — 3 parties ».
    const auto count = std::to_string(games.size() - left);
    merged.tags["Event"] = "Fusion de " + count + " parties";
    merged.tags["White"] = "Fusion";
    merged.tags["Black"] = count + " parties";
    merged.tags["Result"] = "*";
    if (skipped)
        *skipped = left;
    return merged;
}
} // namespace t64
