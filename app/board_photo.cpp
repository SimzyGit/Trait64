// SPDX-License-Identifier: AGPL-3.0-or-later
#include "board_photo.h"
#include <QPainter>
#include <QTransform>
#include <algorithm>
#include <cmath>
#include <limits>

namespace t64 {
namespace {
// Ce que montre une case d'après une FEN : 0 vide, 1 blanche, 2 noire ; a8 d'abord.
std::array<int, 64> occupancy(const std::string &fen) {
    std::array<int, 64> out{};
    size_t at = 0;
    for (const char c : fen) {
        if (c == ' ' || at >= 64)
            break;
        if (c == '/')
            continue;
        if (c >= '1' && c <= '8')
            at += size_t(c - '0');
        else
            out[at++] = c >= 'a' ? 2 : 1;
    }
    return out;
}
// La case de la photo qui montre la case `square`, la photo ayant tourné de `turns` quarts.
size_t turned(size_t square, int turns) {
    size_t row = square / 8, column = square % 8;
    for (int i = 0; i < turns; ++i)
        std::tie(row, column) = std::pair(column, 7 - row);
    return row * 8 + column;
}
struct Spread {
    double sum = 0, squares = 0;
    int count = 0;
    void add(double value) { sum += value, squares += value * value, ++count; }
    double error() const { return count ? squares - sum * sum / count : 0; }
    double mean() const { return count ? sum / count : 0; }
};
// Ce qui reste inexpliqué quand on range les cases comme cette position le veut. Une case vide
// claire ressemble aux autres cases vides claires, une pièce blanche sur case noire à ses
// semblables : six familles, et peu d'écart dans chacune si la position est la bonne.
double misfit(const std::array<SquareTone, 64> &tones, const std::array<int, 64> &board, int turns) {
    std::array<Spread, 6> light, grain;
    for (size_t square = 0; square < 64; ++square) {
        const auto &tone = tones[turned(square, turns)];
        const auto family = size_t(board[square]) * 2 + (square / 8 + square % 8) % 2;
        light[family].add(tone.light);
        grain[family].add(tone.grain);
    }
    double total = 0;
    for (size_t family = 0; family < 6; ++family)
        total += light[family].error() + grain[family].error();
    // Une pièce blanche plus sombre qu'une noire : couleurs inversées, mauvais côté.
    for (size_t shade = 0; shade < 2; ++shade)
        if (light[2 + shade].count && light[4 + shade].count && light[2 + shade].mean() < light[4 + shade].mean())
            total *= 1.5;
    return total;
}
} // namespace

QImage straightBoard(const QImage &photo, const QPolygonF &corners, int side) {
    if (photo.isNull() || corners.size() != 4)
        return {};
    QPolygonF from;
    for (const auto &corner : corners)
        from << QPointF(corner.x() * photo.width(), corner.y() * photo.height());
    // Chaque coin doit tourner du même côté, et l'échiquier couvrir un peu plus que quelques pixels.
    for (int i = 0; i < 4; ++i) {
        const auto a = from[(i + 1) % 4] - from[i], b = from[(i + 2) % 4] - from[(i + 1) % 4];
        if (a.x() * b.y() - a.y() * b.x() < 400)
            return {};
    }
    QTransform map;
    const QPolygonF to{{{0, 0}, {qreal(side), 0}, {qreal(side), qreal(side)}, {0, qreal(side)}}};
    if (!QTransform::quadToQuad(from, to, map))
        return {};
    QImage out(side, side, QImage::Format_RGB32);
    out.fill(Qt::black);
    QPainter painter(&out);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.setTransform(map);
    painter.drawImage(0, 0, photo);
    return out;
}

std::array<SquareTone, 64> squareTones(const QImage &board) {
    std::array<SquareTone, 64> tones;
    const auto grey = board.convertToFormat(QImage::Format_Grayscale8);
    const int cell = grey.width() / 8, margin = cell / 4;
    for (int square = 0; square < 64; ++square) {
        Spread spread;
        for (int y = margin; y < cell - margin; ++y) {
            const auto *line = grey.constScanLine(square / 8 * cell + y) + square % 8 * cell;
            for (int x = margin; x < cell - margin; ++x)
                spread.add(line[x]);
        }
        tones[size_t(square)] = {float(spread.mean()), float(std::sqrt(spread.error() / std::max(1, spread.count)))};
    }
    return tones;
}

PhotoMatch matchPhoto(const std::array<SquareTone, 64> &tones, const std::vector<std::string> &fens) {
    PhotoMatch found;
    std::array<int, 64> chosen{};
    double best = std::numeric_limits<double>::max(), second = best;
    for (size_t i = 0; i < fens.size(); ++i) {
        const auto board = occupancy(fens[i]);
        for (int turns = 0; turns < 4; ++turns) {
            const double error = misfit(tones, board, turns);
            if (error < best) {
                if (board != chosen)
                    second = best;
                best = error;
                chosen = board;
                found = {int(i), turns};
            } else if (error < second && board != chosen)
                second = error;
        }
    }
    // Ce que vaut l'échiquier sans aucune pièce expliquée sert d'étalon : une position qui
    // n'explique pas la moitié des écarts n'est pas celle de la photo.
    const double nothing = misfit(tones, {}, 0);
    if (best > nothing * 0.5 || best > second * 0.97)
        found.candidate = -1;
    return found;
}

QString guessedOccupancy(const std::array<SquareTone, 64> &photo, int turns) {
    std::array<SquareTone, 64> tones;
    for (size_t i = 0; i < 64; ++i)
        tones[i] = photo[turned(i, turns & 3)];
    // Une case vide est unie : la plupart des cases vides donnent le grain ordinaire.
    std::array<float, 64> grains;
    std::ranges::transform(tones, grains.begin(), &SquareTone::grain);
    std::ranges::sort(grains);
    // La plus grande marche entre deux grains voisins sépare les vides (32 au moins) des pièces.
    size_t cut = 64;
    float step = 4;
    for (size_t i = 32; i < 64; ++i)
        if (grains[i] - grains[i - 1] > step)
            step = grains[i] - grains[i - 1], cut = i;
    const float limit = cut == 64 ? 256 : (grains[cut] + grains[cut - 1]) / 2;
    // Les pièces se partagent en claires et sombres par rapport aux cases de même couleur.
    std::array<Spread, 2> pieces;
    for (size_t i = 0; i < 64; ++i)
        if (tones[i].grain > limit)
            pieces[(i / 8 + i % 8) % 2].add(tones[i].light);
    QString fen;
    for (size_t i = 0, empty = 0; i < 64; ++i) {
        const bool piece = tones[i].grain > limit;
        if (!piece)
            ++empty;
        if (empty && (piece || i % 8 == 7))
            fen += QString::number(empty), empty = 0;
        if (piece)
            fen += tones[i].light > pieces[(i / 8 + i % 8) % 2].mean() ? 'P' : 'p';
        if (i % 8 == 7 && i < 63)
            fen += '/';
    }
    return fen + " w - - 0 1";
}
} // namespace t64
