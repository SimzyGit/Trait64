// SPDX-License-Identifier: AGPL-3.0-or-later
#include "voice.h"
#include <algorithm>
#include <cctype>
#include <map>
#include <sstream>
#include <vector>

namespace t64 {
namespace {
struct Words {
    const char *pieces[6]; // pion, cavalier, fou, tour, dame, roi
    const char *takes, *check, *mate, *shortCastle, *longCastle, *promotes;
};

const Words &words(const std::string &language) {
    static const std::map<std::string, Words> table{
        {"fr", {{"pion", "cavalier", "fou", "tour", "dame", "roi"}, "prend", "échec", "échec et mat", "petit roque", "grand roque", "promotion"}},
        {"en", {{"pawn", "knight", "bishop", "rook", "queen", "king"}, "takes", "check", "checkmate", "castles kingside", "castles queenside", "promotes to"}},
        {"es", {{"peón", "caballo", "alfil", "torre", "dama", "rey"}, "captura", "jaque", "jaque mate", "enroque corto", "enroque largo", "corona"}},
        {"de", {{"Bauer", "Springer", "Läufer", "Turm", "Dame", "König"}, "schlägt", "Schach", "Schachmatt", "kurze Rochade", "lange Rochade", "Umwandlung in"}},
        {"it", {{"pedone", "cavallo", "alfiere", "torre", "donna", "re"}, "prende", "scacco", "scacco matto", "arrocco corto", "arrocco lungo", "promozione a"}},
        {"pt", {{"peão", "cavalo", "bispo", "torre", "dama", "rei"}, "captura", "xeque", "xeque-mate", "roque pequeno", "roque grande", "promove a"}},
        {"nl", {{"pion", "paard", "loper", "toren", "dame", "koning"}, "slaat", "schaak", "schaakmat", "korte rochade", "lange rochade", "promoveert tot"}},
        {"pl", {{"pion", "skoczek", "goniec", "wieża", "hetman", "król"}, "bije", "szach", "szach i mat", "krótka roszada", "długa roszada", "promocja"}},
        {"cs", {{"pěšec", "jezdec", "střelec", "věž", "dáma", "král"}, "bere", "šach", "šach mat", "malá rošáda", "velká rošáda", "proměna"}}};
    const auto it = table.find(language.substr(0, 2));
    return it == table.end() ? table.at("en") : it->second;
}

int pieceIndex(char letter) {
    const std::string order = "PNBRQK";
    const auto at = order.find(letter);
    return at == std::string::npos ? -1 : int(at);
}

// Ce qu'une phrase reconnue peut dire, mot par mot. Plusieurs graphies par mot : le
// modèle écrit « bé » ou « b », « for » pour « four »…
struct Lexicon {
    std::map<std::string, int> pieces, files, ranks;
    std::vector<std::string> takes, shortCastle, longCastle, castle, promotes;
};

const Lexicon &lexicon(const std::string &language) {
    static const Lexicon fr{
        {{"pion", 0}, {"cavalier", 1}, {"fou", 2}, {"tour", 3}, {"dame", 4}, {"reine", 4}, {"roi", 5}},
        {{"a", 0}, {"b", 1}, {"bé", 1}, {"c", 2}, {"cé", 2}, {"d", 3}, {"dé", 3}, {"e", 4}, {"f", 5}, {"effe", 5}, {"g", 6}, {"gé", 6}, {"h", 7}, {"hache", 7}},
        {{"un", 0}, {"deux", 1}, {"trois", 2}, {"quatre", 3}, {"cinq", 4}, {"six", 5}, {"sept", 6}, {"huit", 7}},
        {"prend", "prise", "x"}, {"petit"}, {"grand"}, {"roque"}, {"promotion", "promeut", "promu"}};
    static const Lexicon en{
        {{"pawn", 0}, {"knight", 1}, {"night", 1}, {"bishop", 2}, {"rook", 3}, {"queen", 4}, {"king", 5}},
        {{"a", 0}, {"alpha", 0}, {"b", 1}, {"bee", 1}, {"bravo", 1}, {"c", 2}, {"see", 2}, {"charlie", 2}, {"d", 3}, {"dee", 3}, {"delta", 3},
         {"e", 4}, {"echo", 4}, {"f", 5}, {"eff", 5}, {"foxtrot", 5}, {"g", 6}, {"gee", 6}, {"golf", 6}, {"h", 7}, {"aitch", 7}, {"hotel", 7}},
        {{"one", 0}, {"two", 1}, {"to", 1}, {"too", 1}, {"three", 2}, {"four", 3}, {"for", 3}, {"five", 4}, {"six", 5}, {"seven", 6}, {"eight", 7}},
        {"takes", "take", "captures", "x"}, {"kingside", "short"}, {"queenside", "long"}, {"castle", "castles", "castling"}, {"promotes", "promote", "promotion"}};
    return language.rfind("fr", 0) == 0 ? fr : en;
}

std::vector<std::string> tokens(const std::string &text) {
    std::string clean;
    for (unsigned char c : text)
        clean += (c < 128 && !std::isalnum(c)) ? ' ' : char(std::tolower(c));
    std::vector<std::string> out;
    std::istringstream in(clean);
    for (std::string word; in >> word;) {
        // « e4 », « f3 » arrivent parfois collés : on les sépare.
        if (word.size() == 2 && word[0] >= 'a' && word[0] <= 'h' && word[1] >= '1' && word[1] <= '8') {
            out.push_back(word.substr(0, 1));
            out.push_back(word.substr(1));
        } else {
            out.push_back(word);
        }
    }
    return out;
}

bool among(const std::vector<std::string> &list, const std::string &word) {
    return std::find(list.begin(), list.end(), word) != list.end();
}
} // namespace

std::string spokenMove(const std::string &san, const std::string &language) {
    const auto &w = words(language);
    std::string core = san;
    std::string suffix;
    while (!core.empty() && (core.back() == '+' || core.back() == '#' || core.back() == '!' || core.back() == '?')) {
        if (core.back() == '#')
            suffix = w.mate;
        else if (core.back() == '+' && suffix.empty())
            suffix = w.check;
        core.pop_back();
    }
    std::string spoken;
    if (core.rfind("O-O-O", 0) == 0 || core.rfind("0-0-0", 0) == 0) {
        spoken = w.longCastle;
    } else if (core.rfind("O-O", 0) == 0 || core.rfind("0-0", 0) == 0) {
        spoken = w.shortCastle;
    } else {
        std::string promotion;
        if (const auto eq = core.find('='); eq != std::string::npos) {
            if (const int p = eq + 1 < core.size() ? pieceIndex(core[eq + 1]) : -1; p > 0)
                promotion = std::string(w.promotes) + " " + w.pieces[p];
            core.erase(eq);
        }
        std::size_t at = 0;
        if (const int p = core.empty() ? -1 : pieceIndex(core[0]); p > 0) {
            spoken = w.pieces[p];
            at = 1;
        }
        // Le reste : départ éventuel (lettre, chiffre ou case), « x », arrivée.
        const auto capture = core.find('x', at);
        const auto origin = core.substr(at, (capture == std::string::npos ? core.size() - 2 : capture) - at);
        const auto target = core.size() >= 2 ? core.substr(core.size() - 2) : core;
        for (const auto &part : {origin, capture == std::string::npos ? std::string() : std::string(w.takes), target})
            if (!part.empty())
                spoken += (spoken.empty() ? "" : " ") + part;
        if (!promotion.empty())
            spoken += " " + promotion;
    }
    if (!spoken.empty())
        spoken[0] = char(std::toupper(static_cast<unsigned char>(spoken[0])));
    return suffix.empty() ? spoken : spoken + ", " + suffix;
}

std::string moveFromSpeech(const chess::Board &board, const std::string &text, const std::string &language,
                           bool chess960) {
    const auto &lex = lexicon(language);
    int piece = -1, promotion = -1, pendingFile = -1, castle = 0; // castle : 1 petit, 2 grand, 3 l'un ou l'autre
    bool capture = false, afterSquare = false, promoting = false;
    std::vector<int> squares, loneFiles, loneRanks;
    const auto words = tokens(text);
    for (const auto &word : words) {
        if (const auto f = lex.files.find(word); f != lex.files.end()) {
            if (pendingFile >= 0)
                loneFiles.push_back(pendingFile);
            pendingFile = f->second;
            continue;
        }
        int rank = -1;
        if (word.size() == 1 && word[0] >= '1' && word[0] <= '8')
            rank = word[0] - '1';
        else if (const auto r = lex.ranks.find(word); r != lex.ranks.end())
            rank = r->second;
        if (rank >= 0) {
            if (pendingFile >= 0) {
                squares.push_back(rank * 8 + pendingFile);
                afterSquare = true;
            } else {
                loneRanks.push_back(rank);
            }
            pendingFile = -1;
            continue;
        }
        if (pendingFile >= 0)
            loneFiles.push_back(pendingFile), pendingFile = -1;
        if (const auto p = lex.pieces.find(word); p != lex.pieces.end()) {
            (afterSquare || promoting ? promotion : piece) = p->second;
        } else if (among(lex.takes, word)) {
            capture = true;
        } else if (among(lex.promotes, word)) {
            promoting = true;
        } else if (among(lex.shortCastle, word)) {
            castle = 1;
        } else if (among(lex.longCastle, word)) {
            castle = 2;
        } else if (among(lex.castle, word) && !castle) {
            castle = 3;
        }
    }
    if (pendingFile >= 0)
        loneFiles.push_back(pendingFile);
    // « grand roque » : « grand » seul ne suffit pas, il faut « roque » quelque part.
    const bool saidCastle = std::any_of(words.begin(), words.end(), [&](const auto &w) { return among(lex.castle, w); });
    if (castle && castle != 3 && !saidCastle && language.rfind("fr", 0) == 0)
        castle = 0;

    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    std::string found;
    int matches = 0;
    for (const auto &move : legal) {
        const bool isCastle = move.typeOf() == chess::Move::CASTLING;
        if (castle) {
            if (!isCastle)
                continue;
            const bool kingside = move.to().file() > move.from().file();
            if ((castle == 1 && !kingside) || (castle == 2 && kingside))
                continue;
        } else {
            if (squares.empty() || isCastle)
                continue;
            if (move.to().index() != squares.back())
                continue;
            if (squares.size() >= 2 && move.from().index() != squares[squares.size() - 2])
                continue;
            const int type = int(board.at(move.from()).type());
            // Sans pièce nommée ni case de départ, « e4 » désigne un pion.
            if (piece >= 0 ? type != piece : (squares.size() < 2 && type != 0))
                continue;
            if (!loneFiles.empty() && int(move.from().file()) != loneFiles.back())
                continue;
            if (!loneRanks.empty() && int(move.from().rank()) != loneRanks.back())
                continue;
            if (capture && !board.isCapture(move))
                continue;
            if (move.typeOf() == chess::Move::PROMOTION && int(move.promotionType()) != (promotion > 0 ? promotion : 4))
                continue;
        }
        found = chess::uci::moveToUci(move, chess960);
        ++matches;
    }
    return matches == 1 ? found : std::string();
}

std::string speechGrammar(const std::string &language) {
    const auto &lex = lexicon(language);
    std::string json = "[";
    const auto add = [&](const std::string &word) { json += "\"" + word + "\","; };
    for (const auto *map : {&lex.pieces, &lex.files, &lex.ranks})
        for (const auto &[word, _] : *map)
            add(word);
    for (const auto *list : {&lex.takes, &lex.shortCastle, &lex.longCastle, &lex.castle, &lex.promotes})
        for (const auto &word : *list)
            if (word != "x")
                add(word);
    return json + "\"[unk]\"]";
}
} // namespace t64
