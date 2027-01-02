// SPDX-License-Identifier: AGPL-3.0-or-later
#include "book_reader.h"
#include "bookfile.h"
#include "diagram_reader.h"
#include "require.h"
#include "scanned.h"
#include <QClipboard>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImageReader>
#include <QMutex>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QAbstractTextDocumentLayout>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QtConcurrentRun>
#include <map>
#ifdef T64_HAVE_PDF
#include <QPdfBookmarkModel>
#include <QPdfDocument>
#include <QPdfSelection>
#endif

namespace t64 {
namespace {
constexpr int kRecent = 12;

QByteArray magicOf(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.read(5) : QByteArray();
}
// Le texte d'une page comme le lit l'analyse des coups, et l'octet d'un caractère donné : les
// fins de ligne deviennent des espaces, la césure en fin de ligne disparaît.
std::string plain(const QString &text, int position = -1, size_t *at = nullptr) {
    QString out;
    out.reserve(text.size());
    for (int i = 0; i < text.size(); ++i) {
        if (i == position && at)
            *at = size_t(QStringView(out).toUtf8().size());
        const auto c = text[i];
        if (c == QChar(0x2) || c == QChar(0xFFFE) || c == QChar(0xAD))
            continue;
        out += c == '\r' || c == '\n' || c == QChar(0x2028) || c == QChar(0x2029) || c == QChar(0xFFFC) ? QChar(' ') : c;
    }
    return out.toStdString();
}
// « Trait aux Noirs », dans les langues où s'écrivent la plupart des livres.
bool blackToMove(const QString &around) {
    static const QRegularExpression words(
        "trait aux noirs|(les )?noirs (jouent|gagnent|matent|font nulle)|black (to (move|play)|moves|wins|mates)|"
        "schwarz (am zug|zieht|gewinnt)|juegan (las )?negras|negras juegan|muove il nero|il nero muove|"
        "zwart (aan zet|speelt)|jogam as (negras|pretas)|ход ч[её]рных",
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    return words.match(around.simplified()).hasMatch();
}
// Le trait et la solution d'un diagramme, cherchés dans le texte qui le suit. Une légende qui
// donne le trait aux Noirs l'emporte sur une suite des Blancs trouvée plus loin.
void solve(QString &diagram, PrintedMove &solution, const QString &after, const QString &caption) {
    const bool black = blackToMove(caption);
    solution = solutionOf(diagram.section(' ', 0, 0).toStdString(), plain(after));
    if (solution.node >= 0 && black && solution.game.boardAt(0).sideToMove() == chess::Color::WHITE)
        solution = {};
    if (solution.node >= 0)
        diagram = QString::fromStdString(solution.game.nodes[0].fen);
    else if (black)
        diagram.replace(" w ", " b ");
}
} // namespace

// Le livre ouvert. Un PDF se dessine et se lit depuis plusieurs fils : chaque appel prend le
// verrou, le temps d'une page.
class BookFile {
  public:
    QString title;
    int serial = 0;
    bool pdf = false;
    std::vector<QString> pages;  // texte enrichi, hors PDF
    std::vector<double> ratios;  // PDF
    std::unique_ptr<QTemporaryDir> images; // celles d'un EPUB, effacées avec lui

    int count() const { return int(pdf ? ratios.size() : pages.size()); }
#ifdef T64_HAVE_PDF
    QPdfDocument document;
    QMutex mutex;
    std::vector<QString> texts; // lus à la demande, puis gardés
    std::vector<char> known;
    std::map<int, ScannedPage> scans; // les pages sans texte, lues par Tesseract

    // Une page scannée se lit une fois, hors du verrou : le livre reste feuilletable.
    bool scan(int page) {
        if (page < 0 || page >= count() || !text(page).trimmed().isEmpty())
            return false;
        {
            const QMutexLocker lock(&mutex);
            if (scans.contains(page))
                return false;
        }
        auto read = readScannedPage(render(page, 2200));
        const QMutexLocker lock(&mutex);
        texts[size_t(page)] = read.text;
        scans.emplace(page, std::move(read));
        return true;
    }
    const ScannedPage *scanned(int page) const {
        const auto found = scans.find(page);
        return found == scans.end() ? nullptr : &found->second;
    }

