// SPDX-License-Identifier: AGPL-3.0-or-later
// Préparer n'importe quel joueur : ses parties rassemblées dans « Préparation : <nom> »,
// puis son arbre, ses choix au fil des ans, ses faiblesses observées et ses sorties de
// mon répertoire.
#include "controller.h"
#include "diagram_html.h"
#include "move_notation.h"
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QLocale>
#include <QNetworkReply>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextDocument>
#include <QUrlQuery>
#include <QtConcurrent>
#include "fide.h"
#include "require.h"
using t64::require;

namespace {
QStringList toNames(const QVariant &value) {
    return value.toStringList();
}
} // namespace

void Controller::prepareOpponent(const QString &site, const QString &query) {
    try {
        const auto wanted = query.simplified();
        require(!wanted.isEmpty(), tr("Indiquez un pseudo, un nom ou un identifiant FIDE."));
        require(!busy(), tr("Un traitement est déjà en cours."));
        if (site == "lichess" || site == "chesscom") {
            require(t64::OnlineGames::validUser(wanted),
                 tr("Pseudo invalide : lettres, chiffres, - et _ uniquement."));
            opponent_ = {
                {"status", "downloading"}, {"site", site}, {"name", wanted}, {"names", QStringList{wanted}}};
            emit opponentChanged();
            // À la fin du téléchargement et de l'import, quel qu'en soit l'issue.
            auto done = std::make_shared<QMetaObject::Connection>();
            *done = connect(this, &Controller::busyChanged, this, [this, done, site, wanted] {
                if (busy())
                    return;
                disconnect(*done);
                qint64 source = 0;
                for (const auto &row : db_->sources())
                    if (row.toMap()["slug"].toString() == "prep:" + site + ":" + wanted.toLower())
                        source = row.toMap()["id"].toLongLong();
                finishOpponent(wanted, {wanted}, source);
            });
            importOnlineInto(site, wanted, 5000, true);
            return;
        }
        if (site == "fide" && wanted.contains(QRegularExpression("^\\d{3,10}$"))) {
            // Le nom officiel d'un identifiant FIDE, tel que Lichess le tient de la FIDE.
            opponent_ = {{"status", "searching"}, {"site", site}, {"name", wanted}};
            emit opponentChanged();
            if (!opponentNetwork_)
                opponentNetwork_ = new QNetworkAccessManager(this);
            QNetworkRequest request(QUrl("https://lichess.org/api/fide/player/" + wanted));
            request.setRawHeader("User-Agent", "Trait64 (https://github.com/SimzyGit/Trait64)");
            request.setTransferTimeout(20000);
            auto *reply = opponentNetwork_->get(request);
            connect(reply, &QNetworkReply::finished, this, [this, reply, wanted] {
                reply->deleteLater();
                const auto json = QJsonDocument::fromJson(reply->readAll()).object();
                const auto name = json["name"].toString();
                if (reply->error() != QNetworkReply::NoError || name.isEmpty()) {
                    opponent_ = {
                        {"status", "error"},
                        {"error", tr("Identifiant FIDE introuvable chez Lichess (%1).").arg(wanted)}};
                    emit opponentChanged();
                    restoreOpponent();
                    return;
                }
                const auto names = db_->playerSpellings(name);
                const auto source = db_->collectPlayerGames(
                    {{"id", "prep:fide:" + wanted}, {"title", tr("Préparation : %1").arg(name)}}, names);
                refreshLibrary();
                const bool joined = !joining_.isEmpty();
                finishOpponent(name, names, source);
                if (!joined) {
                    opponent_["fideId"] = wanted;
                    emit opponentChanged();
                }
            });
            return;
        }
        // Un nom (FIDE sans identifiant, ou joueur de la bibliothèque) : ses graphies, puis
        // ses parties, diffusions comprises si la base de référence a été mise à jour.
        const auto names = db_->playerSpellings(wanted);
        const auto source = db_->collectPlayerGames(
            {{"id", "prep:name:" + wanted.toLower()}, {"title", tr("Préparation : %1").arg(wanted)}}, names);
        refreshLibrary();
        finishOpponent(wanted, names, source);
    } catch (const std::exception &e) {
        opponent_ = {{"status", "error"}, {"error", QString::fromUtf8(e.what())}};
        emit opponentChanged();
        fail(e);
    }
}

