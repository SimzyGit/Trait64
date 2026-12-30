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
        // Les dessins que les livres impriment ; les jeux de fantaisie prêteraient leurs
        // formes à de mauvaises pièces.
        for (const char *set : {"cburnett", "merida", "spatial", "pixel"})
            for (const char *code :
                 {"wP", "wN", "wB", "wR", "wQ", "wK", "bP", "bN", "bB", "bR", "bQ", "bK"}) {
                QImageReader reader(QString(":/assets/pieces/") + set + "/" + code + ".svg");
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
    // Un liseré de la case voisine, quand le cadre est à un ou deux pixels près : une ligne
    // presque pleine au bord n'est pas une pièce.
    const auto trim = [&](int across, int along, auto index) {
        for (const int from : {0, across - 1})
            for (int k = 0; k <= across / 12; ++k) {
                const int line = from ? from - k : k;
                int full = 0;
                for (int i = 0; i < along; ++i)
                    full += reached[index(line, i)];
                if (full * 10 < along * 7)
                    break;
                for (int i = 0; i < along; ++i)
                    reached[index(line, i)] = 0;
            }
    };
    trim(h, w, [&](int y, int x) { return size_t(y * w + x); });
    trim(w, h, [&](int x, int y) { return size_t(y * w + x); });
    // Ni les poussières : quelques pixels du cadre suffiraient à élargir la boîte de la pièce.
    std::vector<char> seen(reached.size(), 0);
    std::vector<int> spot;
    for (int start = 0; start < w * h; ++start) {
        if (!reached[size_t(start)] || seen[size_t(start)])
            continue;
        spot.assign(1, start);
        seen[size_t(start)] = 1;
        for (size_t k = 0; k < spot.size(); ++k) {
            const int x = spot[k] % w, y = spot[k] / w;
            for (const auto &[nx, ny] : {std::pair{x - 1, y}, {x + 1, y}, {x, y - 1}, {x, y + 1}})
                if (nx >= 0 && ny >= 0 && nx < w && ny < h && reached[size_t(ny * w + nx)] && !seen[size_t(ny * w + nx)])
                    seen[size_t(ny * w + nx)] = 1, spot.push_back(ny * w + nx);
        }
        if (int(spot.size()) * 200 < w * h)
            for (const int i : spot)
                reached[size_t(i)] = 0;
    }
    return reached;
}
// Une case noire imprimée en hachures : ses traits fins arrêteraient le remplissage du fond.
// On la remplace par sa teinte moyenne, écartée du blanc pour qu'une pièce blanche s'y voie.
//
// Combien de ses quatre coins sont hachurés, et leur teinte moyenne.
std::pair<int, int> hatching(const QImage &cell) {
    const int w = cell.width(), h = cell.height(), patch = std::max(4, w / 5);
    int hatched = 0, tone = 0;
    for (const QPoint corner : {QPoint(0, 0), QPoint(w - patch, 0), QPoint(0, h - patch), QPoint(w - patch, h - patch)}) {
        int sum = 0, squares = 0;
        for (int y = 0; y < patch; ++y)
            for (int x = 0; x < patch; ++x) {
                const int gray = qGray(cell.pixel(corner.x() + x, corner.y() + y));
                sum += gray, squares += gray * gray;
            }
        const int count = patch * patch, mean = sum / count;
        if (mean > 70 && mean < 245 && squares / count - mean * mean > 25 * 25)
            ++hatched, tone += mean;
    }
    return {hatched, hatched ? tone / hatched : 0};
}
QImage withoutHatching(const QImage &cell, int tone) {
    const int w = cell.width(), h = cell.height();
    // Moyenne glissante par sommes cumulées : le même temps quelle que soit sa largeur.
    std::vector<int> total(size_t((w + 1) * (h + 1)), 0);
    const auto at = [&](int x, int y) -> int & { return total[size_t(y * (w + 1) + x)]; };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            at(x + 1, y + 1) = qGray(cell.pixel(x, y)) + at(x, y + 1) + at(x + 1, y) - at(x, y);
    QImage out(w, h, QImage::Format_RGB32);
    const int reach = std::max(2, w / 14);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int x0 = std::max(0, x - reach), x1 = std::min(w, x + reach + 1);
            const int y0 = std::max(0, y - reach), y1 = std::min(h, y + reach + 1);
            const int mean = (at(x1, y1) - at(x0, y1) - at(x1, y0) + at(x0, y0)) / ((x1 - x0) * (y1 - y0));
            const int gray = std::clamp(160 + (mean - tone) * 2, 0, 255);
            out.setPixel(x, y, qRgb(gray, gray, gray));
        }
    return out;
}
// La silhouette tirée d'une case hachurée : entre le contour noir et l'intérieur blanc, la
// moyenne repasse par la teinte du fond. On referme cet anneau, puis les trous.
void closeGaps(std::vector<char> &inside, int w, int h) {
    const int reach = std::max(1, w / 26);
    for (const char value : {char(1), char(0)}) {
        const auto before = inside;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                bool touched = false;
                for (int dy = -reach; dy <= reach && !touched; ++dy)
                    for (int dx = -reach; dx <= reach && !touched; ++dx) {
                        const int nx = x + dx, ny = y + dy;
                        touched = nx >= 0 && ny >= 0 && nx < w && ny < h && before[size_t(ny * w + nx)] == value;
                    }
                if (touched)
                    inside[size_t(y * w + x)] = value;
            }
    }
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

