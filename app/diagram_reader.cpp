// SPDX-License-Identifier: AGPL-3.0-or-later
// Reconnaissance par silhouettes : chaque case est séparée de sa couleur de fond, sa
// silhouette comparée à celles des jeux de pièces fournis, sa teinte donne le camp.
#include "diagram_reader.h"
#include <QDir>
#include <QImageReader>
#include <QObject>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <vector>

namespace t64 {
namespace {
constexpr int kGrid = 24;
using Mask = std::array<float, kGrid * kGrid>;

int distance(QRgb a, QRgb b) {
    return std::abs(qRed(a) - qRed(b)) + std::abs(qGreen(a) - qGreen(b)) + std::abs(qBlue(a) - qBlue(b));
}
// La silhouette, recadrée sur sa boîte et ramenée à kGrid × kGrid : la taille de la
// pièce dans sa case varie d'un site à l'autre, pas sa forme.
Mask normalize(const std::vector<char> &inside, int w, int h, float *aspect) {
    int left = w, right = -1, top = h, bottom = -1;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (inside[size_t(y * w + x)])
                left = std::min(left, x), right = std::max(right, x), top = std::min(top, y),
                bottom = std::max(bottom, y);
    Mask mask{};
    if (right < left)
        return mask;
    *aspect = float(right - left + 1) / float(bottom - top + 1);
    for (int gy = 0; gy < kGrid; ++gy)
        for (int gx = 0; gx < kGrid; ++gx) {
            const int x = left + (gx * 2 + 1) * (right - left + 1) / (2 * kGrid);
            const int y = top + (gy * 2 + 1) * (bottom - top + 1) / (2 * kGrid);
            mask[size_t(gy * kGrid + gx)] = inside[size_t(y * w + x)] ? 1.f : 0.f;
        }
    return mask;
}
float overlap(const Mask &a, const Mask &b) {
    float both = 0, either = 0;
    for (size_t i = 0; i < a.size(); ++i)
        both += std::min(a[i], b[i]), either += std::max(a[i], b[i]);
    return either > 0 ? both / either : 0;
}
struct Template {
    char type; // pnbrqk
    Mask mask;
    float aspect = 1;
};
const std::vector<Template> &templates() {
    static const std::vector<Template> all = [] {
        std::vector<Template> out;
        for (const auto &set : QDir(":/assets/pieces").entryList(QDir::Dirs))
            for (const char *code :
                 {"wP", "wN", "wB", "wR", "wQ", "wK", "bP", "bN", "bB", "bR", "bQ", "bK"}) {
                QImageReader reader(":/assets/pieces/" + set + "/" + code + ".svg");
                reader.setScaledSize(QSize(96, 96));
                const auto image = reader.read().convertToFormat(QImage::Format_ARGB32);
                if (image.isNull())
                    continue;
                std::vector<char> inside(96 * 96);
                for (int y = 0; y < 96; ++y)
                    for (int x = 0; x < 96; ++x)
                        inside[size_t(y * 96 + x)] = qAlpha(image.pixel(x, y)) > 128;
                Template t{char(QChar(code[1]).toLower().toLatin1()), {}, 1};
                t.mask = normalize(inside, 96, 96, &t.aspect);
                out.push_back(t);
            }
        return out;
    }();
    return all;
}
// Tout ce que le fond de la case n'atteint pas depuis le bord : le contour d'une pièce
// blanche sur case claire suffit à enfermer son intérieur.
std::vector<char> silhouette(const QImage &cell, QRgb background) {
    const int w = cell.width(), h = cell.height();
    std::vector<char> reached(size_t(w * h), 0);
    std::vector<int> stack;
    const auto push = [&](int x, int y) {
        const auto i = size_t(y * w + x);
        if (!reached[i] && distance(cell.pixel(x, y), background) < 90)
            reached[i] = 1, stack.push_back(int(i));
    };
    for (int x = 0; x < w; ++x)
        push(x, 0), push(x, h - 1);
    for (int y = 0; y < h; ++y)
        push(0, y), push(w - 1, y);
    while (!stack.empty()) {
        const int i = stack.back();
        stack.pop_back();
        const int x = i % w, y = i / w;
        if (x > 0)
            push(x - 1, y);
        if (x + 1 < w)
            push(x + 1, y);
        if (y > 0)
            push(x, y - 1);
        if (y + 1 < h)
            push(x, y + 1);
    }
    for (auto &r : reached)
        r = !r;
    return reached;
}
// L'échiquier dans une capture d'écran entière : ses sept lignes intérieures, où le
// dégradé change de signe d'une case à l'autre (clair → foncé puis foncé → clair), forment
// un peigne régulier. On cherche, sur chaque axe, le pas et le départ qui le révèlent le
// mieux, en pénalisant les demi-pas pour ne pas prendre deux cases pour une.
QRect locateBoard(const QImage &image) {
    const int w = image.width(), h = image.height();
    if (std::min(w, h) < 80)
        return {};
    std::vector<int> gray(size_t(w) * size_t(h));
    for (int y = 0; y < h; ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < w; ++x)
            gray[size_t(y * w + x)] = qGray(line[x]);
    }
    // Pour une colonne : (somme des dégradés positifs) × (somme des négatifs), normalisé.
    const auto profile = [&](bool columns) {
        const int n = columns ? w : h, m = columns ? h : w;
        std::vector<double> out(size_t(n), 0);
        for (int i = 0; i + 1 < n; ++i) {
            double up = 0, down = 0;
            for (int j = 0; j < m; ++j) {
                const int a = columns ? gray[size_t(j * w + i)] : gray[size_t(i * w + j)];
                const int b = columns ? gray[size_t(j * w + i + 1)] : gray[size_t((i + 1) * w + j)];
                (b > a ? up : down) += std::abs(b - a);
            }
            out[size_t(i)] = std::sqrt(up * down) / m;
        }
        return out;
    };
    struct Comb {
        double score = 0, start = 0, step = 0;
    };
    const auto best = [](const std::vector<double> &f) {
        Comb found;
        const int n = int(f.size());
        const auto at = [&](double x) { return x >= 0 && x < n ? f[size_t(std::lround(x))] : 0.0; };
        for (double step = 10; step * 8 <= n; step += 0.25)
            for (double start = 0; start + 8 * step <= n; start += 1) {
                double score = 0;
                for (int k = 1; k < 8; ++k)
                    score += at(start + k * step - 1) - at(start + (k - .5) * step - 1);
                score -= at(start + 7.5 * step - 1);
                if (score > found.score)
                    found = {score, start, step};
            }
        return found;
    };
    const Comb x = best(profile(true)), y = best(profile(false));
    if (x.step <= 0 || y.step <= 0 || std::abs(x.step - y.step) > std::max(x.step, y.step) * 0.08)
        return {};
    return QRect(int(std::lround(x.start)), int(std::lround(y.start)), int(std::lround(8 * x.step)),
                 int(std::lround(8 * y.step)));
}

// Le nombre de cases voisines de teintes nettement différentes, coins de case seulement
// (les pièces les touchent rarement) : 112 pour un damier bien cadré.
int checkered(const QImage &image, const QRect &box) {
    std::array<int, 64> shade{};
    const double cell = box.width() / 8.0;
    for (int i = 0; i < 64; ++i) {
        const int x = box.left() + int((i % 8) * cell), y = box.top() + int((i / 8) * cell), d = std::max(1, int(cell * .08));
        int sum = 0;
        for (const QPoint p : {QPoint(x + d, y + d), QPoint(x + int(cell) - d, y + d), QPoint(x + d, y + int(cell) - d),
                               QPoint(x + int(cell) - d, y + int(cell) - d)})
            sum += qGray(image.pixel(std::min(p.x(), image.width() - 1), std::min(p.y(), image.height() - 1)));
        shade[size_t(i)] = sum / 4;
    }
    int count = 0;
    for (int i = 0; i < 64; ++i) {
        if (i % 8 < 7)
            count += std::abs(shade[size_t(i)] - shade[size_t(i + 1)]) > 12;
        if (i < 56)
            count += std::abs(shade[size_t(i)] - shade[size_t(i + 8)]) > 12;
    }
    return count;
}

QString readCropped(const QImage &source, QString *why);
} // namespace

