// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sync_data.h"
#include "annotations.h"
#include "database.h"
#include <QBuffer>
#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QSet>
#include <QTemporaryDir>

namespace t64 {
namespace {
QByteArray json(const QVariant &value) { return QJsonDocument::fromVariant(value).toJson(QJsonDocument::Compact); }
QVariant parsed(const QByteArray &bytes) { return QJsonDocument::fromJson(bytes).toVariant(); }

// Deux comptes sont le même par leur site et leur pseudo ; profils et dispositions, par leur nom.
QString keyOf(const QVariantMap &row) {
    return (row.contains("site") ? row["site"].toString() + "/" + row["user"].toString() : row["name"].toString()).toLower();
}
// L'élément local garde la main, l'autre comble.
QVariantList unite(QVariantList rows, const QVariantList &remote) {
    QSet<QString> known;
    for (const auto &row : rows)
        known.insert(keyOf(row.toMap()));
    for (const auto &row : remote)
        if (!known.contains(keyOf(row.toMap())))
            rows << row;
    return rows;
}
} // namespace

const QStringList &syncedPreferences() {
    static const QStringList list{
        "fontFamily",  "fontScale",        "uiScale",    "sidebarCompact", "highContrast",      "reduceMotion",
        "lightTheme",  "pieceStyle",       "boardLight", "boardDark",      "boardHighlight",    "backgroundColor",
        "accentColor", "coordinates",      "legalMoves", "lastMove",       "engineArrows", "enginePaths", "boardPortraits",     "showHanging",
        "showAttacks", "assistedAnalysis", "sounds",     "soundVolume",    "notebookLayout",    "figurines",
        "language",    "multiPV",          "dailyGoal",  "dockLayout",     "analysisPanelRatio", "announceMoves"};
    return list;
}

QVariantMap uniteSettings(QVariantMap local, const QVariantMap &remote) {
    for (const auto &key : syncedPreferences())
        if (remote.contains(key))
            local[key] = remote[key];
    for (const auto *key : {"profiles", "layouts", "onlineAccounts"})
        local[key] = unite(local[key].toList(), remote[key].toList());
    return local;
}

qint64 syncStamp(const SyncFiles &files, QString *device) {
    const auto manifest = parsed(files.value("manifest.json")).toMap();
    if (device)
        *device = manifest["device"].toString();
    return manifest["stamp"].toLongLong();
}

QVariantMap mergeSync(Database &db, const QString &data, const SyncFiles &files) {
    int repertoires = 0, studies = 0;
    for (const auto &row : parsed(files.value("repertoires.json")).toList()) {
        const auto r = row.toMap();
        qint64 id = 0;
        for (const auto &mine : db.repertoires())
            if (mine.toMap()["name"] == r["name"] &&
                mine.toMap()["white"].toBool() == r["white"].toBool())
                id = mine.toMap()["id"].toLongLong();
        if (!id)
            id = db.createRepertoire(r["name"].toString(), r["white"].toBool(), Game());
        db.importRepertoirePgn(id, files.value(r["file"].toString()));
        db.setTags("repertoires", id, r["tags"].toStringList());
        ++repertoires;
    }
    QTemporaryDir temp;
    for (const auto &row : parsed(files.value("studies.json")).toList()) {
        const auto st = row.toMap();
        QFile pgn(temp.filePath("study.pgn"));
        if (!pgn.open(QIODevice::WriteOnly) ||
            pgn.write(files.value(st["file"].toString())) < 0)
            continue;
        pgn.close();
        db.importPgnFile(pgn.fileName(), {},
                         {{"id", st["slug"]},
                          {"title", st["title"]},
                          {"kind", st["kind"]},
                          {"purpose", st["purpose"]},
                          {"collection", st["title"]}});
        for (const auto &mine : db.sources())
            if (mine.toMap()["slug"] == st["slug"])
                db.setTags("sources", mine.toMap()["id"].toLongLong(),
                           mine.toMap()["tags"].toStringList() + st["tags"].toStringList());
        ++studies;
    }
    const int annotated = Annotations::merge(data, parsed(files.value("annotations.json")).toMap());
    return {{"applied", true},
            {"remote", parsed(files.value("settings.json")).toMap()},
            {"repertoires", repertoires},
            {"studies", studies},
            {"annotated", annotated}};
}

SyncFiles gatherSync(Database &db, const QString &data, const QString &device, const QVariantMap &local,
                     const QVariantMap &remote) {
    SyncFiles files;
    QVariantList repertoires, studies;
    int n = 0;
    for (const auto &row : db.repertoires()) {
        const auto r = row.toMap();
        const auto file = QString("repertoires/%1.pgn").arg(++n);
        files.insert(file,
                     QByteArray::fromStdString(db.exportRepertoire(r["id"].toLongLong()).pgn()));
        repertoires << QVariantMap{
            {"file", file}, {"name", r["name"]}, {"white", r["white"]}, {"tags", r["tags"]}};
    }
    n = 0;
    for (const auto &row : db.sources()) {
        const auto st = row.toMap();
        if (st["kind"] != "study" && st["kind"] != "import")
            continue;
        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly);
        db.exportSource(buffer, st["id"].toLongLong());
        const auto file = QString("studies/%1.pgn").arg(++n);
        files.insert(file, buffer.data());
        studies << QVariantMap{
            {"file", file},       {"slug", st["slug"]},       {"title", st["title"]},
            {"kind", st["kind"]}, {"purpose", st["purpose"]}, {"tags", st["tags"]}};
    }
    files.insert("repertoires.json", json(repertoires));
    files.insert("studies.json", json(studies));
    files.insert("annotations.json", json(Annotations::collect(data)));
    files.insert("settings.json", json(uniteSettings(local, remote)));
    files.insert("manifest.json",
                 json(QVariantMap{{"format", 1}, {"device", device}, {"stamp", QDateTime::currentMSecsSinceEpoch()}}));
    return files;
}
} // namespace t64