QString readDiagramAt(const QImage &source, QPoint at, QRect *box) {
    const QImage page = source.convertToFormat(QImage::Format_RGB32);
    if (!page.rect().contains(at))
        return {};
    // Des fenêtres de plus en plus larges autour du point. Réduites, elles se cherchent vite et
    // les hachures d'une case noire deviennent un gris uni ; le cadrage dont les cases
    // alternent le mieux est le bon.
    std::vector<std::pair<int, QRect>> candidates;
    for (const double share : {.3, .42, .58, .8, 1.}) {
        const int side = int(std::min(page.width(), page.height()) * share);
        QRect window(at.x() - side / 2, at.y() - side / 2, side, side);
        window.moveLeft(std::clamp(window.left(), 0, page.width() - side));
        window.moveTop(std::clamp(window.top(), 0, page.height() - side));
        const QImage small = page.copy(window).scaled(320, 320, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const QRect found = locateBoard(small);
        if (found.isEmpty())
            continue;
        const int cell = found.width() / 8;
        const double scale = side / 320.0;
        int best = 0;
        for (const int dy : {0, -1, 1})
            for (const int dx : {0, -1, 1}) {
                const QRect moved = found.translated(dx * cell, dy * cell);
                if (!small.rect().contains(moved))
                    continue;
                const QRect full(window.left() + qRound(moved.x() * scale), window.top() + qRound(moved.y() * scale),
                                 qRound(moved.width() * scale), qRound(moved.height() * scale));
                if (const int score = checkered(small, moved); score >= 84 && full.contains(at)) {
                    candidates.emplace_back(-score, full);
                    best = std::max(best, score);
                }
            }
        // Presque parfait : une fenêtre plus large n'apporterait que les diagrammes voisins.
        if (best >= 110)
            break;
    }
    std::stable_sort(candidates.begin(), candidates.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    if (candidates.size() > 6)
        candidates.resize(6);
    for (const auto &[score, frame] : candidates)
        if (const auto fen = readCropped(page.copy(frame), nullptr); !fen.isEmpty()) {
            if (box)
                *box = frame;
            return fen;
        }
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
    std::array<float, 64> royalty{}; // ce que la case ressemble à un roi plutôt qu'à autre chose
    const auto cellAt = [&](int row, int col) {
        const int inset = int(cell * .06);
        return board.copy(int(col * cell) + inset, int(row * cell) + inset, int(cell) - 2 * inset, int(cell) - 2 * inset);
    };
    // Hachuré, un diagramme l'est sur toutes ses cases noires, et seulement là.
    std::array<int, 2> plain{}, tones{};
    for (int i = 0; i < 64; ++i)
        if (const auto [corners, tone] = hatching(cellAt(i / 8, i % 8)); corners == 4)
            ++plain[size_t((i / 8 + i % 8) % 2)], tones[size_t((i / 8 + i % 8) % 2)] += tone;
    const size_t dark = plain[1] > plain[0] ? 1 : 0;
    const bool hatched = plain[dark] >= 8 && plain[1 - dark] <= plain[dark] / 4;
    for (int row = 0; row < 8; ++row)
        for (int col = 0; col < 8; ++col) {
            QImage square = cellAt(row, col);
            const bool softened = hatched && size_t((row + col) % 2) == dark;
            if (softened)
                square = withoutHatching(square, tones[dark] / plain[dark]);
            // Le fond : la teinte médiane des coins et des bords, que peu de pièces touchent. Une
            // moyenne se laissait fausser par le socle d'un cavalier posé dans un coin.
            const int right1 = square.width() - 2, bottom1 = square.height() - 2;
            std::array<QRgb, 7> edge{square.pixel(1, 1),       square.pixel(right1, 1),       square.pixel(1, bottom1),
                                     square.pixel(right1, bottom1), square.pixel(square.width() / 2, 1),
                                     square.pixel(1, square.height() / 2), square.pixel(right1, square.height() / 2)};
            std::nth_element(edge.begin(), edge.begin() + 3, edge.end(), [](QRgb x, QRgb y) { return qGray(x) < qGray(y); });
            const QRgb background = edge[3];
            auto inside = silhouette(square, background);
            if (softened)
                closeGaps(inside, square.width(), square.height());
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
            float best = -1, king = -1;
            char type = 0;
            for (const auto &t : templates()) {
                const float score = overlap(mask, t.mask) - 0.3f * std::abs(std::log(aspect / t.aspect));
                if (t.type == 'k')
                    king = std::max(king, score);
                else if (score > best)
                    best = score, type = t.type;
            }
            royalty[size_t(index)] = king - best;
            if (std::max(best, king) < 0.45f)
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
    for (const bool white : {true, false}) {
        const auto count = [&](char piece) {
            return std::count_if(squares.begin(), squares.end(), [&](char c) {
                return c && (std::isupper(static_cast<unsigned char>(c)) != 0) == white && (!piece || std::tolower(c) == piece);
            });
        };
        if (count(0) > 16 || count('p') > 8)
            return refuse("Trop de pièces d’un même camp : l’image est mal reconnue.");
    }
    // Un roi par camp, jamais deux : la pièce qui lui ressemble le plus.
    for (const bool white : {true, false}) {
        int king = -1;
        for (int i = 0; i < 64; ++i)
            if (const char piece = squares[size_t(i)];
                piece && (std::isupper(static_cast<unsigned char>(piece)) != 0) == white && royalty[size_t(i)] > -0.15f &&
                (king < 0 || royalty[size_t(i)] > royalty[size_t(king)]))
                king = i;
        if (king >= 0)
            squares[size_t(king)] = white ? 'K' : 'k';
    }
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