    QImage render(int page, int width) {
        if (page < 0 || page >= count())
            return {};
        width = std::clamp(width, 64, 4096);
        const QSize size(width, std::clamp(qRound(width * ratios[size_t(page)]), 1, 8192));
        QMutexLocker lock(&mutex);
        QImage drawn = document.render(page, size);
        lock.unlock();
        // Une page n'a pas de fond : elle se pose sur du papier blanc.
        QImage sheet(size, QImage::Format_RGB32);
        sheet.fill(Qt::white);
        QPainter(&sheet).drawImage(0, 0, drawn);
        return sheet;
    }
    QString text(int page) {
        if (page < 0 || page >= count())
            return {};
        const QMutexLocker lock(&mutex);
        if (!known[size_t(page)]) {
            texts[size_t(page)] = document.getAllText(page).text();
            known[size_t(page)] = 1;
        }
        return texts[size_t(page)];
    }
    // Le caractère sous ce point, en points de la page ; -1 dans une marge ou une image.
    int characterAt(int page, QPointF at) {
        const QMutexLocker lock(&mutex);
        if (const auto *scan = scanned(page)) {
            const auto size = document.pagePointSize(page);
            return scan->characterAt({at.x() / size.width(), at.y() / size.height()});
        }
        for (const double reach : {2.0, 5.0, 9.0}) {
            const auto near = document.getSelection(page, at - QPointF(reach, 0), at + QPointF(reach, 0));
            if (near.isValid() && near.endIndex() - near.startIndex() < 12 &&
                near.boundingRectangle().adjusted(-4, -4, 4, 4).contains(at))
                return (near.startIndex() + near.endIndex()) / 2;
        }
        return -1;
    }
    // Le premier caractère sous cette hauteur, dans la largeur donnée.
    int characterBelow(int page, const QRectF &box) {
        const auto size = [&] {
            const QMutexLocker lock(&mutex);
            return document.pagePointSize(page);
        }();
        if (const auto *scan = scanned(page))
            return scan->characterBelow({box.x() / size.width(), box.y() / size.height(), box.width() / size.width(),
                                         box.height() / size.height()});
        for (double y = box.bottom() + 4; y < size.height(); y += 6)
            for (double x = box.left() + 4; x < box.right(); x += box.width() / 6)
                if (const int found = characterAt(page, {x, y}); found >= 0)
                    return found;
        return -1;
    }
    // Le texte entre deux points de la page, et ses lignes en fractions.
    QVariantMap between(int page, QPointF from, QPointF to) {
        const QMutexLocker lock(&mutex);
        const auto size = document.pagePointSize(page);
        if (size.isEmpty())
            return {};
        QVariantList boxes;
        const auto keep = [&](const QRectF &box) {
            if (!box.isEmpty())
                boxes << QVariant(QVariantList{box.x(), box.y(), box.width(), box.height()});
        };
        if (const auto *scan = scanned(page)) {
            const int a = scan->characterAt(from), b = scan->characterAt(to);
            if (a < 0 || b < 0)
                return {};
            const int start = std::min(a, b), length = std::abs(a - b) + 1;
            keep(scan->boundsOf(start, length));
            return {{"text", texts[size_t(page)].mid(start, length)}, {"boxes", boxes}};
        }
        const auto points = [&](QPointF p) { return QPointF(p.x() * size.width(), p.y() * size.height()); };
        const auto chosen = document.getSelection(page, points(from), points(to));
        if (!chosen.isValid())
            return {};
        // Pdfium rend une boîte par lettre : celles d'une même ligne n'en font qu'une, sinon le
        // surlignage est une rangée de dents.
        QRectF line;
        const auto close = [&] { keep({line.x() / size.width(), line.y() / size.height(), line.width() / size.width(), line.height() / size.height()}); };
        for (const auto &polygon : chosen.bounds()) {
            const auto box = polygon.boundingRect();
            if (box.isEmpty())
                continue;
            const bool same = !line.isEmpty() && std::min(line.bottom(), box.bottom()) > std::max(line.top(), box.top()) &&
                              box.x() >= line.x() && box.x() - line.right() < 3 * line.height();
            if (!same && !line.isEmpty())
                close();
            line = same ? line.united(box) : box;
        }
        close();
        return {{"text", QString::fromStdString(plain(chosen.text()))}, {"boxes", boxes}};
    }
    QVariantList outline() {
        QPdfBookmarkModel model;
        model.setDocument(&document);
        QVariantList out;
        const std::function<void(const QModelIndex &, int)> walk = [&](const QModelIndex &parent, int level) {
            for (int row = 0; row < model.rowCount(parent) && out.size() < 5000 && level < 8; ++row) {
                const auto index = model.index(row, 0, parent);
                out << QVariantMap{{"title", index.data(int(QPdfBookmarkModel::Role::Title)).toString().simplified()},
                                   {"page", index.data(int(QPdfBookmarkModel::Role::Page))},
                                   {"level", level}};
                walk(index, level + 1);
            }
        };
        walk({}, 0);
        return out;
    }
    QRectF boundsOf(int page, int start, int length) {
        const QMutexLocker lock(&mutex);
        if (const auto *scan = scanned(page))
            return scan->boundsOf(start, length);
        const auto size = document.pagePointSize(page);
        const auto box = document.getSelectionAtIndex(page, start, length).boundingRectangle();
        return size.isEmpty() ? QRectF()
                              : QRectF(box.x() / size.width(), box.y() / size.height(), box.width() / size.width(),
                                       box.height() / size.height());
    }
#endif
};
struct BookShelf {
    QMutex mutex;
    std::shared_ptr<BookFile> file;
    QImage screen;
    std::shared_ptr<BookFile> current() {
        const QMutexLocker lock(&mutex);
        return file;
    }
};

namespace {
class PageProvider final : public QQuickImageProvider {
  public:
    explicit PageProvider(std::shared_ptr<BookShelf> shelf)
        : QQuickImageProvider(Image, ForceAsynchronousImageLoading), shelf_(std::move(shelf)) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &wanted) override {
        QImage image;
        if (id.startsWith("screen/")) {
            const QMutexLocker lock(&shelf_->mutex);
            image = shelf_->screen;
        }
#ifdef T64_HAVE_PDF
        const auto file = shelf_->current();
        if (file && file->pdf && id.section('/', 0, 0).toInt() == file->serial)
            image = file->render(id.section('/', 1, 1).toInt(), wanted.width() > 0 ? wanted.width() : 800);
#else
        Q_UNUSED(id) Q_UNUSED(wanted)
#endif
        if (image.isNull()) {
            image = QImage(1, 1, QImage::Format_RGB32);
            image.fill(Qt::white);
        }
        *size = image.size();
        return image;
    }

