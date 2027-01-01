// SPDX-License-Identifier: AGPL-3.0-or-later
// L'inférence de Maia-3, écrite à la main : un encodeur de 64 jetons (les cases), dont
// l'attention est biaisée par la géométrie du plateau. Voir « Chessformer » (ICLR 2026) et
// github.com/CSSLab/maia3. Le fichier de poids vient de tools/convert_maia3.py.
#include "maia.h"
#include "game.h"
#include <QFile>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <cmath>
#include <qfloat16.h>
#include <stdexcept>

// Le même code en AVX2 quand le processeur le permet : trois fois plus vite.
// ThreadSanitizer ne supporte pas un choix fait avant main().
#if defined(__x86_64__) && defined(__linux__) && defined(__GNUC__) && !defined(__clang__) && !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_THREAD__)
#define T64_FAST __attribute__((target_clones("arch=haswell", "default")))
#else
#define T64_FAST
#endif

// Le compilateur de Microsoft ne sait pas produire deux versions d'une fonction : celle-ci est
// écrite avec les instructions AVX2, et l'on demande au processeur s'il les a.
#if defined(_MSC_VER) && defined(_M_X64)
#include <immintrin.h>
#include <intrin.h>
#define T64_AVX2 1
#endif

// Dans une bibliothèque statique, Qt ne charge pas les ressources de lui-même ; et la macro
// n'est permise que hors de tout espace de noms.
static void loadNetworkFile() { Q_INIT_RESOURCE(maia); }

namespace {
using Values = std::vector<float>;
constexpr int squares = 64, planes = 12, moveCount = squares * squares + 256;

#ifdef T64_AVX2
bool hasAvx2() {
    int info[4];
    __cpuid(info, 0);
    if (info[0] < 7)
        return false;
    __cpuid(info, 1);
    // FMA, OSXSAVE et AVX ; puis Windows doit sauver les registres de 256 bits.
    constexpr int needed = 1 << 12 | 1 << 27 | 1 << 28;
    if ((info[2] & needed) != needed || (_xgetbv(0) & 6) != 6)
        return false;
    __cpuidex(info, 7, 0);
    return info[1] & (1 << 5);
}

void multiplyAvx2(const float *in, int rows, int from, const float *weights, int to, float *out) {
    for (int r = 0; r < rows; ++r, in += from, out += to)
        for (int k = 0; k < from; k += 4) {
            const int used = std::min(4, from - k);
            __m256 x[4];
            for (int j = 0; j < used; ++j)
                x[j] = _mm256_set1_ps(in[k + j]);
            const float *w = weights + size_t(k) * size_t(to);
            int i = 0;
            for (; i + 8 <= to; i += 8) {
                __m256 sum = _mm256_loadu_ps(out + i);
                for (int j = 0; j < used; ++j)
                    sum = _mm256_fmadd_ps(x[j], _mm256_loadu_ps(w + size_t(j) * size_t(to) + i), sum);
                _mm256_storeu_ps(out + i, sum);
            }
            for (; i < to; ++i)
                for (int j = 0; j < used; ++j)
                    out[i] += in[k + j] * w[size_t(j) * size_t(to) + size_t(i)];
        }
    _mm256_zeroupper();
}
#endif

// sortie += entrée × poids. Un poids par ligne d'entrée, pour que la boucle interne se vectorise.
T64_FAST void multiply(const float *in, int rows, int from, const float *weights, int to, float *out) {
#ifdef T64_AVX2
    static const bool fast = hasAvx2();
    if (fast)
        return multiplyAvx2(in, rows, from, weights, to, out);
#endif
    for (int r = 0; r < rows; ++r, in += from, out += to) {
        int k = 0;
        for (; k + 4 <= from; k += 4) {
            const float a = in[k], b = in[k + 1], c = in[k + 2], d = in[k + 3];
            const float *w = weights + size_t(k) * size_t(to), *x = w + to, *y = x + to, *z = y + to;
            for (int i = 0; i < to; ++i)
                out[i] += a * w[i] + b * x[i] + c * y[i] + d * z[i];
        }
        for (; k < from; ++k)
            for (int i = 0; i < to; ++i)
                out[i] += in[k] * weights[size_t(k) * size_t(to) + size_t(i)];
    }
}

struct Linear {
    int from = 0, to = 0;
    Values weights, bias;
    Values operator()(const Values &in) const {
        const int rows = int(in.size()) / from;
        Values out(size_t(rows) * size_t(to));
        if (!bias.empty())
            for (int r = 0; r < rows; ++r)
                std::ranges::copy(bias, out.begin() + r * to);
        multiply(in.data(), rows, from, weights.data(), to, out.data());
        return out;
    }
};

struct LayerNorm {
    Values weights, bias;
    void operator()(Values &x) const {
        const size_t width = weights.size();
        for (size_t at = 0; at < x.size(); at += width) {
            float mean = 0, spread = 0;
            for (size_t i = 0; i < width; ++i)
                mean += x[at + i];
            mean /= float(width);
            for (size_t i = 0; i < width; ++i)
                spread += (x[at + i] - mean) * (x[at + i] - mean);
            const float scale = 1 / std::sqrt(spread / float(width) + 1e-5f);
            for (size_t i = 0; i < width; ++i)
                x[at + i] = (x[at + i] - mean) * scale * weights[i] + bias[i];
        }
    }
};

void scaleNorm(Values &x, const Values &weights) {
    const size_t width = weights.size();
    for (size_t at = 0; at < x.size(); at += width) {
        float sum = 0;
        for (size_t i = 0; i < width; ++i)
            sum += x[at + i] * x[at + i];
        const float scale = 1 / std::sqrt(sum / float(width) + 1.1920929e-7f);
        for (size_t i = 0; i < width; ++i)
            x[at + i] *= scale * weights[i];
    }
}

void gelu(Values &x) {
    for (auto &v : x)
        v *= .5f * (1 + std::erf(v * .70710678f));
}

void add(Values &to, const Values &other) {
    for (size_t i = 0; i < to.size(); ++i)
        to[i] += other[i];
}

Values average(const Values &x, int width) {
    Values mean(size_t(width), 0.f);
    for (size_t i = 0; i < x.size(); ++i)
        mean[i % size_t(width)] += x[i] / squares;
    return mean;
}

struct Block {
    Linear project, out, narrow, spread, widen, shrink;
    LayerNorm narrowNorm, spreadNorm;
    Values attentionNorm, feedNorm;
};
} // namespace

