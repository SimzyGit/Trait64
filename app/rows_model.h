// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QAbstractListModel>
#include <QVariantList>

// Une liste de lignes (des QVariantMap) que la vue garde d'une mise à jour à l'autre.
// Donnée comme tableau JavaScript, une liste est remplacée en bloc et la vue recrée chacune
// de ses lignes : un coup joué rebâtissait toute la notation. Ici, seules les lignes qui
// changent sont signalées ; le rôle s'appelle « modelData », comme pour un tableau, si bien
// que les délégués n'ont pas à changer.
class RowsModel : public QAbstractListModel {
    Q_OBJECT
  public:
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(rows_.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, "modelData"}}; }
    // Garde le début et la fin communs, remplace le milieu : un coup ajouté en fin de partie
    // n'insère qu'une ligne ou n'en modifie qu'une.
    void setRows(const QVariantList &rows);

  private:
    QVariantList rows_;
};
