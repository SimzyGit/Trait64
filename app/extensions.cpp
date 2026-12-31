// SPDX-License-Identifier: AGPL-3.0-or-later
// Les extensions : un dossier avec un manifeste et un script, qui reçoit la partie et rend un
// texte, des flèches ou des commentaires. Le script tourne dans un moteur JavaScript nu, dans
// son propre fil : ni fichier, ni réseau, ni accès au logiciel, et dix secondes au plus.
#include "controller.h"
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJSEngine>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtConcurrentRun>
#include <mutex>

namespace {
constexpr int longest = 10000; // ms
struct Running {
    std::mutex lock;
    QJSEngine *engine = nullptr;
    bool stop = false;
};
QByteArray readSmall(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024)
        return {};
    return file.readAll();
}
QVariantMap runScript(const QByteArray &script, const QVariantMap &game, const std::shared_ptr<Running> &running) {
    QJSEngine engine;
    {
        const std::lock_guard guard(running->lock);
        if (running->stop)
            return {{"error", QString()}};
        running->engine = &engine;
    }
    const auto fault = [&](const QJSValue &value) {
        return QVariantMap{{"error", engine.isInterrupted() ? QString() : value.toString() + " (ligne " +
                                                                               value.property("lineNumber").toString() + ")"}};
    };
    QVariantMap out;
    if (const auto loaded = engine.evaluate(QString::fromUtf8(script), "main.js"); loaded.isError())
        out = fault(loaded);
    else if (const auto run = engine.globalObject().property("run"); !run.isCallable())
        out["error"] = QStringLiteral("main.js : fonction run(game) absente");
    else if (const auto answer = run.call({engine.toScriptValue(game)}); answer.isError())
        out = fault(answer);
    else
        out = answer.isObject() ? answer.toVariant().toMap() : QVariantMap{{"text", answer.isUndefined() ? "" : answer.toString()}};
    const std::lock_guard guard(running->lock);
    if (engine.isInterrupted())
        out = {{"error", QString()}};
    running->engine = nullptr;
    return out;
}
} // namespace

QString Controller::extensionsFolder() const {
    const auto path = QFileInfo(db_->path()).absolutePath() + "/extensions";
    QDir().mkpath(path);
    return path;
}

void Controller::openExtensionsFolder() const { QDesktopServices::openUrl(QUrl::fromLocalFile(extensionsFolder())); }

QVariantList Controller::extensions() const {
    QVariantList rows;
    const QDir folder(extensionsFolder());
    for (const auto &entry : folder.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const auto about = QJsonDocument::fromJson(readSmall(entry.filePath() + "/extension.json")).object();
        const bool usable = !about.isEmpty() && QFileInfo::exists(entry.filePath() + "/main.js");
        rows << QVariantMap{{"id", entry.fileName()},
                            {"name", about["name"].toString(entry.fileName()).left(80)},
                            {"description", about["description"].toString().left(400)},
                            {"author", about["author"].toString().left(80)},
                            {"usable", usable}};
    }
    return rows;
}

