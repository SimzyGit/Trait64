// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce que le lecteur pose sur les pages d'un livre : surlignage, trait, note, crayon. Le fichier
// du livre n'est jamais touché ; ses annotations vivent dans le dossier des données, sous
// l'empreinte du contenu, si bien qu'un livre renommé ou déplacé les garde.
#pragma once
#include <QSize>
#include <QString>
#include <QVariantMap>
#include <vector>

class QPainter;

namespace t64 {
class Annotations {
  public:
    // Une annotation : {id, page, kind, color, boxes: [[x, y, l, h]], points: [x, y, …], quote,
    // text}, en fractions de la page. kind vaut « highlight », « underline », « note » ou « pen ».
    void open(const QString &folder, const QString &book);
    void close();
    const QVariantList &all() const { return rows_; }
    QVariantList onPage(int page) const;
    std::vector<int> pages() const;
    // L'identifiant de la nouvelle, ou 0 si elle ne ressemble à rien.
    int add(int page, const QVariantMap &wanted);
    // La page touchée, ou -1.
    int remove(int id);
    int edit(int id, const QString &text);
    // Revient d'un pas : ajout, retrait ou texte.
    bool undo();
    bool canUndo() const { return !past_.empty(); }
    void paint(QPainter &painter, int page, QSize sheet) const;

    // Pour la synchronisation : les livres annotés, {nom du fichier: {content, modified}}, et la
    // reprise de ceux d'un autre appareil. À nom égal, la version la plus récente gagne.
    static QVariantMap collect(const QString &folder);
    static int merge(const QString &folder, const QVariantMap &books);
    // Une sauvegarde de la bibliothèque emporte les annotations dans son propre fichier.
    static void enclose(const QString &library, const QString &folder);
    // Les reprend et les retire du fichier. `replace` : la version sauvegardée l'emporte même
    // sur une plus récente, comme le reste de la bibliothèque restaurée.
    static int unpack(const QString &library, const QString &folder, bool replace);

  private:
    void save() const;
    void change(QVariantList rows);
    QString file_;
    QVariantList rows_;
    std::vector<QVariantList> past_;
    int next_ = 1;
};
} // namespace t64
