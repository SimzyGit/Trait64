// SPDX-License-Identifier: AGPL-3.0-or-later
#include "annotations.h"
#include "require.h"
#include <QColor>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopeGuard>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <algorithm>
#include <functional>
#include <set>

namespace t64 {
namespace {
constexpr int kMost = 20000, kSteps = 100;

// Le début, la fin et la taille suffisent à reconnaître un livre sans le lire en entier.
QString fingerprint(const QString &book) {
    QFile file(book);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    constexpr qint64 part = 256 * 1024;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(QByteArray::number(file.size()));
    hash.addData(file.read(part));
    if (file.size() > 2 * part && file.seek(file.size() - part))
        hash.addData(file.read(part));
    return QString::fromLatin1(hash.result().toHex().left(40));
}
// Des nombres entre 0 et 1, par groupes entiers ; le reste est abandonné.
QVariantList fractions(const QVariant &value, qsizetype group, qsizetype most) {
    QVariantList out;
    for (const auto &v : value.toList()) {
        const double x = v.toDouble();
        if (out.size() >= most || !(x >= -.01 && x <= 1.01))
            break;
        out << std::clamp(x, 0., 1.);
    }
    while (out.size() % group)
        out.removeLast();
    return out;
}
QVariantMap clean(int page, const QVariantMap &wanted) {
    const auto kind = wanted["kind"].toString();
    const QColor color(wanted["color"].toString());
    QVariantMap row{{"page", page}, {"kind", kind}, {"color", (color.isValid() ? color : QColor("#f6d743")).name()}};
    if (kind == "pen") {
        const auto points = fractions(wanted["points"], 2, 8000);
        if (points.size() < 4)
            return {};
        row["points"] = points;
    } else if (kind == "highlight" || kind == "underline" || kind == "note") {
        QVariantList boxes;
        for (const auto &box : wanted["boxes"].toList())
            if (const auto sides = fractions(box, 4, 4); sides.size() == 4 && boxes.size() < 400)
                boxes << QVariant(sides);
        if (boxes.isEmpty())
            return {};
        row["boxes"] = boxes;
    } else
        return {};
    if (const auto quote = wanted["quote"].toString().simplified().left(2000); !quote.isEmpty())
        row["quote"] = quote;
    if (const auto text = wanted["text"].toString().left(20000); !text.isEmpty())
        row["text"] = text;
    return row;
}
} // namespace

void Annotations::open(const QString &folder, const QString &book) {
    close();
    const auto key = fingerprint(book);
    if (key.isEmpty())
        return;
    file_ = folder + "/annotations/" + key + ".json";
    QFile file(file_);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const auto document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject()) {
        // Abîmé : mis de côté, sinon la prochaine note l'effacerait.
        file.rename(file_ + ".unreadable-" + QString::number(QDateTime::currentMSecsSinceEpoch()));
        return;
    }
    const auto stored = document.object()["annotations"].toArray().toVariantList();
    for (const auto &value : stored.mid(0, kMost)) {
        const auto row = value.toMap();
        if (auto kept = clean(std::max(0, row["page"].toInt()), row); !kept.isEmpty()) {
            kept["id"] = next_++;
            rows_ << kept;
        }
    }
}
void Annotations::close() {
    file_.clear();
    rows_.clear();
    past_.clear();
    next_ = 1;
}
QVariantList Annotations::onPage(int page) const {
    QVariantList out;
    std::copy_if(rows_.begin(), rows_.end(), std::back_inserter(out),
                 [&](const QVariant &row) { return row.toMap()["page"].toInt() == page; });
    return out;
}
std::vector<int> Annotations::pages() const {
    std::set<int> found;
    for (const auto &row : rows_)
        found.insert(row.toMap()["page"].toInt());
    return {found.begin(), found.end()};
}
void Annotations::save() const {
    require(!file_.isEmpty(), "Aucun livre ouvert.");
    QDir().mkpath(file_.section('/', 0, -2));
    QSaveFile out(file_);
    const auto bytes = QJsonDocument(QJsonObject{{"version", 1}, {"annotations", QJsonArray::fromVariantList(rows_)}})
                           .toJson(QJsonDocument::Compact);
    require(out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit(),
            "Les annotations n’ont pas pu être enregistrées : " + out.errorString());
}
void Annotations::change(QVariantList rows) {
    // L'écran ne montre que ce qui est sur le disque.
    std::swap(rows_, rows);
    try {
        save();
    } catch (...) {
        rows_ = std::move(rows);
        throw;
    }
    past_.push_back(std::move(rows));
    if (past_.size() > kSteps)
        past_.erase(past_.begin());
}
int Annotations::add(int page, const QVariantMap &wanted) {
    auto row = clean(page, wanted);
    if (row.isEmpty() || page < 0 || rows_.size() >= kMost)
        return 0;
    row["id"] = next_;
    auto rows = rows_;
    // Dans l'ordre du livre ; à page égale, dans celui où on les pose.
    const auto place = std::upper_bound(rows.begin(), rows.end(), page,
                                        [](int p, const QVariant &other) { return p < other.toMap()["page"].toInt(); });
    rows.insert(place, row);
    change(std::move(rows));
    return next_++;
}
int Annotations::remove(int id) {
    auto rows = rows_;
    const auto found = std::find_if(rows.begin(), rows.end(), [&](const QVariant &row) { return row.toMap()["id"].toInt() == id; });
    if (found == rows.end())
        return -1;
    const int page = found->toMap()["page"].toInt();
    rows.erase(found);
    change(std::move(rows));
    return page;
}
int Annotations::edit(int id, const QString &text) {
    auto rows = rows_;
    for (auto &value : rows) {
        auto row = value.toMap();
        if (row["id"].toInt() != id)
            continue;
        if (row["text"].toString() != text) {
            row["text"] = text.left(20000);
            value = row;
            change(std::move(rows));
        }
        return row["page"].toInt();
    }
    return -1;
}
bool Annotations::undo() {
    if (past_.empty())
        return false;
    std::swap(rows_, past_.back());
    try {
        save();
    } catch (...) {
        std::swap(rows_, past_.back());
        throw;
    }
    past_.pop_back();
    return true;
}
QVariantMap Annotations::collect(const QString &folder) {
    QVariantMap books;
    for (const auto &info : QDir(folder + "/annotations").entryInfoList({"*.json"}, QDir::Files)) {
        QFile file(info.filePath());
        if (file.open(QIODevice::ReadOnly))
            books[info.fileName()] = QVariantMap{{"content", QString::fromUtf8(file.readAll())},
                                                 {"modified", info.lastModified().toMSecsSinceEpoch()}};
    }
    return books;
}
int Annotations::merge(const QString &folder, const QVariantMap &books) {
    static const QRegularExpression name("^[0-9a-f]{40}\\.json$"); // rien d'autre ne sort du paquet
    int received = 0;
    for (auto it = books.cbegin(); it != books.cend(); ++it) {
        const auto book = it->toMap();
        const auto content = book["content"].toString().toUtf8();
        const auto modified = QDateTime::fromMSecsSinceEpoch(book["modified"].toLongLong());
        const QFileInfo mine(folder + "/annotations/" + it.key());
        if (!name.match(it.key()).hasMatch() || (mine.exists() && mine.lastModified() >= modified) ||
            !QJsonDocument::fromJson(content).isObject())
            continue;
        QDir().mkpath(mine.path());
        QSaveFile out(mine.filePath());
        require(out.open(QIODevice::WriteOnly) && out.write(content) == content.size() && out.commit(), out.errorString());
        // Sa date le suit : sans elle, les deux appareils se renverraient le même fichier.
        if (QFile file(mine.filePath()); file.open(QIODevice::ReadWrite))
            file.setFileTime(modified, QFileDevice::FileModificationTime);
        ++received;
    }
    return received;
}
namespace {
// Une connexion à part : ouvrir la sauvegarde comme une bibliothèque la mettrait à niveau.
void onFile(const QString &file, const std::function<void(QSqlQuery &)> &work) {
    const auto name = "annotations-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto release = qScopeGuard([&] { QSqlDatabase::removeDatabase(name); });
    auto db = QSqlDatabase::addDatabase("QSQLITE", name);
    db.setDatabaseName(file);
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=5000");
    require(db.open(), db.lastError().text());
    QSqlQuery q(db);
    work(q);
}
} // namespace
void Annotations::enclose(const QString &library, const QString &folder) {
    const auto books = collect(folder);
    if (books.isEmpty())
        return;
    onFile(library, [&](QSqlQuery &q) {
        require(q.exec("CREATE TABLE IF NOT EXISTS kept_annotations(books TEXT NOT NULL)") &&
                    q.exec("DELETE FROM kept_annotations") && q.prepare("INSERT INTO kept_annotations VALUES(?)"),
                q.lastError().text());
        q.addBindValue(QString::fromUtf8(QJsonDocument::fromVariant(books).toJson(QJsonDocument::Compact)));
        require(q.exec(), q.lastError().text());
        q.finish();
        // Dans le fichier lui-même : si la liste des sauvegardes l'ouvre au même instant, elles
        // resteraient dans le journal à côté, que la restauration ne copie pas.
        q.exec("PRAGMA wal_checkpoint(TRUNCATE)");
    });
}
int Annotations::unpack(const QString &library, const QString &folder, bool replace) {
    QVariantMap books;
    onFile(library, [&](QSqlQuery &q) {
        if (!q.exec("SELECT books FROM kept_annotations") || !q.next())
            return; // une sauvegarde d'avant, ou sans livre annoté
        books = QJsonDocument::fromJson(q.value(0).toString().toUtf8()).toVariant().toMap();
        q.finish();
        q.exec("DROP TABLE kept_annotations");
    });
    if (replace)
        for (auto &book : books) {
            auto row = book.toMap();
            row["modified"] = QDateTime::currentMSecsSinceEpoch();
            book = row;
        }
    return merge(folder, books);
}
void Annotations::paint(QPainter &painter, int page, QSize sheet) const {
    const double w = sheet.width(), h = sheet.height();
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    int number = 0;
    for (const auto &value : onPage(page)) {
        const auto row = value.toMap();
        const auto kind = row["kind"].toString();
        const QColor color(row["color"].toString());
        if (kind == "pen") {
            const auto points = row["points"].toList();
            QPainterPath path(QPointF(points[0].toDouble() * w, points[1].toDouble() * h));
            for (qsizetype i = 2; i + 1 < points.size(); i += 2)
                path.lineTo(points[i].toDouble() * w, points[i + 1].toDouble() * h);
            painter.setPen(QPen(color, w * .003, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(path);
        }
        const auto boxes = row["boxes"].toList();
        for (const auto &one : boxes) {
            const auto b = one.toList();
            const QRectF box(b[0].toDouble() * w, b[1].toDouble() * h, b[2].toDouble() * w, b[3].toDouble() * h);
            // Multiplié, comme un vrai surligneur : l'encre reste noire.
            painter.setCompositionMode(kind == "highlight" ? QPainter::CompositionMode_Multiply : QPainter::CompositionMode_SourceOver);
            if (kind == "highlight")
                painter.fillRect(box, color);
            else if (kind == "underline")
                painter.fillRect(QRectF(box.x(), box.bottom(), box.width(), h * .0016), color);
        }
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        // Le texte d'une note est rappelé en fin de document, sous ce numéro.
        if (!row["text"].toString().isEmpty()) {
            const auto b = boxes.value(0).toList();
            const double side = w * .024;
            const QRectF dot(b.value(0).toDouble() * w - (kind == "note" ? 0 : side * 1.1), b.value(1).toDouble() * h, side, side);
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            painter.drawEllipse(dot);
            auto font = painter.font();
            font.setPixelSize(int(side * .65));
            painter.setFont(font);
            painter.setPen(Qt::black);
            painter.drawText(dot, Qt::AlignCenter, QString::number(++number));
        }
    }
    painter.restore();
}
} // namespace t64