namespace t64 {
struct Maia::Network {
    int width = 0, heads = 0, geometry = 0, eloSize = 0;
    Values pieces, elos, bias, eloLow, eloHigh;
    Linear pairs; // géométrie → 64 × 64 cases
    std::vector<Block> blocks;
    LayerNorm norm, last;
    Linear from, to, promotion, valueHidden, value;

    Network();
    void attend(const Block &block, Values &x) const;
    std::pair<Values, std::array<double, 3>> run(const chess::Board &board, int elo, int opponentElo) const;
};

Maia::Network::Network() {
    QFile file(":/assets/maia/maia3-5m.bin");
    if (!file.open(QIODevice::ReadOnly) || file.read(8) != "T64MAIA3")
        throw std::runtime_error("Réseau Maia-3 absent.");
    std::array<quint32, 6> sizes{};
    if (file.read(reinterpret_cast<char *>(sizes.data()), sizeof sizes) != qint64(sizeof sizes))
        throw std::runtime_error("Réseau Maia-3 abîmé.");
    for (auto &size : sizes)
        size = qFromLittleEndian(size);
    width = int(sizes[0]);
    heads = int(sizes[1]);
    geometry = int(sizes[3]);
    eloSize = int(sizes[4]);
    const int middle = int(sizes[5]);
    const auto read = [&](int count) {
        std::vector<qfloat16> half(static_cast<size_t>(count));
        const auto bytes = qint64(half.size() * sizeof(qfloat16));
        if (file.read(reinterpret_cast<char *>(half.data()), bytes) != bytes)
            throw std::runtime_error("Réseau Maia-3 abîmé.");
        Values values(half.size());
        qFloatFromFloat16(values.data(), half.data(), count);
        return values;
    };
    const auto linear = [&](int in, int out, bool biased = true) {
        Linear layer{in, out, read(in * out), {}};
        if (biased)
            layer.bias = read(out);
        return layer;
    };
    const auto layerNorm = [&](int size) {
        LayerNorm layer;
        layer.weights = read(size);
        layer.bias = read(size);
        return layer;
    };
    pieces = read(planes * width);
    elos = read(2 * eloSize * width);
    bias = read(width);
    eloLow = read(eloSize);
    eloHigh = read(eloSize);
    // Rangé cases × géométrie ; on en veut la transposée.
    const auto shared = read(squares * squares * geometry);
    pairs = {geometry, squares * squares, Values(shared.size()), {}};
    for (int pair = 0; pair < squares * squares; ++pair)
        for (int g = 0; g < geometry; ++g)
            pairs.weights[size_t(g * squares * squares + pair)] = shared[size_t(pair * geometry + g)];
    blocks.resize(sizes[2]);
    for (auto &block : blocks) {
        block.project = linear(width, 3 * width, false);
        block.out = linear(width, width, false);
        block.narrow = linear(width, middle);
        block.narrowNorm = layerNorm(middle);
        block.spread = linear(middle, heads * geometry);
        block.spreadNorm = layerNorm(heads * geometry);
        block.attentionNorm = read(width);
        block.widen = linear(width, 2 * width);
        block.shrink = linear(2 * width, width);
        block.feedNorm = read(width);
    }
    norm = layerNorm(width);
    from = linear(width, width, false);
    to = linear(width, width, false);
    promotion = linear(width, 4, false);
    last = layerNorm(width);
    valueHidden = linear(width, width);
    value = linear(width, 3);
}

void Maia::Network::attend(const Block &block, Values &x) const {
    // Ce que la position change à la géométrie : un biais par tête et par paire de cases.
    auto gate = block.narrow(average(x, width));
    gelu(gate);
    block.narrowNorm(gate);
    gate = block.spread(gate);
    gelu(gate);
    block.spreadNorm(gate);
    const auto geometric = pairs(gate);

    const auto projected = block.project(x);
    const int size = width / heads;
    const float scale = 1 / std::sqrt(float(size));
    Values mixed(x.size()), keys(size_t(size * squares)), values(keys.size());
    std::array<float, squares> weights{};
    for (int head = 0; head < heads; ++head) {
        // Clés transposées : le produit avec une requête se vectorise sur les 64 cases.
        for (int square = 0; square < squares; ++square) {
            const float *row = projected.data() + square * 3 * width + head * size;
            for (int i = 0; i < size; ++i) {
                keys[size_t(i * squares + square)] = row[width + i] * scale;
                values[size_t(square * size + i)] = row[2 * width + i];
            }
        }
        for (int square = 0; square < squares; ++square) {
            const float *near = geometric.data() + (head * squares + square) * squares;
            std::copy_n(near, squares, weights.begin());
            multiply(projected.data() + square * 3 * width + head * size, 1, size, keys.data(), squares, weights.data());
            const float top = std::ranges::max(weights);
            float sum = 0;
            for (auto &w : weights)
                sum += w = std::exp(w - top);
            for (auto &w : weights)
                w /= sum;
            multiply(weights.data(), 1, squares, values.data(), size, mixed.data() + square * width + head * size);
        }
    }
    add(x, block.out(mixed));
    scaleNorm(x, block.attentionNorm);
}

std::pair<Values, std::array<double, 3>> Maia::Network::run(const chess::Board &board, int elo, int opponentElo) const {
    // Le réseau voit toujours la position du côté des Blancs : on retourne l'échiquier des Noirs.
    const bool black = board.sideToMove() == chess::Color::BLACK;
    const auto rating = [&](int level) {
        const float high = float(std::clamp(level, 0, 5000)) / 5000;
        Values mix(static_cast<size_t>(eloSize));
        for (size_t i = 0; i < mix.size(); ++i)
            mix[i] = high * eloLow[i] + (1 - high) * eloHigh[i];
        return mix;
    };
    auto ratings = rating(elo);
    const auto other = rating(opponentElo);
    ratings.insert(ratings.end(), other.begin(), other.end());
    auto common = bias;
    multiply(ratings.data(), 1, 2 * eloSize, elos.data(), width, common.data());
    Values x;
    x.reserve(size_t(squares * width));
    for (int square = 0; square < squares; ++square) {
        auto token = common;
        const auto piece = board.at(chess::Square(black ? square ^ 56 : square));
        if (piece != chess::Piece::NONE) {
            const int plane = int(piece.type()) + (piece.color() == board.sideToMove() ? 0 : 6);
            for (int i = 0; i < width; ++i)
                token[size_t(i)] += pieces[size_t(plane * width + i)];
        }
        x.insert(x.end(), token.begin(), token.end());
    }
    for (const auto &block : blocks) {
        attend(block, x);
        auto inner = block.widen(x);
        gelu(inner);
        add(x, block.shrink(inner));
        scaleNorm(x, block.feedNorm);
    }
    norm(x);

    const float root = std::sqrt(float(width));
    const auto starts = from(x), ends = to(x);
    Values logits(static_cast<size_t>(moveCount));
    for (int a = 0; a < squares; ++a)
        for (int b = 0; b < squares; ++b) {
            float sum = 0;
            for (int i = 0; i < width; ++i)
                sum += starts[size_t(a * width + i)] * ends[size_t(b * width + i)];
            logits[size_t(a * squares + b)] = sum / root;
        }
    const auto pieceBias = promotion(Values(ends.begin() + 56 * width, ends.end()));
    for (int a = 0; a < 8; ++a)
        for (int b = 0; b < 8; ++b)
            for (int kind = 0; kind < 4; ++kind)
                logits[size_t(squares * squares + a * 32 + b * 4 + kind)] =
                    logits[size_t((48 + a) * squares + 56 + b)] + pieceBias[size_t(b * 4 + kind)] * root;

    auto mean = average(x, width);
    last(mean);
    mean = valueHidden(mean);
    for (auto &v : mean)
        v = std::max(v, 0.f);
    const auto outcome = value(mean);
    const double top = std::ranges::max(outcome);
    std::array<double, 3> odds{};
    double sum = 0;
    for (size_t i = 0; i < 3; ++i)
        sum += odds[i] = std::exp(outcome[i] - top);
    for (auto &odd : odds)
        odd /= sum;
    return {std::move(logits), odds};
}

double Maia::View::share(const QString &uci) const {
    const auto found = std::ranges::find(moves, uci, &Move::uci);
    return found == moves.end() ? 0 : found->share;
}

QString Maia::View::pick(double luck) const {
    // Les coups à moins d'un pour cent sont des accidents de souris : un adversaire n'en fait pas.
    double total = 0;
    for (const auto &move : moves)
        total += move.share >= .01 ? move.share : 0;
    for (const auto &move : moves)
        if (move.share >= .01 && (luck -= move.share / total) < 0)
            return move.uci;
    return moves.empty() ? QString() : moves.front().uci;
}

Maia::Maia() {
    loadNetworkFile();
    network_ = std::make_shared<Network>();
}

Maia &Maia::instance() {
    static Maia only;
    return only;
}

Maia::View Maia::look(const QString &fen, int elo, int opponentElo) {
    elo = std::clamp(elo, lowest, highest);
    opponentElo = std::clamp(opponentElo, lowest, highest);
    const auto key = fen.section(' ', 0, 3) + ' ' + QString::number(elo) + ' ' + QString::number(opponentElo);
    {
        QMutexLocker lock(&mutex_);
        if (const auto found = known_.constFind(key); found != known_.cend())
            return *found;
    }
    const auto board = checkedBoard(fen.toStdString());
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    const auto [logits, odds] = network_->run(board, elo, opponentElo);
    View view;
    view.loss = odds[0];
    view.draw = odds[1];
    view.win = odds[2];
    const int flip = board.sideToMove() == chess::Color::BLACK ? 56 : 0;
    double top = -1e30, sum = 0;
    for (const auto move : legal) {
        const auto uci = chess::uci::moveToUci(move);
        const int a = (uci[0] - 'a' + (uci[1] - '1') * 8) ^ flip, b = (uci[2] - 'a' + (uci[3] - '1') * 8) ^ flip;
        const int index = uci.size() == 5 ? squares * squares + (a % 8) * 32 + (b % 8) * 4 + int(std::string_view("qrbn").find(uci[4]))
                                          : a * squares + b;
        view.moves.push_back({QString::fromStdString(uci), logits[size_t(index)]});
        top = std::max(top, view.moves.back().share);
    }
    for (auto &move : view.moves)
        sum += move.share = std::exp(move.share - top);
    for (auto &move : view.moves)
        move.share /= sum;
    std::ranges::stable_sort(view.moves, std::greater{}, &Move::share);
    QMutexLocker lock(&mutex_);
    if (known_.size() >= 2000)
        known_.clear();
    known_.insert(key, view);
    return view;
}
} // namespace t64
