// SPDX-License-Identifier: AGPL-3.0-or-later
// Des bases abîmées au hasard : un disque fatigué, un téléchargement coupé, un fichier trafiqué.
// Elles peuvent rendre des parties fausses ou une erreur, jamais arrêter le programme ni le bloquer.
#include "chessbase.h"
#include "scid.h"
#include "game.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <algorithm>
#include <cstdio>
#include <random>

namespace {
int kept = 0, refused = 0;

QByteArray damage(QByteArray bytes, std::mt19937 &chance) {
    if (bytes.isEmpty())
        return bytes;
    const auto pick = [&](qsizetype below) { return qsizetype(chance() % std::uint32_t(std::max<qsizetype>(1, below))); };
    switch (chance() % 5) {
    case 0: // coupé
        return bytes.left(pick(bytes.size()));
    case 1: { // un morceau recopié ailleurs
        const auto from = pick(bytes.size()), to = pick(bytes.size());
        const auto length = std::min(pick(64), bytes.size() - std::max(from, to));
        return bytes.replace(to, length, bytes.mid(from, length));
    }
    case 2: // un nombre énorme là où l'on attend une taille ou une adresse
        for (auto at = pick(bytes.size()), end = std::min(at + 4, bytes.size()); at < end; ++at)
            bytes[at] = char(0xff);
        return bytes;
    default:
        for (int i = int(chance() % 12) + 1; i > 0; --i)
            bytes[pick(bytes.size())] = char(chance());
        return bytes;
    }
}
QByteArray read(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        throw std::runtime_error("Fixture " + path.toStdString());
    return file.readAll();
}
template <class Read> void attempt(const Read &reading) {
    QElapsedTimer time;
    time.start();
    try {
        reading();
        ++kept;
    } catch (const std::exception &) {
        ++refused;
    }
    if (time.elapsed() > 10000)
        throw std::logic_error("Un fichier abîmé bloque la lecture");
}
} // namespace

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    // Toujours les mêmes dégâts, sauf si l'on en demande d'autres : « damaged_tests 42 2000 ».
    const auto seed = argc > 1 ? std::strtoul(argv[1], nullptr, 10) : 64;
    const int rounds = argc > 2 ? std::atoi(argv[2]) : 150;
    std::mt19937 chance{std::uint32_t(seed)};
    const QDir data(T64_TEST_DATA);
    try {
        struct Base {
            const char *folder, *index;
        };
        for (const auto &[folder, index] : {Base{"chessbase", "essai.cbh"}, Base{"chessbase", "essai2.2cbh"},
                                            Base{"scid", "essai.si4"}, Base{"scid", "essai.si5"}}) {
            const QDir source(data.filePath(folder));
            const auto stem = QFileInfo(index).completeBaseName();
            const auto files = source.entryList({stem + ".*"}, QDir::Files);
            QTemporaryDir work;
            for (const auto &name : files)
                QFile::copy(source.filePath(name), work.filePath(name));
            for (int i = 0; i < rounds; ++i) {
                const auto name = files[qsizetype(chance() % std::uint32_t(files.size()))];
                const auto whole = read(source.filePath(name));
                const auto write = [&](const QByteArray &bytes) {
                    QFile::remove(work.filePath(name));
                    QFile file(work.filePath(name));
                    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
                        throw std::logic_error("Écriture");
                };
                write(damage(whole, chance));
                attempt([&] {
                    QBuffer sink;
                    sink.open(QIODevice::WriteOnly);
                    if (QByteArray(folder) == "scid")
                        t64::scid::exportPgn(work.filePath(index), sink);
                    else
                        t64::chessbase::exportPgn(work.filePath(index), sink);
                    t64::parsePgn(sink.data().toStdString(), 1000); // ce qu'on en tire se relit
                });
                write(whole);
            }
        }
        const auto pgn = read(data.filePath("scid/essai.pgn")) + read(data.filePath("chessbase/essai.pgn"));
        for (int i = 0; i < rounds * 4; ++i)
            attempt([&, bytes = damage(pgn, chance).toStdString()] {
                for (const auto &game : t64::parsePgn(bytes, 1000))
                    game.pgn();
            });
    } catch (const std::exception &e) {
        std::fprintf(stderr, "%s (graine %lu)\n", e.what(), seed);
        return 1;
    }
    std::printf("%d fichiers abîmés lus, %d refusés\n", kept, refused);
    return 0;
}