QString readDiagram(const QImage &source, QString *why) {
    QString first;
    if (const auto fen = readCropped(source, &first); !fen.isEmpty())
        return fen;
    // Pas un diagramme recadré : on cherche l'échiquier dans l'image.
    if (!source.isNull()) {
        QImage image = source.convertToFormat(QImage::Format_RGB32);
        if (std::max(image.width(), image.height()) > 1200)
            image = image.scaled(1200, 1200, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        // Le bord d'un échiquier posé sur un fond intermédiaire ressemble à une ligne
        // intérieure : le peigne peut tomber une case à côté. On essaie aussi ses voisins.
        if (const QRect box = locateBoard(image); !box.isEmpty()) {
            const int cell = box.width() / 8;
            std::vector<std::pair<int, QRect>> candidates;
            for (const int dy : {0, -1, 1})
                for (const int dx : {0, -1, 1})
                    if (const QRect moved = box.translated(dx * cell, dy * cell); image.rect().contains(moved))
                        candidates.emplace_back(-checkered(image, moved), moved);
            // Le vrai damier alterne partout ; un cadre décalé contient une bande de fond unie.
            std::stable_sort(candidates.begin(), candidates.end(),
                             [](const auto &a, const auto &b) { return a.first < b.first; });
            for (const auto &[score, moved] : candidates)
                if (const auto fen = readCropped(image.copy(moved), nullptr); !fen.isEmpty())
                    return fen;
        }
    }
    if (why)
        *why = first;
    return {};
}

namespace {
QString readCropped(const QImage &source, QString *why) {
    const auto refuse = [&](const char *text) {
        if (why)
            *why = QObject::tr(text);
        return QString();
    };
    if (source.isNull())
        return refuse("Image illisible.");
    QImage image = source.convertToFormat(QImage::Format_RGB32);
    if (std::max(image.width(), image.height()) > 1200)
        image = image.scaled(1200, 1200, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    // Une marge unie autour de l'échiquier est retirée.
    // Une ligne de marge est presque toute de la couleur du coin : les coordonnées
    // écrites dans la marge n'y changent rien.
    const QRgb margin = image.pixel(0, 0);
    const auto uniformRow = [&](int y) {
        int off = 0;
        for (int x = 0; x < image.width(); ++x)
            off += distance(image.pixel(x, y), margin) > 30;
        return off * 4 < image.width();
    };
    const auto uniformColumn = [&](int x, int top, int bottom) {
        int off = 0;
        for (int y = top; y <= bottom; ++y)
            off += distance(image.pixel(x, y), margin) > 30;
        return off * 4 < bottom - top + 1;
    };
    int top = 0, bottom = image.height() - 1, left = 0, right = image.width() - 1;
    while (top < bottom && uniformRow(top))
        ++top;
    while (bottom > top && uniformRow(bottom))
        --bottom;
    while (left < right && uniformColumn(left, top, bottom))
        ++left;
    while (right > left && uniformColumn(right, top, bottom))
        --right;
    const int w = right - left + 1, h = bottom - top + 1;
    if (std::min(w, h) < 64)
        return refuse("L’échiquier est trop petit dans cette image.");
    if (std::abs(w - h) > std::max(w, h) / 8)
        return refuse("Recadrez l’image sur l’échiquier : il doit être carré.");
    const int side = std::min(w, h);
    const QImage board = image.copy(left + (w - side) / 2, top + (h - side) / 2, side, side);
    const double cell = side / 8.0;
    std::array<char, 64> squares{};
    std::array<float, 64> lightness{};
    for (int row = 0; row < 8; ++row)
        for (int col = 0; col < 8; ++col) {
            const int inset = int(cell * .06);
            const QRect box(int(col * cell) + inset, int(row * cell) + inset, int(cell) - 2 * inset,
                            int(cell) - 2 * inset);
            const QImage square = board.copy(box);
            // Le fond : la moyenne des quatre coins, que les pièces touchent rarement.
            int r = 0, g = 0, b = 0;
            for (const QPoint corner :
                 {QPoint(1, 1), QPoint(square.width() - 2, 1), QPoint(1, square.height() - 2),
                  QPoint(square.width() - 2, square.height() - 2)}) {
                const auto c = square.pixel(corner);
                r += qRed(c), g += qGreen(c), b += qBlue(c);
            }
            const QRgb background = qRgb(r / 4, g / 4, b / 4);
            const auto inside = silhouette(square, background);
            // Le camp : la majorité des pixels de la pièce, clairs ou foncés. Le contour
            // noir d'une pièce blanche n'en est qu'une petite part.
            int count = 0, light = 0;
            for (int y = 0; y < square.height(); ++y)
                for (int x = 0; x < square.width(); ++x)
                    if (inside[size_t(y * square.width() + x)])
                        ++count, light += qGray(square.pixel(x, y)) > 128;
            const int index = (7 - row) * 8 + col;
            if (count < square.width() * square.height() * 0.06) {
                squares[size_t(index)] = 0;
                continue;
            }
            float aspect = 1;
            const auto mask = normalize(inside, square.width(), square.height(), &aspect);
            float best = -1;
            char type = 0;
            for (const auto &t : templates()) {
                const float score = overlap(mask, t.mask) - 0.3f * std::abs(std::log(aspect / t.aspect));
                if (score > best)
                    best = score, type = t.type;
            }
            if (best < 0.45f)
                return refuse(
                    "Une case n’a pas pu être lue : essayez une image plus nette ou mieux recadrée.");
            squares[size_t(index)] = type;
            lightness[size_t(index)] = float(light) / float(count);
        }
    // Les deux camps : la part de pixels clairs se partage en deux groupes, au seuil qui
    // les sépare le mieux (méthode d'Otsu). Un contour épais assombrit une pièce blanche,
    // les reflets éclaircissent une noire, sans que les deux groupes se mêlent.
    std::vector<float> shades;
    for (int i = 0; i < 64; ++i)
        if (squares[size_t(i)])
            shades.push_back(lightness[size_t(i)]);
    std::sort(shades.begin(), shades.end());
    float threshold = 0.5f, separation = -1, total = 0;
    for (float v : shades)
        total += v;
    float below = 0;
    for (size_t i = 1; i < shades.size(); ++i) {
        below += shades[i - 1];
        const float n0 = float(i), n1 = float(shades.size() - i);
        const float m0 = below / n0, m1 = (total - below) / n1;
        if (const float score = n0 * n1 * (m1 - m0) * (m1 - m0); score > separation)
            separation = score, threshold = (shades[i] + shades[i - 1]) / 2;
    }
    for (int i = 0; i < 64; ++i)
        if (squares[size_t(i)] && lightness[size_t(i)] > threshold)
            squares[size_t(i)] = char(std::toupper(squares[size_t(i)]));
    // Les Noirs en bas : l'image est retournée.
    int whiteKing = -1, blackKing = -1;
    for (int i = 0; i < 64; ++i)
        whiteKing = squares[size_t(i)] == 'K' ? i : whiteKing,
        blackKing = squares[size_t(i)] == 'k' ? i : blackKing;
    if (whiteKing < 0 || blackKing < 0)
        return refuse("Il faut un roi de chaque camp sur l’image.");
    if (whiteKing / 8 > blackKing / 8 && whiteKing / 8 >= 4)
        std::reverse(squares.begin(), squares.end());
    QString placement;
    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            const char piece = squares[size_t(rank * 8 + file)];
            if (!piece) {
                ++empty;
                continue;
            }
            if ((piece == 'p' || piece == 'P') && (rank == 0 || rank == 7))
                return refuse("Un pion lu sur la première ou la dernière rangée : l’image est mal reconnue.");
            if (empty)
                placement += QString::number(empty), empty = 0;
            placement += QChar(piece);
        }
        if (empty)
            placement += QString::number(empty);
        if (rank)
            placement += '/';
    }
    // Les droits de roque : roi et tour à leur place d'origine.
    const auto at = [&](int square, char piece) { return squares[size_t(square)] == piece; };
    QString castling;
    if (at(4, 'K') && at(7, 'R'))
        castling += 'K';
    if (at(4, 'K') && at(0, 'R'))
        castling += 'Q';
    if (at(60, 'k') && at(63, 'r'))
        castling += 'k';
    if (at(60, 'k') && at(56, 'r'))
        castling += 'q';
    return placement + " w " + (castling.isEmpty() ? "-" : castling) + " - 0 1";
}
} // namespace
} // namespace t64
