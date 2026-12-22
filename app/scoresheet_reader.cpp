// SPDX-License-Identifier: AGPL-3.0-or-later
// La feuille de partie : le texte recopié (ou lu par Tesseract s'il est installé) devient une
// partie, chaque coup douteux restant à vérifier.
#include "controller.h"
#include "move_notation.h"
#include "scoresheet.h"
#include <QImageReader>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>

using namespace t64;

QVariantMap Controller::decodeSheet(const QString &text) const {
    const auto sheet = decodeScoresheet(sheetCells(text.toStdString()));
    QVariantList moves;
    Game game;
    int node = 0;
    for (const auto &move : sheet.moves) {
        node = game.play(node, move.uci);
        QVariantList others;
        for (const auto &[san, cost] : move.others)
            others << QVariantMap{{"san", QString::fromStdString(san)}, {"text", moveText(san)}};
        moves << QVariantMap{{"written", QString::fromStdString(move.written)},
                             {"san", QString::fromStdString(move.san)},
                             {"text", moveText(move.san)},
                             {"uci", QString::fromStdString(move.uci)},
                             {"fen", QString::fromStdString(game.nodes[size_t(node)].fen)},
                             {"doubtful", move.cost > .5},
                             {"guessed", move.cost > .05},
                             {"others", others}};
    }
    return {{"moves", moves}, {"unread", int(sheet.unread)}};
}

void Controller::openSheet(const QStringList &sans, const QVariantMap &tags) {
    try {
        Game game;
        int node = 0;
        for (const auto &san : sans)
            node = game.playSan(node, san.toStdString());
        for (auto it = tags.cbegin(); it != tags.cend(); ++it)
            if (const auto value = it.value().toString().simplified(); !value.isEmpty())
                game.tags[it.key().toStdString()] = value.toStdString();
        remember();
        replaceGame(std::move(game));
        dirty_ = true;
        refresh(true);
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}

bool Controller::canReadSheets() const {
    return !QStandardPaths::findExecutable("tesseract").isEmpty();
}

void Controller::readSheet(const QString &url) {
    const auto tool = QStandardPaths::findExecutable("tesseract"), path = checkedPath(url);
    if (tool.isEmpty() || path.isEmpty())
        return;
    // Redressée et assez grande : Tesseract lit mal sous trente pixels par ligne.
    QImageReader reader(path);
    reader.setAutoTransform(true);
    auto image = reader.read().convertToFormat(QImage::Format_Grayscale8);
    if (image.isNull()) {
        emit message(tr("Cette image ne se lit pas."), true);
        return;
    }
    if (image.width() < 1600)
        image = image.scaledToWidth(1600, Qt::SmoothTransformation);
    auto *process = new QProcess(this);
    auto *file = new QTemporaryFile(process);
    file->setFileTemplate(QDir::tempPath() + "/trait64-feuille-XXXXXX.png");
    if (!file->open() || !image.save(file, "PNG")) {
        process->deleteLater();
        emit message(tr("Cette image ne se lit pas."), true);
        return;
    }
    file->close();
    connect(process, &QProcess::finished, this, [this, process](int code) {
        process->deleteLater();
        const auto text = QString::fromUtf8(process->readAllStandardOutput()).trimmed();
        if (code || text.isEmpty())
            emit message(tr("Tesseract n’a rien pu lire : recopiez les coups, « ? » pour un signe illisible."), true);
        emit sheetRead(text);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            process->deleteLater();
            emit sheetRead({});
        }
    });
    process->start(tool, {file->fileName(), "stdout", "--psm", "6"});
}
