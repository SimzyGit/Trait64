// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce que le lecteur de livres trouve arrive sur l'échiquier.
#include "controller.h"
#include "require.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
using t64::require;

void Controller::setupReader() {
    setupCapture();
#ifdef Q_OS_ANDROID
    // Le téléphone ne laisse pas lire un dossier au hasard : les livres vivent chez nous.
    QDir().mkpath(dataPath_ + "/books/reader");
    settings_.setValue("bookFolder", dataPath_ + "/books/reader");
#endif
    reader_ = std::make_unique<t64::BookReader>(dataPath_);
    connect(reader_.get(), &t64::BookReader::message, this, [this](const QString &text, bool error) { emit message(tr(text.toUtf8().constData()), error); });
    connect(reader_.get(), &t64::BookReader::moveFound, this,
            [this](const t64::PrintedMove &found) { showPrinted(found.game, found.node); });
    connect(reader_.get(), &t64::BookReader::diagramFound, this, [this](const QString &fen, const t64::PrintedMove &solution) {
        try {
            // La solution attend dans la notation ; l'échiquier reste sur le diagramme.
            showPrinted(solution.node >= 0 ? solution.game : t64::Game(fen.toStdString()), 0);
        } catch (const std::exception &) {
            emit message(tr("Ce diagramme n’a pas pu être lu : la position est impossible."), true);
        }
    });
}
void Controller::readBook(const QString &url) {
    auto path = checkedPath(url);
    if (path.isEmpty())
        return;
#ifdef Q_OS_ANDROID
    // L'accès au document choisi se perd avec la séance : le livre est recopié chez nous.
    if (path.startsWith("content:")) {
        const auto folder = dataPath_ + "/books/reader";
        QDir().mkpath(folder);
        const auto name = QUrl::fromPercentEncoding(path.toUtf8()).section('/', -1).section(':', -1);
        const auto copy = folder + '/' + (name.isEmpty() ? QStringLiteral("livre") : name);
        QFile::remove(copy);
        if (!QFile::copy(path, copy)) {
            emit message(tr("Livre introuvable ou illisible."), true);
            return;
        }
        path = copy;
    }
#endif
    reader_->open(QFileInfo(path).absoluteFilePath());
}
// Les coups d'un même livre se suivent dans un seul onglet, tant qu'on n'y a rien changé.
void Controller::showPrinted(const t64::Game &game, int node) {
    if (trainingActive())
        finishTraining();
    try {
        const bool ours = gameId_ == 0 && !dirty_ && undo_.empty() && game_.nodes.size() == printed_.nodes.size() &&
                          game_.nodes[0].fen == printed_.nodes[0].fen && game_.nodes.back().fen == printed_.nodes.back().fen;
        const bool same = ours && printed_.nodes.size() == game.nodes.size() && printed_.nodes[0].fen == game.nodes[0].fen &&
                          printed_.nodes.back().fen == game.nodes.back().fen;
        if (!same) {
            printed_ = game;
            const auto title = reader_->book()["title"].toString().toStdString();
            printed_.tags["Event"] = title.empty() ? "?" : title;
            printed_.tags["White"] = printed_.tags["Black"] = "?";
            printed_.tags["Result"] = "*";
            if (ours)
                adoptGame(printed_, 0);
            else {
                // D'un diagramme à l'autre, l'étude à compléter reste la même.
                if (studies_.empty())
                    storeTab();
                if (!studies_[activeTab_].book || gameId_ != 0)
                    for (int i = 0; i < int(studies_.size()); ++i)
                        studies_[i].reading = i == activeTab_;
                replaceGame(printed_);
            }
            studies_[activeTab_].book = true;
        }
        navigate(node);
    } catch (const std::exception &e) {
        fail(e);
    }
}
bool Controller::canKeepPrinted() const {
    return activeTab_ < int(studies_.size()) && studies_[activeTab_].book && gameId_ == 0 &&
           std::any_of(studies_.begin(), studies_.end(), [](const Study &s) { return s.reading; });
}
void Controller::keepPrinted() {
    try {
        const auto found = std::find_if(studies_.begin(), studies_.end(), [](const Study &s) { return s.reading; });
        require(canKeepPrinted(), "Ouvrez d’abord l’étude à compléter, puis cliquez un coup du livre.");
        require(!trainingActive(), "Terminez l’entraînement.");
        const auto study = int(found - studies_.begin());
        auto copy = found->position.game;
        // La position compte, pas le numéro du coup : un diagramme ne le donne pas.
        const auto place = [](const std::string &fen) { return QString::fromStdString(fen).section(' ', 0, 3); };
        const auto start = place(game_.nodes[0].fen);
        int at = found->position.node;
        if (place(copy.nodes[at].fen) != start) {
            const auto same = std::find_if(copy.nodes.begin(), copy.nodes.end(), [&](const auto &n) { return place(n.fen) == start; });
            require(same != copy.nodes.end(), "La position de départ de ces coups n’est pas dans votre étude.");
            at = int(same - copy.nodes.begin());
        }
        const auto places = copy.graft(game_, at);
        const int node = places[node_];
        switchTab(study);
        remember();
        game_ = std::move(copy);
        review_.clear();
        reviewQuality_.clear();
        navigate(node);
        refresh(true);
        emit reviewChanged();
        emit message(tr("Coups du livre ajoutés à votre étude."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::solvePrinted() {
    if (game_.nodes[0].children.empty()) {
        emit message(tr("Le livre ne donne pas la solution près de ce diagramme."), true);
        return;
    }
    startGuessing(game_.boardAt(0).sideToMove() == chess::Color::WHITE);
}