void Controller::lookupFide(const QString &name) {
    // « Carlsen, Magnus » comme « Magnus Carlsen » : la virgule des bases gêne la recherche.
    const auto query = QString(name).replace(',', ' ').simplified();
    if (query.size() < 3)
        return;
    fideCard_ = {{"status", "searching"}, {"query", name}};
    emit fideCardChanged();
    if (!opponentNetwork_)
        opponentNetwork_ = new QNetworkAccessManager(this);
    QUrl url("https://lichess.org/api/fide/player");
    url.setQuery(QUrlQuery{{"q", query}});
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "Trait64 (https://github.com/SimzyGit/Trait64)");
    request.setTransferTimeout(20000);
    auto *reply = opponentNetwork_->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, name] {
        reply->deleteLater();
        if (fideCard_["query"] != name) // une autre fiche a été demandée entre-temps
            return;
        if (reply->error() != QNetworkReply::NoError) {
            fideCard_ = {{"status", "error"}, {"query", name}, {"error", reply->errorString()}};
        } else {
            const auto players = t64::FideList::parseSearch(reply->readAll());
            fideCard_ = {{"status", "ready"}, {"query", name}, {"players", players.mid(0, 5)}};
        }
        emit fideCardChanged();
    });
}

void Controller::fetchBiography(const QString &name) {
    if (!biographer_) {
        biographer_ = new t64::Biography(this);
        connect(biographer_, &t64::Biography::ready, this, [this](const QVariantMap &found) {
            const auto who = biography_["name"];
            biography_ = found;
            biography_["name"] = who;
            biography_["status"] = "ready";
            emit biographyChanged();
        });
        connect(biographer_, &t64::Biography::failed, this, [this](const QString &error) {
            biography_ = {{"name", biography_["name"]}, {"status", "error"}, {"error", error}};
            emit biographyChanged();
        });
    }
    biography_ = {{"name", name}, {"status", "searching"}};
    emit biographyChanged();
    auto language = settings_.value("language", "auto").toString();
    if (language == "auto")
        language = QLocale().name().left(2);
    biographer_->fetch(name, language);
}

void Controller::finishOpponent(const QString &name, const QStringList &found, qint64 source) {
    try {
        if (mergeJoined(found))
            return finishOpponent(opponent_.value("name").toString(), opponent_.value("names").toStringList(), opponent_.value("source").toLongLong());
        const auto fide = opponent_["name"] == name ? opponent_["fideId"] : QVariant(); // un compte vient d'être rattaché
        opponent_ = {{"name", name}, {"names", found}};
        if (fide.isValid())
            opponent_["fideId"] = fide;
        opponentPlan_ = {};
        gatherAccounts();
        const auto names = opponent_.value("names").toStringList();
        const auto white = db_->opponentTree(names, true, {}), black = db_->opponentTree(names, false, {});
        const int games = white["games"].toInt() + black["games"].toInt();
        opponent_.insert({
                     {"status", games ? "ready" : "empty"},
                     {"source", source},
                     {"games", games},
                     {"whiteGames", white["games"]},
                     {"blackGames", black["games"]},
                     {"whiteScore", white["score"]},
                     {"blackScore", black["score"]}});
        emit opponentChanged();
        emit opponentPlanChanged();
    } catch (const std::exception &e) {
        opponent_ = {{"status", "error"}, {"error", QString::fromUtf8(e.what())}};
        emit opponentChanged();
    }
}

QVariantMap Controller::sparPlan() const {
    if (opponent_["status"] != "ready")
        return {};
    int elo = 0;
    try {
        elo = db_->recentRating(toNames(opponent_["names"]));
    } catch (const std::exception &) {
        // Sans classement lisible : pas de Maia, le moteur réglé prend le relais.
    }
    // Au-delà de ce que Maia a appris, le moteur « humain » joue à son Elo.
    return {{"name", opponent_["name"]}, {"elo", elo}, {"engineName", elo <= t64::Maia::highest ? "Maia-3" : ""}};
}

