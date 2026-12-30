// SPDX-License-Identifier: AGPL-3.0-or-later
#include "headless.h"
#include "database.h"
#include "desk.h"
#include "game.h"
#include "hardware.h"
#include "ui_translator.h"
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QTextStream>
#include <algorithm>
#include <fstream>

namespace t64 {
namespace {
const QHash<QString, QString> commands{{"importer", "import"}, {"import", "import"},   {"exporter", "export"},
                                       {"export", "export"},   {"analyser", "analyse"}, {"analyse", "analyse"},
                                       {"analyze", "analyse"}};

QString tr(const char *text) {
    return QCoreApplication::translate("Trait64", text);
}
QTextStream &out() {
    static QTextStream stream(stdout);
    return stream;
}

void importFiles(Database &db, const QStringList &files) {
    int added = 0;
    for (const auto &file : files) {
        int skipped = 0;
        const int here = db.importPgnFile(
            file, [](int) { return true; },
            {{"key", QFileInfo(file).absoluteFilePath()}, {"title", QFileInfo(file).completeBaseName()}}, &skipped);
        out() << file << " : " << counted(tr("%1 partie(s) ajoutée(s), %2 illisible(s).").arg(here).arg(skipped)) << Qt::endl;
        added += here;
    }
    if (files.size() > 1)
        out() << tr("Total : %1").arg(added) << Qt::endl;
}

// « { [%eval 0.35] } », le format que lisent Lichess, ChessBase et Trait64.
std::string evaluation(const QVariantMap &line) {
    if (line["scoreType"] == "mate")
        return "[%eval #" + std::to_string(line["mate"].toInt()) + "]";
    return "[%eval " + QString::number(line["cp"].toInt() / 100., 'f', 2).toStdString() + "]";
}

void analyse(const QString &input, QIODevice &output, const QString &engine, int milliseconds) {
    std::ifstream file(std::filesystem::path(input.toStdU16String()), std::ios::binary);
    if (!file)
        throw std::runtime_error("Impossible de lire : " + input.toStdString());
    EngineDesk desk(engine, workShare(), 256, 1);
    std::string text((std::istreambuf_iterator<char>(file)), {});
    int number = 0;
    for (auto &game : parsePgn(text)) {
        for (const int n : game.mainline()) {
            auto &node = game.nodes[size_t(n)];
            if (node.comment.find("[%eval") != std::string::npos)
                continue; // déjà évaluée : relancer la commande reprend où elle en était
            const auto lines = desk.search(QString::fromStdString(node.fen), 60, milliseconds);
            if (!lines.isEmpty())
                node.comment = evaluation(lines.first().toMap()) + (node.comment.empty() ? "" : " " + node.comment);
        }
        const auto pgn = QByteArray::fromStdString(game.pgn()) + "\n";
        if (output.write(pgn) != pgn.size())
            throw std::runtime_error(output.errorString().toStdString());
        out() << tr("Partie %1 analysée").arg(++number) << Qt::endl;
    }
}
} // namespace

bool isHeadless(const QStringList &arguments) {
    static const QStringList questions{"--help", "-h", "--version", "-v"};
    return arguments.size() > 1 && (commands.contains(arguments[1]) || questions.contains(arguments[1]));
}

int runHeadless(const QStringList &arguments, const QString &data) {
    UiTranslator translator;
    // Le même effort que dans la fenêtre.
    setWorkShare(std::clamp(QSettings().value("threads", recommendedThreads()).toInt(), 1, recommendedThreads(EngineShare::Full) + 1));
    translator.setLanguage(QSettings().value("language", "auto").toString());
    QCommandLineParser parser;
    parser.setApplicationDescription(
        tr("Trait64 sans fenêtre.") + "\n\n  trait64 import a.pgn b.pgn          " + tr("ajoute des parties à la bibliothèque") +
        "\n  trait64 export -o all.pgn           " + tr("écrit toute la bibliothèque") +
        "\n  trait64 analyse a.pgn -o out.pgn    " + tr("ajoute l’évaluation de chaque position"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOptions({{{"b", "base", "library"}, tr("Bibliothèque à utiliser au lieu de la vôtre."), "fichier.sqlite"},
                       {{"o", "sortie", "output"}, tr("Fichier à écrire."), "fichier.pgn"},
                       {{"m", "moteur", "engine"}, tr("Moteur UCI ; par défaut celui des Paramètres."), "programme"},
                       {{"t", "temps", "time"}, tr("Millisecondes par position."), "ms", "500"}});
    parser.addPositionalArgument("import | export | analyse", "importer, exporter, analyser");
    parser.process(arguments);
    const auto command = commands.value(parser.positionalArguments().value(0));
    const auto files = parser.positionalArguments().mid(1);
    try {
        const auto library = parser.isSet("base") ? parser.value("base") : QDir(data).filePath("library.sqlite");
        if (command == "import") {
            if (files.isEmpty())
                throw std::runtime_error("Indiquez au moins un fichier PGN.");
            Database db(library);
            importFiles(db, files);
            return 0;
        }
        const auto target = parser.value("sortie");
        if (target.isEmpty())
            throw std::runtime_error("Indiquez le fichier à écrire avec -o.");
        QSaveFile output(target); // un échec laisse l'ancien fichier intact
        if (!output.open(QIODevice::WriteOnly))
            throw std::runtime_error("Impossible d’écrire : " + output.errorString().toStdString());
        if (command == "export") {
            if (!QFileInfo::exists(library))
                throw std::runtime_error("Bibliothèque introuvable : " + library.toStdString());
            const Database db(library);
            db.validateOutputPath(target);
            db.exportPgn(output);
        } else {
            if (files.size() != 1)
                throw std::runtime_error("Indiquez un fichier PGN à analyser.");
            const auto engine = parser.isSet("moteur") ? parser.value("moteur") : QSettings().value("enginePath").toString();
            if (engine.isEmpty())
                throw std::runtime_error("Aucun moteur : choisissez-en un dans les Paramètres, ou donnez --moteur.");
            analyse(files.first(), output, engine, std::clamp(parser.value("temps").toInt(), 10, 600000));
        }
        if (!output.commit())
            throw std::runtime_error(output.errorString().toStdString());
        out() << tr("Écrit : %1").arg(target) << Qt::endl;
        return 0;
    } catch (const std::exception &e) {
        QTextStream(stderr) << "Trait64 : " << translator.display(QString::fromUtf8(e.what())) << Qt::endl;
        return 1;
    }
}
} // namespace t64
