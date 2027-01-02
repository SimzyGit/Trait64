// SPDX-License-Identifier: AGPL-3.0-or-later
// Les extensions : un dossier avec un manifeste et un script, qui reçoit la partie et rend un
// texte, des flèches ou des commentaires. Le script tourne dans un moteur JavaScript nu, dans
// son propre processus : ni fichier, ni réseau, ni accès au logiciel, dix secondes et 400 Mio
// au plus. Android ne laisse pas lancer de processus : là, un fil, et les dix secondes.
#include "controller.h"
#include "extension_worker.h"
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJSEngine>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QtConcurrentRun>
#include <cmath>
#include <mutex>
#include <thread>
#ifdef Q_OS_WIN
#include <windows.h>
#include <psapi.h>
#elif defined(Q_OS_MACOS)
#include <mach/mach.h>
#else
#include <unistd.h>
#endif

namespace {
constexpr int longest = 10000; // ms
constexpr size_t largest = 400u << 20; // octets
constexpr int tooLarge = 3; // code de sortie

size_t memoryUsed() {
#ifdef Q_OS_WIN
    PROCESS_MEMORY_COUNTERS used{};
    used.cb = sizeof used;
    return K32GetProcessMemoryInfo(GetCurrentProcess(), &used, sizeof used) ? used.PagefileUsage : 0;
#elif defined(Q_OS_MACOS)
    mach_task_basic_info used{};
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    return task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&used), &count) == KERN_SUCCESS
               ? used.resident_size
               : 0;
#else
    unsigned long total = 0, resident = 0;
    if (auto *file = std::fopen("/proc/self/statm", "r")) {
        if (std::fscanf(file, "%lu %lu", &total, &resident) != 2)
            resident = 0;
        std::fclose(file);
    }
    return resident * size_t(sysconf(_SC_PAGESIZE));
