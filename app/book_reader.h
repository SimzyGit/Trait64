// SPDX-License-Identifier: AGPL-3.0-or-later
// Le lecteur de livres, à côté de l'échiquier : le PDF tel qu'il est imprimé, l'EPUB, la page
// web ou le texte page à page. Un clic sur un coup montre la position où il se joue, un clic
// sur un diagramme la pose sur l'échiquier. Le dessin des pages, la lecture du texte et celle
// des diagrammes se font hors du fil de l'interface.
#pragma once
#include "annotations.h"
#include "book.h"
#include <QFutureWatcher>
#include <QImage>
#include <QObject>
#include <QRectF>
#include <QVariantMap>
#include <functional>
#include <memory>

class QQmlEngine;

namespace t64 {
class BookFile;
struct BookShelf; // le livre ouvert, partagé avec le fil qui dessine les pages

class BookReader final : public QObject {
    Q_OBJECT
    // {title, pages, pdf, page, serial, exercise} ; vide sans livre ouvert.
    Q_PROPERTY(QVariantMap book READ book NOTIFY bookChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    // Le sommaire d'un PDF : [{title, page, level}].
    Q_PROPERTY(QVariantList outline READ outline NOTIFY bookChanged)
    // Toutes les annotations du livre, dans l'ordre des pages.
    Q_PROPERTY(QVariantList annotations READ annotations NOTIFY annotationsChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY annotationsChanged)
    // [{path, title, page, pages}], le dernier ouvert en tête.
    Q_PROPERTY(QVariantList recent READ recent NOTIFY recentChanged)

  public:
    explicit BookReader(const QString &folder, QObject *parent = nullptr);
    ~BookReader() override;
    // Les pages d'un PDF arrivent par « image://book/<serial>/<page> ».
    static void attach(QQmlEngine *engine, const BookReader &reader);

    QVariantMap book() const { return book_; }
    bool busy() const { return opening_.isRunning() || seeking_.isRunning() || exporting_.isRunning(); }
    QVariantList outline() const { return outline_; }
    QVariantList annotations() const { return notes_.all(); }
    bool canUndo() const { return notes_.canUndo(); }
    Q_INVOKABLE QString path() const { return path_; }
    QVariantList recent() const;

    void open(const QString &path);
    void openAt(const QString &path, int page);
    // Une capture d'écran à montrer, par « image://book/screen/<n> ».
    void holdScreen(const QImage &image);
    QImage heldScreen() const;
    Q_INVOKABLE void close();
    Q_INVOKABLE void forget(const QString &path);
    Q_INVOKABLE void remember(int page);
    // Un livre renommé ou déplacé (ou son dossier) garde sa page.
    void moved(const QString &from, const QString &to);
    // Hauteur sur largeur d'une page de PDF ; contenu d'une page de livre en texte enrichi.
    Q_INVOKABLE double ratio(int page) const;
    Q_INVOKABLE QString html(int page) const;
    // Un clic, en fractions de la page (PDF), à une position du texte, ou sur une image.
    Q_INVOKABLE void press(int page, double x, double y);
    Q_INVOKABLE void pressText(const QString &text, int position);
    Q_INVOKABLE void pressImage(const QString &url, const QString &textAfter);
    // Les pages où ces mots se trouvent, avec un extrait : [{page, text}].
    Q_INVOKABLE void search(const QString &words);
    // Le texte d'un PDF entre deux points de la page : {text, boxes} ; vide s'il n'y en a pas.
    Q_INVOKABLE QVariantMap selectText(int page, double fromX, double fromY, double toX, double toY) const;
    Q_INVOKABLE void copy(const QString &text) const;
    Q_INVOKABLE QVariantList annotationsOn(int page) const { return notes_.onPage(page); }
    Q_INVOKABLE int annotate(int page, const QVariantMap &annotation);
    Q_INVOKABLE void eraseAnnotation(int id);
    Q_INVOKABLE void writeAnnotation(int id, const QString &text);
    Q_INVOKABLE void undoAnnotation();
    // Une synchronisation vient d'en apporter.
    void reloadAnnotations();
    // Les pages annotées, telles qu'à l'écran, suivies du texte des notes.
    Q_INVOKABLE void exportAnnotated(const QString &file);

  signals:
    void annotationsChanged();
    void bookChanged();
    void busyChanged();
    void recentChanged();
    void searched(const QVariantList &results);
    // Ce que le clic a trouvé, en fractions de la page, pour l'entourer un instant.
    void marked(int page, const QRectF &box);
    void moveFound(const t64::PrintedMove &found);
    // Une position lue dans un diagramme ; solution.node vaut -1 si le texte n'en donne pas.
    void diagramFound(const QString &fen, const t64::PrintedMove &solution);
    void message(const QString &text, bool error);

  private:
    struct Opened {
        std::shared_ptr<BookFile> file;
        QString path, error;
    };
    struct Found {
        int page = -1;
        QRectF box;
        PrintedMove move;
        QString diagram, error; // une FEN, ou pourquoi rien n'a été lu
    };
    void seek(std::function<Found()> work);
    void showFound();
    // Un changement qui touche au disque : son échec s'affiche.
    void changeNotes(const std::function<void()> &change);
    std::shared_ptr<BookShelf> shelf_;
    QFutureWatcher<Opened> opening_;
    int wanted_ = -1; // la page demandée par openAt, sinon celle où l'on s'était arrêté
    QFutureWatcher<Found> seeking_;
    QFutureWatcher<QVariantList> searching_;
    QFutureWatcher<QString> exporting_; // l'erreur, vide si tout va bien
    Annotations notes_;
    QVariantList outline_;
    QVariantMap book_;
    QString folder_, path_;
    std::string placement_; // le dernier diagramme cliqué : les coups autour en partent
    int serial_ = 0;
};
} // namespace t64