void Controller::createExtension(const QString &name) {
    try {
        QString id;
        for (const auto c : name.simplified().toLower())
            id += c.isLetterOrNumber() ? c : QChar('-');
        id = id.left(60);
        if (id.isEmpty() || QFileInfo::exists(extensionsFolder() + "/" + id))
            throw std::runtime_error("Donnez à l’extension un nom qui n’est pas déjà pris.");
        const auto folder = extensionsFolder() + "/" + id;
        if (!QDir().mkpath(folder))
            throw std::runtime_error("Dossier de l’extension impossible à créer.");
        const auto write = [&](const QString &file, const QByteArray &bytes) {
            QSaveFile out(folder + "/" + file);
            if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit())
                throw std::runtime_error("Fichier de l’extension impossible à écrire.");
        };
        write("extension.json", QJsonDocument(QJsonObject{{"name", name.simplified()}, {"description", ""}, {"author", ""}})
                                    .toJson());
        QFile model(":/assets/extension.js");
        write("main.js", model.open(QIODevice::ReadOnly) ? model.readAll() : QByteArray());
        emit extensionsChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::runExtension(const QString &id) {
    if (extensionRunning_)
        return;
    QByteArray script;
    for (const auto &row : extensions())
        if (row.toMap()["id"].toString() == id)
            script = readSmall(extensionsFolder() + "/" + id + "/main.js");
    if (script.isEmpty() || trainingActive()) {
        emit message(tr("Cette extension ne peut pas être lancée."), true);
        return;
    }
    QVariantList moves;
    int ply = 0;
    std::vector<int> line;
    for (const int n : game_.mainline()) {
        const auto &node = game_.nodes[size_t(n)];
        line.push_back(n);
        moves << QVariantMap{{"ply", ply++},
                             {"uci", QString::fromStdString(node.uci)},
                             {"san", QString::fromStdString(node.san)},
                             {"fen", QString::fromStdString(node.fen)},
                             {"comment", QString::fromStdString(node.comment)}};
    }
    QVariantMap tags;
    for (const auto &[key, value] : game_.tags)
        tags[QString::fromStdString(key)] = QString::fromStdString(value);
    chess::Movelist list;
    chess::movegen::legalmoves(list, game_.boardAt(node_));
    QStringList legal;
    for (const auto &move : list)
        legal << QString::fromStdString(chess::uci::moveToUci(move, game_.chess960));
    const QVariantMap game{{"fen", QString::fromStdString(game_.nodes[size_t(node_)].fen)},
                           {"moves", moves},
                           {"tags", tags},
                           {"legal", legal}};
    extensionRunning_ = true;
    emit extensionsChanged();
    const auto running = std::make_shared<Running>();
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    QTimer::singleShot(longest, watcher, [running] {
        const std::lock_guard guard(running->lock);
        running->stop = true;
        if (running->engine)
            running->engine->setInterrupted(true);
    });
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this,
            [this, watcher, id, line, node = node_, hash = game_.nodes[size_t(node_)].hash, count = game_.nodes.size()] {
                watcher->deleteLater();
                extensionRunning_ = false;
                emit extensionsChanged();
                auto result = watcher->result();
                if (result.contains("error")) {
                    const auto why = result["error"].toString();
                    emit message(why.isEmpty() ? tr("L’extension a été arrêtée : plus de dix secondes.")
                                               : tr("Erreur dans l’extension : %1").arg(why),
                                 true);
                    return;
                }
                // La partie a pu changer pendant le calcul : ses notes n'y auraient plus leur place.
                const bool same = game_.nodes.size() == count && size_t(node) < count && game_.nodes[size_t(node)].hash == hash;
                applyExtension(result, same ? line : std::vector<int>{}, node);
                if (const auto text = result["text"].toString(); !text.isEmpty())
                    emit extensionAnswered(id, text.left(100000));
            });
    watcher->setFuture(QtConcurrent::run(runScript, script, game, running));
}

void Controller::applyExtension(const QVariantMap &result, const std::vector<int> &line, int node) {
    if (line.empty() || trainingActive() || playing_)
        return;
    QMap<int, QString> notes;
    const auto comments = result["comments"].toMap();
    for (auto it = comments.cbegin(); it != comments.cend(); ++it) {
        bool number = false;
        const int ply = it.key().toInt(&number);
        if (number && ply >= 0 && size_t(ply) < line.size())
            notes[line[size_t(ply)]] = it.value().toString().simplified().left(4000);
    }
    static const QRegularExpression square("^[a-h][1-8]$");
    QStringList arrows;
    for (const auto &value : result["arrows"].toList()) {
        const auto arrow = value.toMap();
        const auto from = arrow["from"].toString(), to = arrow["to"].toString();
        if (square.match(from).hasMatch() && square.match(to).hasMatch() && arrows.size() < 32)
            arrows << QString("%1%2%3").arg(QStringList{"R", "Y", "B"}.contains(arrow["color"].toString())
                                                ? arrow["color"].toString()
                                                : QString("G"),
                                            from, to);
    }
    if (!arrows.isEmpty())
        notes[node] = (notes.value(node) + " [%cal " + arrows.join(',') + "]").trimmed();
    if (notes.isEmpty())
        return;
    remember();
    for (auto it = notes.cbegin(); it != notes.cend(); ++it) {
        auto &comment = game_.nodes[size_t(it.key())].comment;
        comment += (comment.empty() ? "" : " ") + it.value().toStdString();
    }
    refresh(true);
}