  private:
    std::shared_ptr<BookShelf> shelf_;
};
} // namespace

BookReader::BookReader(const QString &folder, QObject *parent)
    : QObject(parent), shelf_(std::make_shared<BookShelf>()), folder_(folder) {
    connect(&opening_, &QFutureWatcher<Opened>::finished, this, [this] {
        emit busyChanged();
        const auto opened = opening_.result();
        if (!opened.file) {
            forget(opened.path);
            emit message(opened.error, true);
            return;
        }
        opened.file->serial = ++serial_;
        {
            const QMutexLocker lock(&shelf_->mutex);
            shelf_->file = opened.file;
        }
        path_ = opened.path;
        placement_.clear();
        notes_.open(folder_, path_);
        outline_.clear();
#ifdef T64_HAVE_PDF
        if (opened.file->pdf)
            outline_ = opened.file->outline();
#endif
        int page = 0;
        for (const auto &row : recent())
            if (row.toMap()["path"] == path_)
                page = row.toMap()["page"].toInt();
        if (const int asked = std::exchange(wanted_, -1); asked >= 0)
            page = asked;
        page = std::clamp(page, 0, std::max(0, opened.file->count() - 1));
        book_ = {{"title", opened.file->title}, {"pages", opened.file->count()}, {"pdf", opened.file->pdf},
                 {"page", page},                {"serial", serial_}};
        emit bookChanged();
        emit annotationsChanged();
        remember(page);
    });
    connect(&seeking_, &QFutureWatcher<Found>::finished, this, &BookReader::showFound);
    connect(&exporting_, &QFutureWatcher<QString>::finished, this, [this] {
        emit busyChanged();
        const auto error = exporting_.result();
        emit message(error.isEmpty() ? QStringLiteral("Pages annotées enregistrées en PDF.") : error, !error.isEmpty());
    });
    connect(&searching_, &QFutureWatcher<QVariantList>::finished, this, [this] { emit searched(searching_.result()); });
}
BookReader::~BookReader() {
    // Les travaux tiennent le livre par un pointeur partagé, mais écrivent dans ces témoins.
    opening_.waitForFinished();
    seeking_.waitForFinished();
    searching_.waitForFinished();
    exporting_.waitForFinished();
}
void BookReader::attach(QQmlEngine *engine, const BookReader &reader) {
    engine->addImageProvider("book", new PageProvider(reader.shelf_));
}

QVariantList BookReader::recent() const {
    return QSettings(folder_ + "/books.ini", QSettings::IniFormat).value("recent").toList();
}
void BookReader::forget(const QString &path) {
    QVariantList rows;
    for (const auto &row : recent())
        if (row.toMap()["path"] != path)
            rows << row;
    QSettings(folder_ + "/books.ini", QSettings::IniFormat).setValue("recent", rows);
    emit recentChanged();
}
void BookReader::moved(const QString &from, const QString &to) {
    const auto followed = [&](const QString &path) {
        return path == from ? to : path.startsWith(from + '/') ? to + path.mid(from.size()) : path;
    };
    QVariantList rows;
    for (const auto &row : recent()) {
        auto book = row.toMap();
        book["path"] = followed(book["path"].toString());
        rows << book;
    }
    path_ = followed(path_);
    QSettings(folder_ + "/books.ini", QSettings::IniFormat).setValue("recent", rows);
    emit recentChanged();
}
void BookReader::remember(int page) {
    if (path_.isEmpty() || book_.isEmpty())
        return;
    book_["page"] = page;
    QVariantList rows{QVariantMap{{"path", path_}, {"title", book_["title"]}, {"page", page}, {"pages", book_["pages"]}}};
    for (const auto &row : recent())
        if (row.toMap()["path"] != path_ && rows.size() < kRecent)
            rows << row;
    QSettings(folder_ + "/books.ini", QSettings::IniFormat).setValue("recent", rows);
    emit recentChanged();
}

void BookReader::holdScreen(const QImage &image) {
    const QMutexLocker lock(&shelf_->mutex);
    shelf_->screen = image;
}
QImage BookReader::heldScreen() const {
    const QMutexLocker lock(&shelf_->mutex);
    return shelf_->screen;
}
void BookReader::openAt(const QString &path, int page) {
    if (opening_.isRunning())
        return;
    wanted_ = page;
    open(path);
}
void BookReader::open(const QString &path) {
    if (path.isEmpty() || opening_.isRunning())
        return;
    opening_.setFuture(QtConcurrent::run([path]() -> Opened {
        try {
            auto file = std::make_shared<BookFile>();
            const QFileInfo info(path);
            file->title = info.completeBaseName();
            const auto magic = magicOf(path);
            if (magic.isEmpty())
                throw std::runtime_error("Livre introuvable ou illisible.");
#ifdef T64_HAVE_PDF
            if (magic.startsWith("%PDF")) {
                file->pdf = true;
                using Error = QPdfDocument::Error;
                if (const auto error = file->document.load(path); error != Error::None)
                    throw std::runtime_error(error == Error::IncorrectPassword
                                                 ? "Ce PDF est protégé par un mot de passe."
                                                 : "Ce PDF est endommagé ou n’est pas pris en charge.");
                if (const auto name = file->document.metaData(QPdfDocument::MetaDataField::Title).toString().simplified();
                    name.size() > 3 && !name.contains('\\') && !name.contains('/'))
                    file->title = name;
                const int pages = file->document.pageCount();
                for (int page = 0; page < pages; ++page) {
                    const auto size = file->document.pagePointSize(page);
                    file->ratios.push_back(size.isEmpty() ? 1.4142 : std::clamp(size.height() / size.width(), .1, 10.));
                }
                file->texts.resize(size_t(pages));
                file->known.resize(size_t(pages), 0);
                // Créé dans ce fil, il vivra dans celui de l'interface.
                file->document.moveToThread(QCoreApplication::instance()->thread());
            }
#endif
            if (!file->pdf) {
                file->images = std::make_unique<QTemporaryDir>();
                file->pages = bookPages(path, file->images->path());
            }
            if (!file->count())
                throw std::runtime_error("Ce livre n’a aucune page.");
            return {file, path, {}};
        } catch (const std::exception &e) {
            return {nullptr, path, QString::fromUtf8(e.what())};
        }
    }));
    emit busyChanged();
}
void BookReader::close() {
    {
        const QMutexLocker lock(&shelf_->mutex);
        shelf_->file.reset();
    }
    path_.clear();
    book_.clear();
    outline_.clear();
    notes_.close();
    emit bookChanged();
    emit annotationsChanged();
}
double BookReader::ratio(int page) const {
    const auto file = shelf_->current();
    return file && page >= 0 && size_t(page) < file->ratios.size() ? file->ratios[size_t(page)] : 1.4142;
}
QString BookReader::html(int page) const {
    const auto file = shelf_->current();
    return file && page >= 0 && size_t(page) < file->pages.size() ? file->pages[size_t(page)] : QString();
}

void BookReader::seek(std::function<Found()> work) {
    if (seeking_.isRunning())
        return; // un double clic, ou un doigt pressé
    seeking_.setFuture(QtConcurrent::run(std::move(work)));
    emit busyChanged();
}
void BookReader::showFound() {
    emit busyChanged();
    const auto found = seeking_.result();
    if (found.page >= 0 && !found.box.isEmpty())
        emit marked(found.page, found.box);
    if (!found.diagram.isEmpty()) {
        placement_ = found.diagram.section(' ', 0, 0).toStdString();
        emit diagramFound(found.diagram, found.move);
    } else if (found.move.node >= 0)
        emit moveFound(found.move);
    else if (!found.error.isEmpty())
        emit message(found.error, true);
}
void BookReader::press(int page, double x, double y) {
#ifdef T64_HAVE_PDF
    const auto file = shelf_->current();
    if (!file || !file->pdf || page < 0 || page >= file->count())
        return;
    seek([file, page, x, y, placement = placement_]() -> Found {
        Found found;
        const auto size = [&] {
            const QMutexLocker lock(&file->mutex);
            return file->document.pagePointSize(page);
        }();
        const QPointF at(x * size.width(), y * size.height());
        // Une page sans texte est une image : Tesseract la lit au premier clic, puis remonte de
        // page en page tant que la partie n'a pas montré son début.
        const bool image = file->text(page).trimmed().isEmpty() || file->scanned(page);
        QString failure;
        if (image) {
            if (tesseractPath().isEmpty())
                failure = "Cette page est une image. Installez Tesseract (gratuit) pour que ses coups deviennent cliquables ; les diagrammes le sont déjà.";
            else
                try {
                    file->scan(page);
                } catch (const std::exception &e) {
                    failure = QString::fromUtf8(e.what());
                }
        }
        const auto here = file->text(page);
        const int back = image && failure.isEmpty() ? 3 : 0;
        for (int step = 0; step <= back; ++step) {
            // Relire le même texte ne servirait à rien : seule une page de plus peut aider.
            if (step && (page < step || file->characterAt(page, at) < 0))
                break;
            if (step && !file->scan(page - step))
                continue;
            if (const int character = file->characterAt(page, at); character >= 0 && character < here.size()) {
                // Une partie commence souvent quelques pages plus haut et continue sur la suivante.
                QString around;
                int start = 0;
                for (int p = page - 5; p <= page + 2; ++p) {
                    if (p == page)
                        start = int(around.size());
                    around += file->text(p) + '\n';
                }
                size_t byte = 0;
                const auto text = plain(around, start + character, &byte);
                found.move = moveInBook(text, byte, placement);
                if (found.move.node >= 0) {
                    int from = character, to = character;
                    while (from > 0 && !here[from - 1].isSpace())
                        --from;
                    while (to < here.size() && !here[to].isSpace())
                        ++to;
                    found.page = page;
                    found.box = file->boundsOf(page, from, to - from);
                    return found;
                }
            }
        }
        // Pas un coup : un diagramme sous le doigt ?
        const auto sheet = file->render(page, 1400);
        QRect box;
        found.diagram = readDiagramAt(sheet, QPoint(qRound(x * sheet.width()), qRound(y * sheet.height())), &box);
        if (found.diagram.isEmpty()) {
            found.error = failure;
            return found;
        }
        found.page = page;
        found.box = QRectF(double(box.x()) / sheet.width(), double(box.y()) / sheet.height(),
                           double(box.width()) / sheet.width(), double(box.height()) / sheet.height());
        const QRectF points(found.box.x() * size.width(), found.box.y() * size.height(), found.box.width() * size.width(),
                            found.box.height() * size.height());
        const int below = file->characterBelow(page, points);
        const auto after = (below < 0 ? QString() : here.mid(below)) + '\n' + file->text(page + 1);
        solve(found.diagram, found.move, after, here.mid(std::max(0, below), 160));
        return found;
    });
#else
    Q_UNUSED(page) Q_UNUSED(x) Q_UNUSED(y)
#endif
}
void BookReader::pressText(const QString &text, int position) {
    if (position < 0 || position >= text.size())
        return;
    seek([text, position, placement = placement_]() -> Found {
        Found found;
        size_t byte = 0;
        const auto clean = plain(text, position, &byte);
        found.move = moveInBook(clean, byte, placement);
        return found;
    });
}
void BookReader::pressImage(const QString &url, const QString &textAfter) {
    const auto file = shelf_->current();
    const auto path = QUrl(url).toLocalFile();
    // Seulement les images du livre, extraites pour lui.
    if (!file || !file->images || !path.startsWith(file->images->path() + '/'))
        return;
    seek([path, textAfter]() -> Found {
        Found found;
        found.diagram = readDiagram(QImageReader(path).read(), &found.error);
        if (found.diagram.isEmpty())
            return found;
        solve(found.diagram, found.move, textAfter.left(8000), textAfter.left(160));
        return found;
    });
}
void BookReader::search(const QString &words) {
    const auto file = shelf_->current();
    const auto wanted = words.simplified();
    if (!file || wanted.isEmpty() || searching_.isRunning())
        return;
    searching_.setFuture(QtConcurrent::run([file, wanted]() -> QVariantList {
        QVariantList found;
        static const QRegularExpression tags("<[^>]*>");
        for (int page = 0; page < file->count() && found.size() < 200; ++page) {
#ifdef T64_HAVE_PDF
            auto text = file->pdf ? file->text(page) : file->pages[size_t(page)];
#else
            auto text = file->pages[size_t(page)];
#endif
            if (!file->pdf)
                text.replace(tags, " ");
            text = text.simplified();
            for (int at = int(text.indexOf(wanted, 0, Qt::CaseInsensitive)), shown = 0; at >= 0 && shown < 3; ++shown) {
                found << QVariantMap{{"page", page}, {"text", text.mid(std::max(0, at - 40), wanted.size() + 90)}};
                at = int(text.indexOf(wanted, at + wanted.size() + 90, Qt::CaseInsensitive));
            }
        }
        return found;
    }));
}

QVariantMap BookReader::selectText(int page, double fromX, double fromY, double toX, double toY) const {
#ifdef T64_HAVE_PDF
    const auto file = shelf_->current();
    if (file && file->pdf && page >= 0 && page < file->count())
        return file->between(page, {fromX, fromY}, {toX, toY});
#else
    Q_UNUSED(page) Q_UNUSED(fromX) Q_UNUSED(fromY) Q_UNUSED(toX) Q_UNUSED(toY)
#endif
    return {};
}
void BookReader::copy(const QString &text) const {
    QGuiApplication::clipboard()->setText(text);
}
void BookReader::changeNotes(const std::function<void()> &change) {
    try {
        change();
    } catch (const std::exception &e) {
        emit message(QString::fromUtf8(e.what()), true);
    }
    emit annotationsChanged();
}
int BookReader::annotate(int page, const QVariantMap &annotation) {
    int id = 0;
    if (page < book_.value("pages").toInt())
        changeNotes([&] { id = notes_.add(page, annotation); });
    return id;
}
void BookReader::eraseAnnotation(int id) {
    changeNotes([&] { notes_.remove(id); });
}
void BookReader::writeAnnotation(int id, const QString &text) {
    changeNotes([&] { notes_.edit(id, text); });
}
void BookReader::undoAnnotation() {
    changeNotes([&] { notes_.undo(); });
}
void BookReader::reloadAnnotations() {
    if (path_.isEmpty())
        return;
    notes_.open(folder_, path_);
    emit annotationsChanged();
}
void BookReader::exportAnnotated(const QString &target) {
#ifdef T64_HAVE_PDF
    const auto file = shelf_->current();
    if (!file || !file->pdf || notes_.all().isEmpty() || exporting_.isRunning())
        return;
    const auto path = QUrl(target).isLocalFile() ? QUrl(target).toLocalFile() : target;
    if (QFileInfo(path).absoluteFilePath() == QFileInfo(path_).absoluteFilePath()) {
        emit message("Choisissez un autre fichier que le livre lui-même.", true);
        return;
    }
    exporting_.setFuture(QtConcurrent::run([file, path, notes = notes_]() -> QString {
        try {
            const auto pages = notes.pages();
            const auto sizeOf = [&](int page) { return QPageSize(QSizeF(595, 595 * file->ratios.at(size_t(page))), QPageSize::Point); };
            QSaveFile out(path);
            require(out.open(QIODevice::WriteOnly), out.errorString());
            QPdfWriter writer(&out);
            writer.setTitle(file->title);
            writer.setResolution(200);
            writer.setPageMargins(QMarginsF(0, 0, 0, 0));
            writer.setPageSize(sizeOf(pages.front()));
            QPainter painter(&writer);
            QString texts;
            for (const int page : pages) {
                if (page >= file->count())
                    continue;
                if (page != pages.front()) {
                    writer.setPageSize(sizeOf(page));
                    writer.newPage();
                }
                auto sheet = file->render(page, 1653);
                {
                    QPainter ink(&sheet);
                    notes.paint(ink, page, sheet.size());
                }
                painter.drawImage(QRectF(0, 0, writer.width(), writer.height()), sheet);
                int number = 0;
                for (const auto &row : notes.onPage(page))
                    if (const auto text = row.toMap()["text"].toString(); !text.isEmpty())
                        texts += QStringLiteral("<p><b>%1.%2</b> ").arg(page + 1).arg(++number) +
                                 text.toHtmlEscaped().replace('\n', "<br>") + "</p>";
            }
            if (!texts.isEmpty()) {
                writer.setPageSize(QPageSize(QPageSize::A4));
                QTextDocument document;
                document.documentLayout()->setPaintDevice(&writer);
                document.setHtml(texts);
                const QRectF body(120, 140, writer.width() - 240, writer.height() - 280);
                document.setPageSize(body.size());
                for (int page = 0; page < document.pageCount(); ++page) {
                    writer.newPage();
                    painter.save();
                    painter.translate(body.x(), body.y() - page * body.height());
                    document.drawContents(&painter, QRectF(0, page * body.height(), body.width(), body.height()));
                    painter.restore();
                }
            }
            require(painter.end() && out.commit(), out.errorString());
            return {};
        } catch (const std::exception &e) {
            return QString::fromUtf8(e.what());
        }
    }));
    emit busyChanged();
#else
    Q_UNUSED(target)
#endif
}
} // namespace t64