void Controller::sparOpponent(bool humanWhite, int minutes, int increment, const QStringList &path) {
    try {
        require(opponent_["status"] == "ready", tr("Préparez d’abord un joueur."));
        const auto plan = sparPlan();
        stopPlaying();
        newGame();
        for (const auto &uci : path)
            move(uci);
        sparNames_ = toNames(opponent_["names"]);
        // Son niveau inconnu : un adversaire de club plutôt qu'un moteur à pleine force.
        const int elo = plan["elo"].toInt();
        sparElo_ = elo > 0 ? elo : 1500;
        const auto name = opponent_.value("name").toString().toStdString();
        game_.tags[humanWhite ? "Black" : "White"] = name;
        game_.tags["Event"] = tr("Entraînement contre %1").arg(opponent_.value("name").toString()).toStdString();
        if (minutes > 0)
            startLocalGame(minutes, increment, 1, humanWhite, true);
        else
            playComputer(humanWhite, true);
        emit showAnalysis();
        emit message(sparElo_ > t64::Maia::highest
                         ? tr("%1 joue ses ouvertures, puis le moteur prend le relais à %2 Elo.")
                               .arg(opponent_.value("name").toString()).arg(sparElo_)
                         : tr("%1 joue ses ouvertures, puis %2 prend le relais.")
                               .arg(opponent_.value("name").toString(), plan["engineName"].toString()));
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::identifyOpponentCountries(int profileIndex) {
    if (!countryQueue_.isEmpty())
        return;
    auto names = profileAccountNames(profileIndex);
    if (!opponentNetwork_)
        opponentNetwork_ = new QNetworkAccessManager(this);
    countriesFound_.clear();
    QStringList lichess;
    try {
        // Chess.com répond compte par compte : on s'en tient aux 40 adversaires les plus joués.
        countryQueue_ = db_->opponentsWithoutCountry(names, "chesscom", 40);
        // Lichess répond pour 300 comptes d'un coup.
        lichess = db_->opponentsWithoutCountry(names, "lichess", 300);
    } catch (const std::exception &e) {
        countryQueue_.clear();
        fail(e);
        return;
    }
    if (lichess.isEmpty()) {
        nextChesscomCountry();
        return;
    }
    emit message(counted(tr("Recherche du pays de %n adversaire(s)…", nullptr, int(lichess.size() + countryQueue_.size()))));
    QNetworkRequest request(QUrl("https://lichess.org/api/users"));
    request.setRawHeader("User-Agent", "Trait64 (https://github.com/SimzyGit/Trait64)");
    request.setHeader(QNetworkRequest::ContentTypeHeader, "text/plain");
    request.setTransferTimeout(30000);
    auto *reply = opponentNetwork_->post(request, lichess.join(',').toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply, lichess] {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            // Un compte fermé ne revient pas : noté sans pays, il n'est pas redemandé.
            for (const auto &name : lichess)
                countriesFound_.insert(name.toLower(), QString());
            for (const auto &value : QJsonDocument::fromJson(reply->readAll()).array()) {
                const auto user = value.toObject();
                countriesFound_.insert(user["username"].toString().toLower(),
                                       user["profile"].toObject()["flag"].toString());
            }
        }
        nextChesscomCountry();
    });
}
void Controller::nextChesscomCountry() {
    if (countryQueue_.isEmpty()) {
        int known = 0;
        for (const auto &country : std::as_const(countriesFound_))
            known += !country.isEmpty();
        try {
            db_->savePlayerCountries(countriesFound_);
        } catch (const std::exception &e) {
            fail(e);
        }
        emit message(counted(tr("Pays trouvé pour %n adversaire(s).", nullptr, known)));
        countriesFound_.clear();
        emit libraryChanged();
        return;
    }
    const auto name = countryQueue_.first();
    QNetworkRequest request(QUrl("https://api.chess.com/pub/player/" + name.toLower()));
    request.setRawHeader("User-Agent", "Trait64 (https://github.com/SimzyGit/Trait64)");
    request.setTransferTimeout(20000);
    auto *reply = opponentNetwork_->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, name] {
        reply->deleteLater();
        countryQueue_.removeFirst();
        // « https://api.chess.com/pub/country/FR » : le code est le dernier morceau.
        const auto country = QJsonDocument::fromJson(reply->readAll()).object()["country"].toString();
        // Un compte fermé (404) est noté sans pays : il n'est pas redemandé.
        if (reply->error() == QNetworkReply::NoError)
            countriesFound_.insert(name.toLower(), country.section('/', -1));
        else if (reply->error() == QNetworkReply::ContentNotFoundError)
            countriesFound_.insert(name.toLower(), QString());
        nextChesscomCountry();
    });
}
QString Controller::countryName(const QString &code) const {
    // Une ligne par pays, une colonne par langue (CLDR, par tools/pays.py).
    static const auto table = [] {
        QHash<QString, QStringList> rows;
        QFile file(":/assets/names/pays.tsv");
        if (file.open(QIODevice::ReadOnly))
            for (const auto &line : QString::fromUtf8(file.readAll()).split('\n', Qt::SkipEmptyParts)) {
                const auto cells = line.split('\t');
                rows.insert(cells[0], cells);
            }
        return rows;
    }();
    // Chess.com range à part les nations du Royaume-Uni.
    static const QHash<QString, QString> nations{{"XE", "GB-ENG"}, {"XS", "GB-SCT"}, {"XW", "GB-WLS"}};
    const auto iso = t64::isoCountry(code);
    const auto at = table["code"].indexOf(lessonLanguage());
    return table.value(nations.value(iso, iso)).value(at, code == "_earth" ? QStringLiteral("—") : code);
}
QVariantList Controller::openingLines(int profileIndex, const QString &eco) const {
    try {
        QStringList names;
        if (profileIndex < 0)
            names = toNames(opponent_["names"]);
        else {
            names = profileNames(profileIndex);
        }
        auto lines = db_->openingLines(names, eco);
        // La ligne écrite dans la notation choisie, numéros de coups compris.
        for (auto &value : lines) {
            auto line = value.toMap();
            QStringList text;
            const auto moves = line["moves"].toStringList();
            for (int i = 0; i < moves.size(); ++i)
                text << (i % 2 ? QString() : QString::number(i / 2 + 1) + '.') + moveText(moves[i].toStdString());
            line["text"] = text.join(' ');
            value = line;
        }
        return lines;
    } catch (const std::exception &e) {
        return {QVariantMap{{"error", QString::fromUtf8(e.what())}}};
    }
}
QVariantMap Controller::opponentTree(bool white, const QStringList &path) const {
    try {
        return db_->opponentTree(toNames(opponent_["names"]), white, path);
    } catch (const std::exception &e) {
        return {{"error", QString::fromUtf8(e.what())}};
    }
}
QVariantList Controller::opponentWeaknesses() const {
    try {
        return db_->opponentWeaknesses(toNames(opponent_["names"]));
    } catch (const std::exception &e) {
        qWarning("opponentWeaknesses : %s", e.what());
        return {};
    }
}
QVariantMap Controller::opponentEvolution() const {
    try {
        return db_->playerRepertoire(toNames(opponent_["names"]), 8, 8);
    } catch (const std::exception &e) {
        qWarning("opponentEvolution : %s", e.what());
        return {};
    }
}
QVariantMap Controller::opponentDeviations(qint64 repertoire) const {
    try {
        return db_->repertoireGap(repertoire, toNames(opponent_["names"]), 50, {}, true);
    } catch (const std::exception &e) {
        return {{"error", QString::fromUtf8(e.what())}};
    }
}
void Controller::openLine(const QStringList &path) {
    try {
        newGame();
        for (const auto &uci : path)
            move(uci);
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::loadGameAtPly(qint64 id, int ply) {
    loadGame(id);
    if (gameId_ != id)
        return;
    const auto line = game_.mainline();
    // Le pli compte les demi-coups joués : la position avant le coup `ply`.
    if (ply >= 0 && ply < int(line.size()))
        navigate(line[size_t(ply)]);
}

// Un diagramme en HTML depuis une FEN, pour le PDF : cases colorées, pièces Unicode.
QString t64::diagramHtml(const QString &fen, int cell) {
    static const QString glyphs = "PNBRQKpnbrqk", unicode = "♙♘♗♖♕♔♟♞♝♜♛♚";
    QString html = "<table cellspacing='0' cellpadding='0' style='margin:4px 0'>";
    const auto ranks = fen.section(' ', 0, 0).split('/');
    for (int row = 0; row < ranks.size() && row < 8; ++row) {
        html += "<tr>";
        int col = 0;
        for (const QChar c : ranks[row]) {
            const int empty = c.isDigit() ? c.digitValue() : 0;
            for (int k = 0; k < std::max(1, empty) && col < 8; ++k, ++col) {
                const int at = empty ? -1 : int(glyphs.indexOf(c));
                html += QString("<td width='%1' height='%1' align='center' bgcolor='%2' "
                                "style='font-size:%3pt;color:#111'>%4</td>")
                            .arg(cell)
                            .arg((row + col) % 2 ? "#9ca88e" : "#eee4d0")
                            .arg(cell * 2 / 3)
                            .arg(at >= 0 ? QString(unicode[at]) : QString(" "));
            }
        }
        html += "</tr>";
    }
    return html + "</table>";
}

void Controller::exportOpponentPdf(const QString &url) {
    try {
        require(opponent_["status"] == "ready", tr("Préparez d’abord un joueur."));
        const auto names = toNames(opponent_["names"]);
        const auto name = opponent_.value("name").toString();
        db_->validateOutputPath(localPath(url));
        QSaveFile file(localPath(url));
        require(file.open(QIODevice::WriteOnly), file.errorString());
        {
            QPdfWriter writer(&file);
            writer.setResolution(96);
            writer.setPageSize(QPageSize(QPageSize::A4));
            writer.setTitle(tr("Préparation : %1").arg(name));
            QTextDocument doc;
            doc.setDefaultFont(QFont("DejaVu Sans", 10));
            const auto esc = [](const QString &t) { return t.toHtmlEscaped(); };
            QString html = "<h1>" + esc(tr("Préparation : %1").arg(name)) + "</h1>";
            html +=
                "<p>" +
                esc(counted(tr("%1 partie(s) · avec les Blancs : %2 (score %3 %) · avec les Noirs : %4 (score %5 %)")
                        .arg(opponent_.value("games").toInt())
                        .arg(opponent_.value("whiteGames").toInt())
                        .arg(opponent_.value("whiteScore").toInt())
                        .arg(opponent_.value("blackGames").toInt())
                        .arg(opponent_.value("blackScore").toInt()))) +
                "</p>";
            // Ses lignes régulières, chacune avec le diagramme de la position où elle mène.
            const auto evolution = db_->playerRepertoire(names, 8, 6);
            for (const auto colour : {"white", "black"}) {
                html += "<h2>" +
                        esc(colour == QString("white") ? tr("Avec les Blancs") : tr("Avec les Noirs")) +
                        "</h2>";
                for (const auto &row : evolution[colour].toList()) {
                    const auto line = row.toMap();
                    html +=
                        "<p><b>" + esc(line["line"].toString()) + "</b> — " +
                        esc(counted(tr("%1 partie(s) · %2 %").arg(line["games"].toInt()).arg(line["score"].toInt()))) +
                        "</p>";
                    t64::Game g;
                    int node = 0;
                    try {
                        for (const auto &san : line["line"].toString().split(' ', Qt::SkipEmptyParts)) {
                            const auto move = san.contains('.') ? san.section('.', 1) : san;
                            if (!move.isEmpty())
                                node = g.playSan(node, move.toStdString());
                        }
                        html += t64::diagramHtml(QString::fromStdString(g.nodes[node].fen));
                    } catch (const std::exception &) {
                        // Une ligne illisible perd son diagramme, pas le rapport entier.
                    }
                }
            }
            const auto weak = db_->opponentWeaknesses(names);
            if (!weak.isEmpty()) {
                html += "<h2>" + esc(tr("Ouvertures où il marque peu")) + "</h2><ul>";
                for (const auto &row : weak) {
                    const auto w = row.toMap();
                    html +=
                        "<li>" +
                        esc(counted(tr("%1 avec les %2 : %3 partie(s), %4 %")
                                .arg(w["eco"].toString(), w["white"].toBool() ? tr("Blancs") : tr("Noirs"))
                                .arg(w["games"].toInt())
                                .arg(w["score"].toInt()))) +
                        "</li>";
                }
                html += "</ul>";
            }
            const auto terrains = db_->terrainReport(names, 600);
            for (const auto &[key, title] : {std::pair{"weaknesses", tr("Structures où il marque peu")},
                                             std::pair{"strengths", tr("Structures où il marque bien")}}) {
                const auto rows = terrains[key].toList();
                if (rows.isEmpty())
                    continue;
                html += "<h2>" + esc(title) + "</h2><ul>";
                for (const auto &value : rows) {
                    const auto row = value.toMap();
                    html += "<li>" +
                            esc(counted(tr("%1 : %2 partie(s), %3 %")
                                    .arg(terrainLabel(row))
                                    .arg(row["games"].toInt())
                                    .arg(row["score"].toInt()))) +
                            "</li>";
                }
                html += "</ul>";
            }
            html += "<h2>" + esc(tr("Évolution de ses choix")) + "</h2><table cellpadding='3'><tr><th>" +
                    esc(tr("Année")) + "</th><th>" + esc(tr("Blancs")) + "</th><th>" + esc(tr("Noirs")) +
                    "</th></tr>";
            for (const auto &row : evolution["years"].toList()) {
                const auto y = row.toMap();
                html += "<tr><td>" + esc(y["year"].toString()) + "</td><td>" +
                        esc(y["white"].toMap()["move"].toString()) + "</td><td>" +
                        esc(y["black"].toMap()["move"].toString()) + "</td></tr>";
            }
            html += "</table><p style='color:#666'>" +
                    esc(tr("Fréquences et scores observés dans votre bibliothèque ; ils décrivent ses "
                           "parties, ils ne prouvent rien.")) +
                    "</p>";
            doc.setHtml(html);
            doc.setPageSize(writer.pageLayout().paintRectPixels(writer.resolution()).size());
            doc.print(&writer);
        }
        require(file.commit(), file.errorString());
        emit message(tr("Dossier de préparation enregistré."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// La fiche d'avant-match : une page à relire dans la voiture. Son nom, ce qu'il joue contre
// votre couleur, ce que vous avez prévu, où il marque peu, et vos rappels.
QString Controller::matchSheet(bool white, qint64 repertoire, const QString &reminders) const {
    if (opponent_["status"] != "ready")
        return {};
    const auto esc = [](const QString &t) { return t.toHtmlEscaped(); };
    const auto names = toNames(opponent_["names"]), mine = profileNames(0);
    int elo = 0;
    try {
        elo = db_->recentElo(names);
    } catch (const std::exception &) {
        // L'Elo n'est qu'un ornement du titre.
    }
    QString html = "<h1>" + esc(opponent_.value("name").toString()) + (elo > 0 ? " <small>(" + QString::number(elo) + ")</small>" : "") +
                   "</h1><p>" + esc(white ? tr("Vous avez les Blancs") : tr("Vous avez les Noirs")) + " · " +
                   esc(counted(tr("%1 partie(s) de lui, score %2 % avec cette couleur")
                           .arg(opponent_[white ? "blackGames" : "whiteGames"].toInt())
                           .arg(opponent_[white ? "blackScore" : "whiteScore"].toInt()))) + "</p>";
    try {
        QStringList met;
        for (const auto &game : db_->boardGames(mine))
            if (names.contains(game.opponent, Qt::CaseInsensitive) && met.size() < 4)
                met << QString("%1 %2 %3").arg(game.date.left(4), game.white ? tr("Blancs") : tr("Noirs"),
                                               game.points < 0 ? "–" : game.points == 1 ? "1" : game.points == 0 ? "0" : "½");
        if (!met.isEmpty())
            html += "<p><b>" + esc(tr("Déjà joué")) + "</b> : " + esc(met.join(" ; ")) + "</p>";
        if (const auto plan = opponent_.value("planned").toMap(); !plan.isEmpty() && plan["white"].toBool() == white)
            html += "<p><b>" + esc(tr("La ligne à viser")) + "</b> : " + esc(plan["line"].toString()) + "</p>";
        if (const auto notes = opponent_.value("notes").toString().trimmed(); !notes.isEmpty())
            html += "<p><b>" + esc(tr("Mes notes sur lui")) + "</b> : " + esc(notes).replace('\n', "<br>") + "</p>";
        // Ses trois lignes les plus fréquentes, côte à côte, avec votre réponse préparée.
        t64::Database::RepertoireGraph graph;
        if (repertoire > 0)
            graph = db_->repertoireGraph(repertoire);
        const auto lines = db_->playerRepertoire(names, 10, 3)[white ? "black" : "white"].toList();
        html += "<h2>" + esc(tr("Ce qu’il va jouer")) + "</h2><table width='100%' cellpadding='4'><tr>";
        for (const auto &value : lines) {
            const auto row = value.toMap();
            t64::Game game;
            int node = 0;
            QString answer;
            try {
                for (const auto &san : row["line"].toString().split(' ', Qt::SkipEmptyParts)) {
                    const auto move = san.contains('.') ? san.section('.', 1) : san;
                    if (!move.isEmpty())
                        node = game.playSan(node, move.toStdString());
                    const auto &here = game.nodes[size_t(node)];
                    const auto found = graph.positions.constFind(QString::fromStdString(t64::positionKey(here.fen)));
                    if (found == graph.positions.cend() || found->moves.empty() || found->whiteToMove != white)
                        continue;
                    const auto turn = t64::fenTurn(here.fen);
                    const auto board = t64::checkedBoard(here.fen);
                    answer = QString::number(turn.number) + (turn.white ? ". " : "… ") +
                             moveText(chess::uci::moveToSan(board, chess::uci::uciToMove(board, found->moves.front().first.toStdString())));
                }
            } catch (const std::exception &) {
                // Une ligne illisible garde son texte, sans diagramme juste.
            }
            html += "<td width='33%' valign='top'>" + t64::diagramHtml(QString::fromStdString(game.nodes[size_t(node)].fen), 21) + "<b>" +
                    esc(row["line"].toString()) + "</b><br>" +
                    esc(counted(tr("%1 partie(s) · %2 %").arg(row["games"].toInt()).arg(row["score"].toInt()))) +
                    (repertoire > 0 ? "<br>" + esc(answer.isEmpty() ? tr("Rien de prévu dans votre répertoire")
                                                                    : tr("Prévu : %1").arg(answer))
                                    : QString()) +
                    "</td>";
        }
        html += lines.isEmpty() ? "<td>" + esc(tr("Aucune partie avec cette couleur.")) + "</td></tr></table>" : "</tr></table>";
        QStringList weak;
        // Le plan, s'il a été calculé, a déjà corrigé ses scores de l'Elo de ses adversaires.
        const bool corrected = opponentPlan_.contains("weak");
        for (const auto &value : corrected ? opponentPlan_.value("weak").toList() : db_->opponentWeaknesses(names))
            if (const auto row = value.toMap(); row["white"].toBool() != white && weak.size() < 3)
                weak << counted(tr("%1 : %2 % en %3 partie(s)").arg(row["eco"].toString()).arg(row["score"].toInt()).arg(row["games"].toInt()));
        if (!weak.isEmpty())
            html += "<p><b>" + esc(corrected ? tr("Où il perd des points") : tr("Où il marque peu")) + "</b> : " + esc(weak.join(" ; ")) + "</p>";
        // Les structures : déjà classées si l'onglet a été ouvert, sinon quelques centaines de parties.
        const auto his = db_->terrainReport(names, 600);
        const auto plan = terrainPlan(db_->terrainReport(mine, 600), his);
        const auto listed = [&](const QVariantList &rows) {
            QStringList out;
            for (const auto &value : rows)
                out << tr("%1 (%2 %)").arg(terrainLabel(value.toMap())).arg(value.toMap()["score"].toInt());
            return esc(out.join(" ; "));
        };
        if (const auto aim = plan["aim"].toList(); !aim.isEmpty())
            html += "<p><b>" + esc(tr("Structures à viser")) + "</b> : " + listed(aim) + "</p>";
        if (const auto avoid = plan["avoid"].toList(); !avoid.isEmpty())
            html += "<p><b>" + esc(tr("Structures à éviter")) + "</b> : " + listed(avoid) + "</p>";
        // Les pièges trouvés par l'examen du répertoire, s'il a été fait pour celui-ci.
        QStringList traps;
        if (repertoire > 0 && repertoireScan_.value("repertoire").toLongLong() == repertoire)
            for (const auto &value : repertoireScan_.value("traps").toList())
                if (const auto trap = value.toMap(); traps.size() < 4)
                    traps << (trap["mine"].toBool() ? tr("à éviter : %1") : tr("à guetter : %1")).arg(moveText(trap["san"].toString().toStdString()));
        if (!traps.isEmpty())
            html += "<p><b>" + esc(tr("Pièges de vos lignes")) + "</b> : " + esc(traps.join(" ; ")) + "</p>";
    } catch (const std::exception &e) {
        html += "<p>" + esc(QString::fromUtf8(e.what())) + "</p>";
    }
    if (const auto notes = reminders.trimmed(); !notes.isEmpty()) {
        html += "<h2>" + esc(tr("À ne pas oublier")) + "</h2><ul>";
        for (const auto &line : notes.left(1500).split('\n', Qt::SkipEmptyParts))
            html += "<li>" + esc(line.trimmed()) + "</li>";
        html += "</ul>";
    }
    return html;
}

void Controller::exportMatchSheet(const QString &url, bool white, qint64 repertoire, const QString &reminders) {
    try {
        const auto html = matchSheet(white, repertoire, reminders);
        require(!html.isEmpty(), tr("Préparez d’abord un joueur."));
        db_->validateOutputPath(localPath(url));
        QSaveFile file(localPath(url));
        require(file.open(QIODevice::WriteOnly), file.errorString());
        {
            QPdfWriter writer(&file);
            writer.setResolution(96);
            writer.setPageSize(QPageSize(QPageSize::A4));
            writer.setTitle(opponent_.value("name").toString());
            const auto page = writer.pageLayout().paintRectPixels(writer.resolution()).size();
            QTextDocument doc;
            // Une seule page, quoi qu'il arrive : le corps diminue s'il le faut.
            for (int size = 11; size >= 7; --size) {
                doc.setDefaultFont(QFont("IBM Plex Sans", size));
                doc.setHtml(html);
                doc.setPageSize(page);
                if (doc.pageCount() == 1)
                    break;
            }
            doc.print(&writer);
        }
        require(file.commit(), file.errorString());
        emit message(tr("Fiche d’avant-match enregistrée."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// Les nouveautés récentes, en arrière-plan : la revue lit quelques milliers de parties.
void Controller::requestNovelties(int minElo, int scanned) {
    if (novelties_.value("running").toBool())
        return;
    novelties_ = {{"running", true}};
    emit noveltiesChanged();
    QList<qint64> prepared;
    for (const auto &row : repertoires())
        prepared << row.toMap()["id"].toLongLong();
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher] {
        watcher->deleteLater();
        novelties_ = watcher->result();
        emit noveltiesChanged();
    });
    watcher->setFuture(QtConcurrent::run([path = db_->path(), prepared, minElo, scanned]() -> QVariantMap {
        try {
            t64::Database db(path);
            QSet<QString> keys;
            for (const auto id : prepared) {
                const auto graph = db.repertoireGraph(id);
                for (auto it = graph.positions.cbegin(); it != graph.positions.cend(); ++it)
                    keys.insert(it.key());
            }
            return {{"rows", db.recentNovelties(minElo, std::clamp(scanned, 100, 20000), 5, keys).mid(0, 200)}};
        } catch (const std::exception &e) {
            return {{"error", QString::fromUtf8(e.what())}};
        }
    }));
}