#endif
}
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
// Un graphique à dessiner : des libellés, des nombres finis, et pas plus que l'écran n'en montre.
QVariantMap chartOf(const QVariantMap &asked) {
    const bool line = asked["kind"].toString() == "line";
    QVariantList rows;
    double low = 0, high = 0;
    for (const auto &value : asked["rows"].toList()) {
        const auto row = value.toMap();
        bool number = false;
        const double n = row["value"].toDouble(&number);
        if (!number || !std::isfinite(n) || rows.size() >= (line ? 500 : 60))
            continue;
        if (line && rows.isEmpty())
            low = high = n; // une courbe prend toute la hauteur ; les barres, elles, partent de zéro
        low = std::min(low, n);
        high = std::max(high, n);
        rows << QVariantMap{{"label", row["label"].toString().left(60)}, {"value", n}};
    }
    if (rows.isEmpty())
        return {};
    return {{"title", asked["title"].toString().left(120)}, {"line", line}, {"rows", rows}, {"low", low}, {"high", high}};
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

int t64::extensionWorker(int argc, char **argv) {
    const QCoreApplication app(argc, argv);
    QFile in, out;
    if (!in.open(stdin, QIODevice::ReadOnly) || !out.open(stdout, QIODevice::WriteOnly))
        return 1;
    const auto task = QJsonDocument::fromJson(in.readAll()).object();
    // Un seul appel peut réserver des gigaoctets sans repasser par le script : seul un autre fil
    // voit la mémoire monter, et finir le processus la rend toute.
    std::thread([] {
        const size_t start = memoryUsed();
        for (;;) {
            if (memoryUsed() > start + largest)
                std::_Exit(tooLarge);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }).detach();
    const auto answer = runScript(task["script"].toString().toUtf8(), task["game"].toObject().toVariantMap(), std::make_shared<Running>());
    out.write(QJsonDocument(QJsonObject::fromVariantMap(answer)).toJson(QJsonDocument::Compact));
    out.close();
    std::fflush(stdout);
    std::_Exit(0); // le fil de garde tourne encore : rien à démonter
}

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
                            {"games", std::clamp(about["games"].toInt(), 0, 1000)},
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
    int wanted = 0;
    for (const auto &row : extensions())
        if (row.toMap()["id"].toString() == id) {
            script = readSmall(extensionsFolder() + "/" + id + "/main.js");
            wanted = row.toMap()["games"].toInt();
        }
    if (script.isEmpty() || trainingActive()) {
        emit message(tr("Cette extension ne peut pas être lancée."), true);
        return;
    }
    if (!wanted)
        return launchExtension(id, script, {});
    // « games » dans extension.json : les parties de la liste de la bibliothèque, avec ses filtres.
    extensionRunning_ = true;
    emit extensionsChanged();
    auto filters = advancedFilters_;
    filters.remove("cursor");
    filters.remove("offset");
    filters["limit"] = wanted;
    const auto position = positionFilter_ ? QString::fromStdString(game_.nodes[size_t(node_)].fen) : QString();
    readSheet(17, [=, query = query_, result = resultFilter_, favorite = favoritesOnly_, trash = trashFilter_](t64::Database &db) {
        return QVariantMap{{"games", db.search(query, result, favorite, position, trash, filters)}};
    }, [this, id, script](const QVariantMap &found) {
        extensionRunning_ = false;
        if (const auto why = found["reason"].toString(); !why.isEmpty()) {
            emit extensionsChanged();
            emit message(uiText(why), true);
            return;
        }
        launchExtension(id, script, found["games"].toList());
    });
}

void Controller::launchExtension(const QString &id, const QByteArray &script, const QVariantList &games) {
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
                           {"legal", legal},
                           {"games", games}};
    extensionRunning_ = true;
    emit extensionsChanged();
    const auto deliver = [this, id, line, node = node_, hash = game_.nodes[size_t(node_)].hash, count = game_.nodes.size()](const QVariantMap &result) {
        extensionRunning_ = false;
        emit extensionsChanged();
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
        const auto text = result["text"].toString().left(100000);
        if (const auto chart = chartOf(result["chart"].toMap()); !text.isEmpty() || !chart.isEmpty())
            emit extensionAnswered(id, text, chart);
    };
#ifdef Q_OS_ANDROID
    const auto running = std::make_shared<Running>();
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    QTimer::singleShot(longest, watcher, [running] {
        const std::lock_guard guard(running->lock);
        running->stop = true;
        if (running->engine)
            running->engine->setInterrupted(true);
    });
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [watcher, deliver] {
        watcher->deleteLater();
        deliver(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run(runScript, script, game, running));
#else
    auto *process = new QProcess(this);
    const auto end = [process, deliver](const QVariantMap &result) {
        process->disconnect();
        process->deleteLater();
        deliver(result);
    };
    connect(process, &QProcess::finished, this, [this, process, end](int code, QProcess::ExitStatus status) {
        const auto answer = process->readAllStandardOutput();
        if (status == QProcess::NormalExit && code == 0 && answer.size() < 16 * 1024 * 1024)
            end(QJsonDocument::fromJson(answer).object().toVariantMap());
        else
            end({{"error", code == tooLarge ? tr("plus de 400 Mio de mémoire") : tr("le script s’est arrêté net")}});
    });
    connect(process, &QProcess::errorOccurred, this, [this, end](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            end({{"error", tr("le script s’est arrêté net")}});
    });
    QTimer::singleShot(longest, process, [process, end] {
        process->disconnect();
        process->kill();
        end({{"error", QString()}});
    });
    process->start(QCoreApplication::applicationFilePath(), {t64::extensionFlag});
    process->write(QJsonDocument(QJsonObject{{"script", QString::fromUtf8(script)}, {"game", QJsonObject::fromVariantMap(game)}})
                       .toJson(QJsonDocument::Compact));
    process->closeWriteChannel();
#endif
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
